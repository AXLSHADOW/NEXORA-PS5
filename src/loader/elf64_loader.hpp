#pragma once

#include "loader/elf64.hpp"
#include "loader/elf64_parser.hpp"
#include "loader/loader_error.hpp"
#include "memory/memory.hpp"
#include "memory/page_flags.hpp"
#include <filesystem>
#include <vector>

namespace nexora {

struct LoadedSegment {
    std::uint64_t virtual_address{0};
    std::size_t memory_size{0};
    std::size_t file_size{0};
    std::uint32_t elf_flags{0};
    PageFlags page_flags{PageFlags::None};
};

struct Elf64LoadResult {
    std::uint64_t entry_point{0};
    std::vector<LoadedSegment> segments;
    std::size_t total_file_bytes{0};
    std::size_t total_bss_bytes{0};
    std::uint64_t min_vaddr{0};
    std::uint64_t max_vaddr{0};
};

class Elf64Loader {
public:
    // Translate ELF segment flags (PF_R, PF_W, PF_X) into NEXORA PageFlags
    [[nodiscard]] static PageFlags translate_flags(std::uint32_t elf_flags) noexcept;

    // Load an already parsed ELF64 structure into guest memory
    [[nodiscard]] static Elf64LoadResult load(const ParsedElf64& parsed_elf, GuestMemory& memory);

    // Load an ELF64 binary file from filesystem path into guest memory
    [[nodiscard]] static Elf64LoadResult load_file(const std::filesystem::path& path, GuestMemory& memory);
};

} // namespace nexora
