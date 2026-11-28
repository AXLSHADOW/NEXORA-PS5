#include "cpu/cpu.hpp"
#include "cpu/registers.hpp"
#include "loader/elf64_loader.hpp"
#include "loader/loader_error.hpp"
#include "memory/memory.hpp"
#include "../test_framework.hpp"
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
    memory.reset();

    std::vector<std::uint8_t> payload = { 0xAA, 0xBB, 0xCC, 0xDD };
    const auto bin = create_test_elf(payload, 0x400000, PF_R | PF_X);

    const auto parsed = Elf64Parser::parse(bin);
    const auto result = Elf64Loader::load(parsed, memory);

    TEST_ASSERT(result.entry_point == 0x400000);
    TEST_ASSERT(result.segments.size() == 1);
    TEST_ASSERT(result.total_file_bytes == 4);
    TEST_ASSERT(result.total_bss_bytes == 0);

    TEST_ASSERT(memory.fetch8(0x400000) == 0xAA);
    TEST_ASSERT(memory.fetch8(0x400001) == 0xBB);
    TEST_ASSERT(memory.fetch8(0x400002) == 0xCC);
    TEST_ASSERT(memory.fetch8(0x400003) == 0xDD);
}

void test_bss_zero_initialization() {
    GuestMemory memory(16 * 1024 * 1024);
    memory.reset();

    std::vector<std::uint8_t> payload = { 0x11, 0x22 };
    const auto bin = create_test_elf(payload, 0x400000, PF_R | PF_X, 6);

    const auto parsed = Elf64Parser::parse(bin);
    const auto result = Elf64Loader::load(parsed, memory);

    TEST_ASSERT(result.total_file_bytes == 2);
    TEST_ASSERT(result.total_bss_bytes == 6);

    TEST_ASSERT(memory.fetch8(0x400000) == 0x11);
    TEST_ASSERT(memory.fetch8(0x400001) == 0x22);
    for (std::uint64_t i = 0x400002; i < 0x400008; ++i) {
        TEST_ASSERT(memory.fetch8(i) == 0x00);
    }
}

void test_permission_enforcement_and_wx() {
    GuestMemory memory(16 * 1024 * 1024);
    memory.reset();

    std::vector<std::uint8_t> payload = { 0x90, 0xC3 };
    const auto bin = create_test_elf(payload, 0x400000, PF_R | PF_X);

    const auto parsed = Elf64Parser::parse(bin);
    static_cast<void>(Elf64Loader::load(parsed, memory));

    TEST_ASSERT(memory.read8(0x400000) == 0x90);
    TEST_ASSERT(memory.fetch8(0x400000) == 0x90);

    try {
        memory.write8(0x400000, 0xCC);
        TEST_ASSERT(false && "Write to executable segment should fail with MemoryFaultException");
    } catch (const MemoryFaultException& e) {
        TEST_ASSERT(e.category() == FaultCategory::WriteViolation);
    }
}

void test_invalid_entry_point_rejection() {
    GuestMemory memory(16 * 1024 * 1024);
    memory.reset();

    std::vector<std::uint8_t> payload = { 0x90, 0xF4 };
    auto bin = create_test_elf(payload, 0x400000, PF_R | PF_X);

    Elf64_Ehdr ehdr;
    std::memcpy(&ehdr, bin.data(), sizeof(Elf64_Ehdr));
    ehdr.e_entry = 0x600000; // Outside segment
    std::memcpy(bin.data(), &ehdr, sizeof(Elf64_Ehdr));

    const auto parsed = Elf64Parser::parse(bin);
    try {
        static_cast<void>(Elf64Loader::load(parsed, memory));
        TEST_ASSERT(false && "Should have thrown LoaderException for invalid entry point");
    } catch (const LoaderException& e) {
        TEST_ASSERT(e.category() == LoaderErrorCategory::InvalidEntryPoint);
    }
}

void test_non_executable_entry_point_rejection() {
    GuestMemory memory(16 * 1024 * 1024);
    memory.reset();

    std::vector<std::uint8_t> payload = { 0x90, 0xF4 };
    const auto bin = create_test_elf(payload, 0x400000, PF_R | PF_W);

    const auto parsed = Elf64Parser::parse(bin);
    try {
        static_cast<void>(Elf64Loader::load(parsed, memory));
        TEST_ASSERT(false && "Should have thrown LoaderException for non-executable entry point");
    } catch (const LoaderException& e) {
        TEST_ASSERT(e.category() == LoaderErrorCategory::NonExecutableEntryPoint);
    }
}

