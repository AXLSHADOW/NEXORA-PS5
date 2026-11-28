#include "loader/elf64_parser.hpp"
#include "../test_framework.hpp"
#include <cstring>
#include <iostream>
#include <vector>

namespace nexora {

namespace {

// Helper to construct a baseline valid ELF64 header
Elf64_Ehdr make_valid_ehdr() {
    Elf64_Ehdr ehdr{};
    ehdr.e_ident[EI_MAG0] = ELFMAG0;
    ehdr.e_ident[EI_MAG1] = ELFMAG1;
    ehdr.e_ident[EI_MAG2] = ELFMAG2;
    ehdr.e_ident[EI_MAG3] = ELFMAG3;
    ehdr.e_ident[EI_CLASS] = ELFCLASS64;
    ehdr.e_ident[EI_DATA] = ELFDATA2LSB;
    ehdr.e_ident[EI_VERSION] = EV_CURRENT;
    ehdr.e_ident[EI_OSABI] = 0;
    ehdr.e_type = ET_EXEC;
    ehdr.e_machine = EM_X86_64;
    ehdr.e_version = EV_CURRENT;
    ehdr.e_entry = 0x400000;
    ehdr.e_phoff = sizeof(Elf64_Ehdr);
    ehdr.e_shoff = 0;
    ehdr.e_flags = 0;
    ehdr.e_ehsize = sizeof(Elf64_Ehdr);
    ehdr.e_phentsize = sizeof(Elf64_Phdr);
    ehdr.e_phnum = 1;
    ehdr.e_shentsize = sizeof(Elf64_Shdr);
    ehdr.e_shnum = 0;
    ehdr.e_shstrndx = 0;
    return ehdr;
}

Elf64_Phdr make_valid_phdr() {
    Elf64_Phdr phdr{};
    phdr.p_type = PT_LOAD;
    phdr.p_flags = PF_R | PF_X;
    phdr.p_offset = 0x1000;
    phdr.p_vaddr = 0x400000;
    phdr.p_paddr = 0x400000;
    phdr.p_filesz = 0x200;
    phdr.p_memsz = 0x200;
    phdr.p_align = 0x1000;
    return phdr;
}

std::vector<std::uint8_t> build_elf_binary(const Elf64_Ehdr& ehdr,
                                           const std::vector<Elf64_Phdr>& phdrs,
                                           std::size_t extra_bytes = 0x2000) {
    const std::size_t total_size = sizeof(Elf64_Ehdr) + phdrs.size() * sizeof(Elf64_Phdr) + extra_bytes;
    std::vector<std::uint8_t> buffer(total_size, 0);

    std::memcpy(buffer.data(), &ehdr, sizeof(Elf64_Ehdr));
    if (!phdrs.empty() && ehdr.e_phoff < buffer.size()) {
        std::memcpy(buffer.data() + ehdr.e_phoff, phdrs.data(), phdrs.size() * sizeof(Elf64_Phdr));
    }
    return buffer;
}

void test_valid_elf64_parsing() {
    auto ehdr = make_valid_ehdr();
    auto phdr = make_valid_phdr();
    const auto bin = build_elf_binary(ehdr, {phdr});

    const auto parsed = Elf64Parser::parse(bin);
    TEST_ASSERT(parsed.is_valid());
    TEST_ASSERT(parsed.entry_point() == 0x400000);
    TEST_ASSERT(parsed.program_headers.size() == 1);
    TEST_ASSERT(parsed.load_segments().size() == 1);
    TEST_ASSERT(parsed.load_segments()[0].p_vaddr == 0x400000);
}

void test_invalid_magic_rejection() {
    auto ehdr = make_valid_ehdr();
    ehdr.e_ident[EI_MAG1] = 'X'; // Corrupt magic
    const auto bin = build_elf_binary(ehdr, {make_valid_phdr()});

    try {
        static_cast<void>(Elf64Parser::parse(bin));
        TEST_ASSERT(false && "Should have thrown LoaderException");
    } catch (const LoaderException& e) {
        TEST_ASSERT(e.category() == LoaderErrorCategory::InvalidMagic);
    }
}

void test_elfclass32_rejection() {
    auto ehdr = make_valid_ehdr();
    ehdr.e_ident[EI_CLASS] = ELFCLASS32; // 32-bit ELF
    const auto bin = build_elf_binary(ehdr, {make_valid_phdr()});

    try {
        static_cast<void>(Elf64Parser::parse(bin));
        TEST_ASSERT(false && "Should have thrown LoaderException");
    } catch (const LoaderException& e) {
        TEST_ASSERT(e.category() == LoaderErrorCategory::UnsupportedClass);
    }
}

void test_big_endian_rejection() {
    auto ehdr = make_valid_ehdr();
    ehdr.e_ident[EI_DATA] = ELFDATA2MSB; // Big endian
    const auto bin = build_elf_binary(ehdr, {make_valid_phdr()});

    try {
        static_cast<void>(Elf64Parser::parse(bin));
        TEST_ASSERT(false && "Should have thrown LoaderException");
    } catch (const LoaderException& e) {
        TEST_ASSERT(e.category() == LoaderErrorCategory::UnsupportedEndianness);
    }
}

void test_unsupported_version_rejection() {
    auto ehdr = make_valid_ehdr();
    ehdr.e_version = 2; // Unsupported version
    const auto bin = build_elf_binary(ehdr, {make_valid_phdr()});

    try {
        static_cast<void>(Elf64Parser::parse(bin));
        TEST_ASSERT(false && "Should have thrown LoaderException");
    } catch (const LoaderException& e) {
        TEST_ASSERT(e.category() == LoaderErrorCategory::UnsupportedVersion);
    }
}

void test_unsupported_architecture_rejection() {
    auto ehdr = make_valid_ehdr();
    ehdr.e_machine = EM_386; // i386 instead of AMD x86-64
    const auto bin = build_elf_binary(ehdr, {make_valid_phdr()});

    try {
        static_cast<void>(Elf64Parser::parse(bin));
        TEST_ASSERT(false && "Should have thrown LoaderException");
    } catch (const LoaderException& e) {
        TEST_ASSERT(e.category() == LoaderErrorCategory::UnsupportedArchitecture);
    }
}

void test_unsupported_type_rejection() {
    auto ehdr = make_valid_ehdr();
    ehdr.e_type = ET_REL; // Relocatable object instead of EXEC
    const auto bin = build_elf_binary(ehdr, {make_valid_phdr()});

    try {
        static_cast<void>(Elf64Parser::parse(bin));
        TEST_ASSERT(false && "Should have thrown LoaderException");
    } catch (const LoaderException& e) {
        TEST_ASSERT(e.category() == LoaderErrorCategory::UnsupportedType);
    }
}

void test_et_dyn_unsupported_rejection() {
    auto ehdr = make_valid_ehdr();
    ehdr.e_type = ET_DYN; // Dynamic / PIE binary rejected until relocations exist
    const auto bin = build_elf_binary(ehdr, {make_valid_phdr()});

    try {
        static_cast<void>(Elf64Parser::parse(bin));
        TEST_ASSERT(false && "Should have thrown LoaderException for ET_DYN");
    } catch (const LoaderException& e) {
        TEST_ASSERT(e.category() == LoaderErrorCategory::UnsupportedType);
    }
}

void test_strict_wx_violation_rejection() {
    auto ehdr = make_valid_ehdr();
    auto phdr = make_valid_phdr();
    phdr.p_flags = PF_R | PF_W | PF_X; // Requests both W and X
    const auto bin = build_elf_binary(ehdr, {phdr});

    try {
        static_cast<void>(Elf64Parser::parse(bin));
        TEST_ASSERT(false && "Should have thrown LoaderException for W^X violation");
    } catch (const LoaderException& e) {
        TEST_ASSERT(e.category() == LoaderErrorCategory::InvalidSegmentPermissions);
    }
}

void test_truncated_file_rejection() {
    std::vector<std::uint8_t> short_data(32, 0); // Less than 64 bytes
    try {
        static_cast<void>(Elf64Parser::parse(short_data));
        TEST_ASSERT(false && "Should have thrown LoaderException");
    } catch (const LoaderException& e) {
        TEST_ASSERT(e.category() == LoaderErrorCategory::TruncatedFile);
    }
}

void test_invalid_header_size_rejection() {
    auto ehdr = make_valid_ehdr();
    ehdr.e_ehsize = 50; // Wrong header size
    const auto bin = build_elf_binary(ehdr, {make_valid_phdr()});

    try {
        static_cast<void>(Elf64Parser::parse(bin));
        TEST_ASSERT(false && "Should have thrown LoaderException");
    } catch (const LoaderException& e) {
        TEST_ASSERT(e.category() == LoaderErrorCategory::InvalidHeaderSize);
    }
}

void test_filesz_exceeds_memsz_rejection() {
    auto ehdr = make_valid_ehdr();
    auto phdr = make_valid_phdr();
    phdr.p_filesz = 0x300;
    phdr.p_memsz = 0x200; // filesz > memsz violation
    const auto bin = build_elf_binary(ehdr, {phdr});

    try {
        static_cast<void>(Elf64Parser::parse(bin));
        TEST_ASSERT(false && "Should have thrown LoaderException");
    } catch (const LoaderException& e) {
        TEST_ASSERT(e.category() == LoaderErrorCategory::InvalidSegmentSize);
    }
}

void test_non_canonical_address_rejection() {
    auto ehdr = make_valid_ehdr();
    auto phdr = make_valid_phdr();
    phdr.p_vaddr = 0x0001000000000000ull; // Non-canonical address (bit 48 set with zeros in upper bits)
    const auto bin = build_elf_binary(ehdr, {phdr});

    try {
        static_cast<void>(Elf64Parser::parse(bin));
        TEST_ASSERT(false && "Should have thrown LoaderException");
    } catch (const LoaderException& e) {
        TEST_ASSERT(e.category() == LoaderErrorCategory::AddressOverflow);
    }
}

void test_address_overflow_rejection() {
    auto ehdr = make_valid_ehdr();
    auto phdr = make_valid_phdr();
    phdr.p_vaddr = 0xFFFFFFFFFFFFFF00ull;
    phdr.p_memsz = 0x1000; // Overflows 64-bit integer limit
    const auto bin = build_elf_binary(ehdr, {phdr});

    try {
        static_cast<void>(Elf64Parser::parse(bin));
        TEST_ASSERT(false && "Should have thrown LoaderException");
    } catch (const LoaderException& e) {
        TEST_ASSERT(e.category() == LoaderErrorCategory::AddressOverflow);
    }
}

void test_invalid_alignment_rejection() {
    auto ehdr = make_valid_ehdr();
    auto phdr = make_valid_phdr();
    phdr.p_align = 3; // Non-power-of-2
    const auto bin = build_elf_binary(ehdr, {phdr});

    try {
        static_cast<void>(Elf64Parser::parse(bin));
        TEST_ASSERT(false && "Should have thrown LoaderException");
    } catch (const LoaderException& e) {
        TEST_ASSERT(e.category() == LoaderErrorCategory::InvalidAlignment);
    }

    // Incongruent alignment test: p_vaddr % p_align != p_offset % p_align
    phdr.p_align = 0x1000;
    phdr.p_offset = 0x100;
    phdr.p_vaddr = 0x400200; // 0x200 != 0x100
    const auto bin2 = build_elf_binary(ehdr, {phdr});

    try {
        static_cast<void>(Elf64Parser::parse(bin2));
        TEST_ASSERT(false && "Should have thrown LoaderException");
    } catch (const LoaderException& e) {
        TEST_ASSERT(e.category() == LoaderErrorCategory::InvalidAlignment);
    }
}

void test_overlapping_load_segments_rejection() {
    auto ehdr = make_valid_ehdr();
    ehdr.e_phnum = 2;

    auto ph1 = make_valid_phdr();
    ph1.p_align = 0x1000;
    ph1.p_offset = 0x1000;
    ph1.p_vaddr = 0x400000;
    ph1.p_memsz = 0x1000;
    ph1.p_filesz = 0x100;

    auto ph2 = make_valid_phdr();
    ph2.p_align = 0x1000;
    ph2.p_offset = 0x1800;
    ph2.p_vaddr = 0x400800; // Overlaps with ph1 [0x400000 .. 0x401000)
    ph2.p_memsz = 0x1000;
    ph2.p_filesz = 0x100;

    const auto bin = build_elf_binary(ehdr, {ph1, ph2}, 0x4000);

    try {
        static_cast<void>(Elf64Parser::parse(bin));
        TEST_ASSERT(false && "Should have thrown LoaderException");
    } catch (const LoaderException& e) {
        TEST_ASSERT(e.category() == LoaderErrorCategory::OverlappingSegments);
    }
}

void test_section_header_truncation_rejection() {
    auto ehdr = make_valid_ehdr();
    ehdr.e_shnum = 2;
    ehdr.e_shoff = 0x100000; // Points way past the end of buffer
    const auto bin = build_elf_binary(ehdr, {make_valid_phdr()});

    try {
        static_cast<void>(Elf64Parser::parse(bin));
        TEST_ASSERT(false && "Should have thrown LoaderException for truncated section header");
    } catch (const LoaderException& e) {
        TEST_ASSERT(e.category() == LoaderErrorCategory::TruncatedFile);
    }
}

} // namespace

void run_elf64_parser_tests() {
    test_valid_elf64_parsing();
    test_invalid_magic_rejection();
    test_elfclass32_rejection();
    test_big_endian_rejection();
    test_unsupported_version_rejection();
    test_unsupported_architecture_rejection();
    test_unsupported_type_rejection();
    test_et_dyn_unsupported_rejection();
    test_strict_wx_violation_rejection();
    test_truncated_file_rejection();
    test_invalid_header_size_rejection();
    test_filesz_exceeds_memsz_rejection();
    test_non_canonical_address_rejection();
    test_address_overflow_rejection();
    test_invalid_alignment_rejection();
    test_overlapping_load_segments_rejection();
    test_section_header_truncation_rejection();
}

} // namespace nexora
