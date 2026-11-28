#include "loader/elf64_parser.hpp"
#include "memory/address.hpp"
#include <cstring>
#include <fstream>
#include <limits>

namespace nexora {

std::vector<Elf64_Phdr> ParsedElf64::load_segments() const {
    std::vector<Elf64_Phdr> loads;
    loads.reserve(program_headers.size());
    for (const auto& ph : program_headers) {
        if (ph.p_type == PT_LOAD) {
            loads.push_back(ph);
        }
    }
    return loads;
}

ParsedElf64 Elf64Parser::parse(std::span<const std::uint8_t> data) {
    // 1. Minimum size verification
    if (data.size() < sizeof(Elf64_Ehdr)) {
        throw LoaderException(LoaderErrorCategory::TruncatedFile,
                              "ELF file size is smaller than 64-byte ELF header");
    }

    ParsedElf64 result;
    result.raw_data.assign(data.begin(), data.end());
    std::memcpy(&result.header, data.data(), sizeof(Elf64_Ehdr));
    const auto& ehdr = result.header;

    // 2. Validate Magic Bytes
    if (ehdr.e_ident[EI_MAG0] != ELFMAG0 ||
        ehdr.e_ident[EI_MAG1] != ELFMAG1 ||
        ehdr.e_ident[EI_MAG2] != ELFMAG2 ||
        ehdr.e_ident[EI_MAG3] != ELFMAG3) {
        throw LoaderException(LoaderErrorCategory::InvalidMagic,
                              "File magic does not match ELF specification (0x7F 'E' 'L' 'F')");
    }

    // 3. Validate ELF Class
    if (ehdr.e_ident[EI_CLASS] != ELFCLASS64) {
        if (ehdr.e_ident[EI_CLASS] == ELFCLASS32) {
            throw LoaderException(LoaderErrorCategory::UnsupportedClass,
                                  "32-bit ELF files (ELFCLASS32) are not supported; ELFCLASS64 required");
        }
        throw LoaderException(LoaderErrorCategory::UnsupportedClass,
                              "Unknown or unsupported ELF class");
    }

    // 4. Validate Endianness
    if (ehdr.e_ident[EI_DATA] != ELFDATA2LSB) {
        throw LoaderException(LoaderErrorCategory::UnsupportedEndianness,
                              "Only little-endian ELF binaries (ELFDATA2LSB) are supported");
    }

    // 5. Validate Version
    if (ehdr.e_ident[EI_VERSION] != EV_CURRENT || ehdr.e_version != EV_CURRENT) {
        throw LoaderException(LoaderErrorCategory::UnsupportedVersion,
                              "Unsupported ELF version; expected EV_CURRENT (1)");
    }

    // 6. Validate Machine Architecture
    if (ehdr.e_machine != EM_X86_64) {
        throw LoaderException(LoaderErrorCategory::UnsupportedArchitecture,
                              "Unsupported machine architecture; expected EM_X86_64 (62)");
    }

    // 7. Validate Object Type
    if (ehdr.e_type != ET_EXEC) {
        if (ehdr.e_type == ET_DYN) {
            throw LoaderException(LoaderErrorCategory::UnsupportedType,
                                  "ET_DYN (PIE/shared object) requires dynamic relocations which are not yet supported; only ET_EXEC is supported");
        }
        throw LoaderException(LoaderErrorCategory::UnsupportedType,
                              "Unsupported ELF type; expected ET_EXEC (2)");
    }

    // 8. Validate Header Sizes
    if (ehdr.e_ehsize != sizeof(Elf64_Ehdr)) {
        throw LoaderException(LoaderErrorCategory::InvalidHeaderSize,
                              "ELF header size field does not match sizeof(Elf64_Ehdr)");
    }

    // Validate canonical entry point
    if (ehdr.e_entry != 0 && !GuestVirtualAddress(ehdr.e_entry).is_canonical()) {
        throw LoaderException(LoaderErrorCategory::AddressOverflow,
                              "ELF entry point is not in canonical 48-bit address space");
    }

    // 9. Validate Program Headers Table
    if (ehdr.e_phnum > 0) {
        if (ehdr.e_phentsize != sizeof(Elf64_Phdr)) {
            throw LoaderException(LoaderErrorCategory::InvalidProgramHeader,
                                  "Program header entry size does not match sizeof(Elf64_Phdr)");
        }

        // Check multiplication overflow for phdr table
        const auto max_phnum = std::numeric_limits<std::size_t>::max() / sizeof(Elf64_Phdr);
        if (ehdr.e_phnum > max_phnum) {
            throw LoaderException(LoaderErrorCategory::InvalidProgramHeader,
                                  "Program header count causes integer overflow");
        }

        const auto phdr_table_size = static_cast<std::size_t>(ehdr.e_phnum) * sizeof(Elf64_Phdr);
        if (ehdr.e_phoff > data.size() || phdr_table_size > (data.size() - ehdr.e_phoff)) {
            throw LoaderException(LoaderErrorCategory::TruncatedFile,
                                  "Program header table extends beyond file boundaries");
        }

        result.program_headers.resize(ehdr.e_phnum);
        std::memcpy(result.program_headers.data(), data.data() + ehdr.e_phoff, phdr_table_size);

        // Validate individual program headers
        for (std::size_t i = 0; i < result.program_headers.size(); ++i) {
            const auto& ph = result.program_headers[i];

            if (ph.p_type == PT_LOAD) {
                // Strict W^X Enforcement check
                if ((ph.p_flags & PF_W) && (ph.p_flags & PF_X)) {
                    throw LoaderException(LoaderErrorCategory::InvalidSegmentPermissions,
                                          "Segment requests simultaneous Write and Execute permissions (W^X violation)");
                }

                // File offset bounds
                if (ph.p_offset > data.size() || ph.p_filesz > (data.size() - ph.p_offset)) {
                    throw LoaderException(LoaderErrorCategory::TruncatedFile,
                                          "Segment p_offset + p_filesz extends beyond file boundaries");
                }

                // File size must not exceed memory size
                if (ph.p_filesz > ph.p_memsz) {
                    throw LoaderException(LoaderErrorCategory::InvalidSegmentSize,
                                          "Segment p_filesz cannot exceed p_memsz");
                }

                // Canonical address check
                const GuestVirtualAddress vaddr(ph.p_vaddr);
                if (!vaddr.is_canonical()) {
                    throw LoaderException(LoaderErrorCategory::AddressOverflow,
                                          "Segment p_vaddr is not in canonical 48-bit address space");
                }

                // Check memory range overflow
                if (ph.p_memsz > 0) {
                    if (ph.p_vaddr > (std::numeric_limits<std::uint64_t>::max() - (ph.p_memsz - 1))) {
                        throw LoaderException(LoaderErrorCategory::AddressOverflow,
                                              "Segment memory range overflows 64-bit integer limit");
                    }
                    if (ph.p_vaddr + ph.p_memsz > (std::numeric_limits<std::uint64_t>::max() - PAGE_MASK)) {
                        throw LoaderException(LoaderErrorCategory::AddressOverflow,
                                              "Segment memory range causes page-alignment integer overflow");
                    }
                    const GuestVirtualAddress end_vaddr(ph.p_vaddr + ph.p_memsz - 1);
                    if (!end_vaddr.is_canonical()) {
                        throw LoaderException(LoaderErrorCategory::AddressOverflow,
                                              "Segment memory range extends into non-canonical space");
                    }
                }

                // Alignment check
                if (ph.p_align > 1) {
                    if ((ph.p_align & (ph.p_align - 1)) != 0) {
                        throw LoaderException(LoaderErrorCategory::InvalidAlignment,
                                              "Segment alignment p_align must be a power of two");
                    }
                    if ((ph.p_vaddr % ph.p_align) != (ph.p_offset % ph.p_align)) {
                        throw LoaderException(LoaderErrorCategory::InvalidAlignment,
                                              "Segment p_vaddr must be congruent to p_offset modulo p_align");
                    }
                }
            }
        }

        // Validate overlapping PT_LOAD segments
        const auto load_segs = result.load_segments();
        for (std::size_t i = 0; i < load_segs.size(); ++i) {
            for (std::size_t j = i + 1; j < load_segs.size(); ++j) {
                const auto& s1 = load_segs[i];
                const auto& s2 = load_segs[j];
                const auto s1_start = s1.p_vaddr;
                const auto s1_end = s1.p_vaddr + s1.p_memsz;
                const auto s2_start = s2.p_vaddr;
                const auto s2_end = s2.p_vaddr + s2.p_memsz;

                // Segments overlap if max(start) < min(end)
                if (std::max(s1_start, s2_start) < std::min(s1_end, s2_end)) {
                    throw LoaderException(LoaderErrorCategory::OverlappingSegments,
                                          "Conflicting overlapping PT_LOAD virtual address ranges");
                }
            }
        }
    }

    // 10. Validate Section Headers Table (if present)
    if (ehdr.e_shnum > 0) {
        if (ehdr.e_shentsize != sizeof(Elf64_Shdr)) {
            throw LoaderException(LoaderErrorCategory::InvalidHeaderSize,
                                  "Section header entry size does not match sizeof(Elf64_Shdr)");
        }

        const auto max_shnum = std::numeric_limits<std::size_t>::max() / sizeof(Elf64_Shdr);
        if (ehdr.e_shnum > max_shnum) {
            throw LoaderException(LoaderErrorCategory::InvalidHeaderSize,
                                  "Section header count causes integer overflow");
        }

        const auto shdr_table_size = static_cast<std::size_t>(ehdr.e_shnum) * sizeof(Elf64_Shdr);
        if (ehdr.e_shoff > data.size() || shdr_table_size > (data.size() - ehdr.e_shoff)) {
            throw LoaderException(LoaderErrorCategory::TruncatedFile,
                                  "Section header table extends beyond file boundaries");
        }

        result.section_headers.resize(ehdr.e_shnum);
        std::memcpy(result.section_headers.data(), data.data() + ehdr.e_shoff, shdr_table_size);
    }

    return result;
}

ParsedElf64 Elf64Parser::parse_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        throw LoaderException(LoaderErrorCategory::IoError,
                              "Failed to open ELF file: " + path.string());
    }

    const auto file_size = file.tellg();
    if (file_size < 0) {
        throw LoaderException(LoaderErrorCategory::IoError,
                              "Failed to determine ELF file size: " + path.string());
    }

    std::vector<std::uint8_t> buffer(static_cast<std::size_t>(file_size));
    file.seekg(0, std::ios::beg);
    if (!file.read(reinterpret_cast<char*>(buffer.data()), file_size)) {
        throw LoaderException(LoaderErrorCategory::IoError,
                              "Failed to read ELF file data: " + path.string());
    }

    return parse(buffer);
}

} // namespace nexora