void test_failed_load_rollback() {
    GuestMemory memory(16 * 1024 * 1024);
    memory.reset();

    // 1. Map pre-existing scratch region at 0x10000
    memory.map(0x10000, 4096, PageFlags::ReadOnly);
    TEST_ASSERT(memory.address_space().page_table().is_mapped(GuestVirtualAddress(0x10000)));

    // 2. Build ELF where entry point validation will fail (segment maps at 0x400000, but e_entry is 0x600000)
    std::vector<std::uint8_t> payload = { 0x90, 0xF4 };
    auto bad_bin = create_test_elf(payload, 0x400000, PF_R | PF_X);
    Elf64_Ehdr ehdr;
    std::memcpy(&ehdr, bad_bin.data(), sizeof(Elf64_Ehdr));
    ehdr.e_entry = 0x600000; // Triggers failure after segment 0 is mapped
    std::memcpy(bad_bin.data(), &ehdr, sizeof(Elf64_Ehdr));

    const auto bad_parsed = Elf64Parser::parse(bad_bin);
    try {
        static_cast<void>(Elf64Loader::load(bad_parsed, memory));
        TEST_ASSERT(false && "Should have failed on invalid entry point");
    } catch (const LoaderException& e) {
        TEST_ASSERT(e.category() == LoaderErrorCategory::InvalidEntryPoint);
    }

    // 3. Verify Rollback:
    // Newly allocated segment at 0x400000 must be UNMAPPED
    TEST_ASSERT(!memory.address_space().page_table().is_mapped(GuestVirtualAddress(0x400000)));
    // Pre-existing mapping at 0x10000 must be PRESERVED
    TEST_ASSERT(memory.address_space().page_table().is_mapped(GuestVirtualAddress(0x10000)));

    // 4. Verify a subsequent valid load succeeds completely
    const auto good_bin = create_test_elf(payload, 0x400000, PF_R | PF_X);
    const auto good_parsed = Elf64Parser::parse(good_bin);
    const auto load_res = Elf64Loader::load(good_parsed, memory);
    TEST_ASSERT(load_res.entry_point == 0x400000);
    TEST_ASSERT(memory.address_space().page_table().is_mapped(GuestVirtualAddress(0x400000)));
    TEST_ASSERT(memory.address_space().page_table().is_mapped(GuestVirtualAddress(0x10000)));
}

void test_stack_allocation_and_guard_page() {
    GuestMemory memory(16 * 1024 * 1024);
    memory.reset();

    std::vector<std::uint8_t> payload = { 0x90, 0xF4 };
    const auto bin = create_test_elf(payload, 0x400000, PF_R | PF_X);
    const auto parsed = Elf64Parser::parse(bin);
    const auto load_res = Elf64Loader::load(parsed, memory);

    // Setup stack
    const auto stack = Elf64Loader::setup_user_stack(memory, load_res, 0x7FFFFFF00000ull, 64 * 1024, 4096);

    // Assert 16-byte alignment
    TEST_ASSERT((stack.initial_rsp % 16) == 0);
    TEST_ASSERT(stack.stack_base == 0x7FFFFFF00000ull);
    TEST_ASSERT(stack.guard_address == 0x7FFFFFEFF000ull);

    // Usable stack read and write should succeed
    memory.write64(stack.initial_rsp - 8, 0x1122334455667788ull);
    TEST_ASSERT(memory.read64(stack.initial_rsp - 8) == 0x1122334455667788ull);

    // Guard page access must throw GuardPageViolation
    bool guard_read_thrown = false;
    try {
        static_cast<void>(memory.read8(stack.guard_address));
    } catch (const MemoryFaultException& e) {
        guard_read_thrown = (e.category() == FaultCategory::GuardPageViolation);
    }
    TEST_ASSERT(guard_read_thrown);

    bool guard_write_thrown = false;
    try {
        memory.write8(stack.guard_address, 0xAA);
    } catch (const MemoryFaultException& e) {
        guard_write_thrown = (e.category() == FaultCategory::GuardPageViolation);
    }
    TEST_ASSERT(guard_write_thrown);
}

void test_stack_collision_avoidance() {
    GuestMemory memory(16 * 1024 * 1024);
    memory.reset();

    // Fabricate load result where a segment occupies 0x7FFFFFF00000
    Elf64LoadResult res;
    res.entry_point = 0x400000;
    LoadedSegment seg;
    seg.virtual_address = 0x7FFFFFF00000ull;
    seg.memory_size = 64 * 1024;
    seg.file_size = 64 * 1024;
    seg.elf_flags = PF_R | PF_W;
    seg.page_flags = PageFlags::ReadWrite;
    res.segments.push_back(seg);

    // Pre-map the segment
    memory.map(seg.virtual_address, seg.memory_size, PageFlags::ReadWrite);

    // Setup stack with preferred base at the collision address
    const auto stack = Elf64Loader::setup_user_stack(memory, res, 0x7FFFFFF00000ull, 64 * 1024, 4096);

    // Must have relocated away from 0x7FFFFFF00000
    TEST_ASSERT(stack.stack_base != 0x7FFFFFF00000ull);
    TEST_ASSERT(memory.address_space().page_table().is_mapped(GuestVirtualAddress(stack.stack_base)));
    TEST_ASSERT(memory.address_space().page_table().is_mapped(GuestVirtualAddress(stack.guard_address)));
}

