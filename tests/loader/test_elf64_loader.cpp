#include "cpu/cpu.hpp"
#include "cpu/registers.hpp"
#include "loader/elf64_loader.hpp"
#include "loader/loader_error.hpp"
#include "memory/memory.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>

namespace nexora {

namespace {

std::vector<std::uint8_t> create_test_elf(const std::vector<std::uint8_t>& code_payload,
                                          std::uint64_t vaddr = 0x400000,
                                          std::uint32_t flags = PF_R | PF_X,
                                          std::size_t extra_bss = 0) {
    const std::size_t offset = 0x1000;
    const std::size_t total_size = offset + code_payload.size() + 0x1000;
    std::vector<std::uint8_t> buffer(total_size, 0);

    Elf64_Ehdr ehdr{};
    ehdr.e_ident[EI_MAG0] = ELFMAG0;
    ehdr.e_ident[EI_MAG1] = ELFMAG1;
    ehdr.e_ident[EI_MAG2] = ELFMAG2;
    ehdr.e_ident[EI_MAG3] = ELFMAG3;
    ehdr.e_ident[EI_CLASS] = ELFCLASS64;
    ehdr.e_ident[EI_DATA] = ELFDATA2LSB;
    ehdr.e_ident[EI_VERSION] = EV_CURRENT;
    ehdr.e_type = ET_EXEC;
    ehdr.e_machine = EM_X86_64;
    ehdr.e_version = EV_CURRENT;
    ehdr.e_entry = vaddr;
    ehdr.e_phoff = sizeof(Elf64_Ehdr);
    ehdr.e_ehsize = sizeof(Elf64_Ehdr);
    ehdr.e_phentsize = sizeof(Elf64_Phdr);
    ehdr.e_phnum = 1;

    Elf64_Phdr phdr{};
    phdr.p_type = PT_LOAD;
    phdr.p_flags = flags;
    phdr.p_offset = offset;
    phdr.p_vaddr = vaddr;
    phdr.p_paddr = vaddr;
    phdr.p_filesz = code_payload.size();
    phdr.p_memsz = code_payload.size() + extra_bss;
    phdr.p_align = 0x1000;

    std::memcpy(buffer.data(), &ehdr, sizeof(Elf64_Ehdr));
    std::memcpy(buffer.data() + ehdr.e_phoff, &phdr, sizeof(Elf64_Phdr));
    std::memcpy(buffer.data() + offset, code_payload.data(), code_payload.size());

    return buffer;
}

void test_segment_loading_and_content() {
    GuestMemory memory(16 * 1024 * 1024);

    // Payload: 4 bytes { 0xAA, 0xBB, 0xCC, 0xDD }
    std::vector<std::uint8_t> payload = { 0xAA, 0xBB, 0xCC, 0xDD };
    const auto bin = create_test_elf(payload, 0x400000, PF_R | PF_X);

    const auto parsed = Elf64Parser::parse(bin);
    const auto result = Elf64Loader::load(parsed, memory);

    assert(result.entry_point == 0x400000);
    assert(result.segments.size() == 1);
    assert(result.total_file_bytes == 4);
    assert(result.total_bss_bytes == 0);

    // Verify bytes in guest memory via fetch
    assert(memory.fetch8(0x400000) == 0xAA);
    assert(memory.fetch8(0x400001) == 0xBB);
    assert(memory.fetch8(0x400002) == 0xCC);
    assert(memory.fetch8(0x400003) == 0xDD);
}

void test_bss_zero_initialization() {
    GuestMemory memory(16 * 1024 * 1024);

    std::vector<std::uint8_t> payload = { 0x11, 0x22 };
    // 2 bytes payload + 6 bytes BSS = 8 bytes memsz
    const auto bin = create_test_elf(payload, 0x400000, PF_R | PF_X, 6);

    const auto parsed = Elf64Parser::parse(bin);
    const auto result = Elf64Loader::load(parsed, memory);

    assert(result.total_file_bytes == 2);
    assert(result.total_bss_bytes == 6);

    assert(memory.fetch8(0x400000) == 0x11);
    assert(memory.fetch8(0x400001) == 0x22);
    for (std::uint64_t i = 0x400002; i < 0x400008; ++i) {
        assert(memory.fetch8(i) == 0x00);
    }
}

void test_permission_enforcement_and_wx() {
    GuestMemory memory(16 * 1024 * 1024);

    // Load executable segment (PF_R | PF_X)
    std::vector<std::uint8_t> payload = { 0x90, 0xC3 }; // NOP, RET
    const auto bin = create_test_elf(payload, 0x400000, PF_R | PF_X);

    const auto parsed = Elf64Parser::parse(bin);
    static_cast<void>(Elf64Loader::load(parsed, memory));

    // Reading & fetching should succeed
    assert(memory.read8(0x400000) == 0x90);
    assert(memory.fetch8(0x400000) == 0x90);

    // Writing to RX segment must throw WriteViolation (enforcing W^X)
    try {
        memory.write8(0x400000, 0xCC);
        assert(false && "Write to executable segment should fail with MemoryFaultException");
    } catch (const MemoryFaultException& e) {
        assert(e.category() == FaultCategory::WriteViolation);
    }
}

void test_invalid_entry_point_rejection() {
    GuestMemory memory(16 * 1024 * 1024);

    std::vector<std::uint8_t> payload = { 0x90, 0xF4 };
    auto bin = create_test_elf(payload, 0x400000, PF_R | PF_X);

    // Point e_entry outside the mapped PT_LOAD segment
    Elf64_Ehdr ehdr;
    std::memcpy(&ehdr, bin.data(), sizeof(Elf64_Ehdr));
    ehdr.e_entry = 0x600000;
    std::memcpy(bin.data(), &ehdr, sizeof(Elf64_Ehdr));

    const auto parsed = Elf64Parser::parse(bin);
    try {
        static_cast<void>(Elf64Loader::load(parsed, memory));
        assert(false && "Should have thrown LoaderException for invalid entry point");
    } catch (const LoaderException& e) {
        assert(e.category() == LoaderErrorCategory::InvalidEntryPoint);
    }
}

void test_non_executable_entry_point_rejection() {
    GuestMemory memory(16 * 1024 * 1024);

    // Segment mapped as ReadWrite only (PF_R | PF_W), without PF_X
    std::vector<std::uint8_t> payload = { 0x90, 0xF4 };
    const auto bin = create_test_elf(payload, 0x400000, PF_R | PF_W);

    const auto parsed = Elf64Parser::parse(bin);
    try {
        static_cast<void>(Elf64Loader::load(parsed, memory));
        assert(false && "Should have thrown LoaderException for non-executable entry point");
    } catch (const LoaderException& e) {
        assert(e.category() == LoaderErrorCategory::NonExecutableEntryPoint);
    }
}

void test_end_to_end_elf_execution() {
    GuestMemory memory(16 * 1024 * 1024);

    // x86-64 machine code:
    // 0xB8, 0x2A, 0x00, 0x00, 0x00 : mov eax, 42
    // 0xF4                         : hlt
    std::vector<std::uint8_t> code = {
        0xB8, 0x2A, 0x00, 0x00, 0x00,
        0xF4
    };

    const auto bin = create_test_elf(code, 0x400000, PF_R | PF_X);
    const auto parsed = Elf64Parser::parse(bin);
    const auto result = Elf64Loader::load(parsed, memory);

    assert(result.entry_point == 0x400000);

    // Initialize CPU and run
    Cpu cpu(memory);
    cpu.state().rip = result.entry_point;
    cpu.run(100);

    assert(cpu.state().halted);
    assert(cpu.state().read_gpr64(static_cast<std::size_t>(Reg64::RAX)) == 42);
    assert(cpu.state().instructions_executed == 2);
}

} // namespace

void run_elf64_loader_tests() {
    test_segment_loading_and_content();
    test_bss_zero_initialization();
    test_permission_enforcement_and_wx();
    test_invalid_entry_point_rejection();
    test_non_executable_entry_point_rejection();
    test_end_to_end_elf_execution();
}

} // namespace nexora