void test_multi_segment_loading_and_permissions() {
    GuestMemory memory(16 * 1024 * 1024);
    memory.reset();

    // ELF with 3 segments: Code (RX), Data (RW), ROData (R)
    const std::size_t offset = 0x1000;
    std::vector<std::uint8_t> buffer(0x5000, 0);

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
    ehdr.e_entry = 0x400000;
    ehdr.e_phoff = sizeof(Elf64_Ehdr);
    ehdr.e_ehsize = sizeof(Elf64_Ehdr);
    ehdr.e_phentsize = sizeof(Elf64_Phdr);
    ehdr.e_phnum = 3;

    Elf64_Phdr phdrs[3]{};
    // Segment 0: Code (RX)
    phdrs[0].p_type = PT_LOAD;
    phdrs[0].p_flags = PF_R | PF_X;
    phdrs[0].p_offset = 0x1000;
    phdrs[0].p_vaddr = 0x400000;
    phdrs[0].p_filesz = 100;
    phdrs[0].p_memsz = 100;
    phdrs[0].p_align = 0x1000;

    // Segment 1: Data (RW)
    phdrs[1].p_type = PT_LOAD;
    phdrs[1].p_flags = PF_R | PF_W;
    phdrs[1].p_offset = 0x2000;
    phdrs[1].p_vaddr = 0x401000;
    phdrs[1].p_filesz = 100;
    phdrs[1].p_memsz = 100;
    phdrs[1].p_align = 0x1000;

    // Segment 2: ROData (R)
    phdrs[2].p_type = PT_LOAD;
    phdrs[2].p_flags = PF_R;
    phdrs[2].p_offset = 0x3000;
    phdrs[2].p_vaddr = 0x402000;
    phdrs[2].p_filesz = 100;
    phdrs[2].p_memsz = 100;
    phdrs[2].p_align = 0x1000;

    std::memcpy(buffer.data(), &ehdr, sizeof(Elf64_Ehdr));
    std::memcpy(buffer.data() + sizeof(Elf64_Ehdr), phdrs, sizeof(phdrs));

    const auto parsed = Elf64Parser::parse(buffer);
    const auto result = Elf64Loader::load(parsed, memory);
    TEST_ASSERT(result.segments.size() == 3);

    // Verify Code segment permissions (RX)
    TEST_ASSERT(memory.read8(0x400000) == 0);
    TEST_ASSERT(memory.fetch8(0x400000) == 0);
    bool code_write_failed = false;
    try {
        memory.write8(0x400000, 1);
    } catch (const MemoryFaultException& e) {
        code_write_failed = (e.category() == FaultCategory::WriteViolation);
    }
    TEST_ASSERT(code_write_failed);

    // Verify Data segment permissions (RW)
    memory.write8(0x401000, 42);
    TEST_ASSERT(memory.read8(0x401000) == 42);
    bool data_exec_failed = false;
    try {
        static_cast<void>(memory.fetch8(0x401000));
    } catch (const MemoryFaultException& e) {
        data_exec_failed = (e.category() == FaultCategory::ExecuteViolation);
    }
    TEST_ASSERT(data_exec_failed);

    // Verify ROData segment permissions (R)
    TEST_ASSERT(memory.read8(0x402000) == 0);
    bool ro_write_failed = false;
    try {
        memory.write8(0x402000, 1);
    } catch (const MemoryFaultException& e) {
        ro_write_failed = (e.category() == FaultCategory::WriteViolation);
    }
    TEST_ASSERT(ro_write_failed);

    bool ro_exec_failed = false;
    try {
        static_cast<void>(memory.fetch8(0x402000));
    } catch (const MemoryFaultException& e) {
        ro_exec_failed = (e.category() == FaultCategory::ExecuteViolation);
    }
    TEST_ASSERT(ro_exec_failed);
}

void test_zero_sized_segment_handling() {
    GuestMemory memory(16 * 1024 * 1024);
    memory.reset();

    std::vector<std::uint8_t> buffer(0x3000, 0);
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
    ehdr.e_entry = 0x401000;
    ehdr.e_phoff = sizeof(Elf64_Ehdr);
    ehdr.e_ehsize = sizeof(Elf64_Ehdr);
    ehdr.e_phentsize = sizeof(Elf64_Phdr);
    ehdr.e_phnum = 2;

    Elf64_Phdr phdrs[2]{};
    // Segment 0: zero-sized
    phdrs[0].p_type = PT_LOAD;
    phdrs[0].p_flags = PF_R | PF_X;
    phdrs[0].p_offset = 0x1000;
    phdrs[0].p_vaddr = 0x400000;
    phdrs[0].p_filesz = 0;
    phdrs[0].p_memsz = 0;
    phdrs[0].p_align = 0x1000;

    // Segment 1: valid code
    phdrs[1].p_type = PT_LOAD;
    phdrs[1].p_flags = PF_R | PF_X;
    phdrs[1].p_offset = 0x2000;
    phdrs[1].p_vaddr = 0x401000;
    phdrs[1].p_filesz = 1;
    phdrs[1].p_memsz = 1;
    phdrs[1].p_align = 0x1000;

    std::memcpy(buffer.data(), &ehdr, sizeof(Elf64_Ehdr));
    std::memcpy(buffer.data() + sizeof(Elf64_Ehdr), phdrs, sizeof(phdrs));
    buffer[0x2000] = 0xF4; // HLT

    const auto parsed = Elf64Parser::parse(buffer);
    const auto result = Elf64Loader::load(parsed, memory);
    TEST_ASSERT(result.segments.size() == 1); // Zero sized was skipped
    TEST_ASSERT(result.entry_point == 0x401000);
}

void test_execution_loop_statuses() {
    GuestMemory memory(16 * 1024 * 1024);
    memory.reset();

    // 1. Test clean HLT completion
    std::vector<std::uint8_t> hlt_code = { 0xF4 }; // HLT
    const auto bin_hlt = create_test_elf(hlt_code, 0x400000, PF_R | PF_X);
    const auto parsed_hlt = Elf64Parser::parse(bin_hlt);
    static_cast<void>(Elf64Loader::load(parsed_hlt, memory));

    Cpu cpu1(memory);
    cpu1.state().rip = 0x400000;
    const auto res1 = Elf64Loader::run_guest_program(cpu1, 100);
    TEST_ASSERT(res1.status == ExecutionStatus::Halted);
    TEST_ASSERT(res1.exit_code == 0);
    TEST_ASSERT(cpu1.state().halted);

    // 2. Test instruction limit exhaustion (infinite loop: jmp $)
    std::vector<std::uint8_t> loop_code = { 0xEB, 0xFE }; // jmp -2
    const auto bin_loop = create_test_elf(loop_code, 0x400000, PF_R | PF_X);
    const auto parsed_loop = Elf64Parser::parse(bin_loop);
    static_cast<void>(Elf64Loader::load(parsed_loop, memory));

    Cpu cpu2(memory);
    cpu2.state().rip = 0x400000;
    const auto res2 = Elf64Loader::run_guest_program(cpu2, 50);
    TEST_ASSERT(res2.status == ExecutionStatus::InstructionLimitReached);
    TEST_ASSERT(res2.exit_code == 2);
    TEST_ASSERT(!cpu2.state().halted);
}

void test_end_to_end_elf_execution() {
    GuestMemory memory(16 * 1024 * 1024);
    memory.reset();

    std::vector<std::uint8_t> code = {
        0xB8, 0x2A, 0x00, 0x00, 0x00, // mov eax, 42
        0xF4                         // hlt
    };

    const auto bin = create_test_elf(code, 0x400000, PF_R | PF_X);
    const auto parsed = Elf64Parser::parse(bin);
    const auto result = Elf64Loader::load(parsed, memory);

    TEST_ASSERT(result.entry_point == 0x400000);

    Cpu cpu(memory);
    cpu.state().rip = result.entry_point;
    const auto exec_res = Elf64Loader::run_guest_program(cpu, 100);

    TEST_ASSERT(exec_res.status == ExecutionStatus::Halted);
    TEST_ASSERT(exec_res.exit_code == 0);
    TEST_ASSERT(cpu.state().halted);
    TEST_ASSERT(cpu.state().read_gpr64(static_cast<std::size_t>(Reg64::RAX)) == 42);
    TEST_ASSERT(cpu.state().instructions_executed == 2);
}

} // namespace

void run_elf64_loader_tests() {
    test_segment_loading_and_content();
    test_bss_zero_initialization();
    test_permission_enforcement_and_wx();
    test_invalid_entry_point_rejection();
    test_non_executable_entry_point_rejection();
    test_failed_load_rollback();
    test_stack_allocation_and_guard_page();
    test_stack_collision_avoidance();
    test_multi_segment_loading_and_permissions();
    test_zero_sized_segment_handling();
    test_execution_loop_statuses();
    test_end_to_end_elf_execution();
}

} // namespace nexora
