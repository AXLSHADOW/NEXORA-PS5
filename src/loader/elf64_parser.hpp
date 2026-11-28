#pragma once

#include "loader/elf64.hpp"
#include "loader/loader_error.hpp"
#include <filesystem>
#include <span>
#include <vector>

namespace nexora {

struct ParsedElf64 {
    Elf64_Ehdr header{};
    std::vector<Elf64_Phdr> program_headers;
    std::vector<Elf64_Shdr> section_headers;
    std::vector<std::uint8_t> raw_data;

    [[nodiscard]] bool is_valid() const noexcept { return !raw_data.empty(); }
    [[nodiscard]] std::uint64_t entry_point() const noexcept { return header.e_entry; }
    [[nodiscard]] std::vector<Elf64_Phdr> load_segments() const;
};

class Elf64Parser {
public:
    // Parse an ELF64 binary from raw memory bytes
    [[nodiscard]] static ParsedElf64 parse(std::span<const std::uint8_t> data);

    // Read and parse an ELF64 binary from file path
    [[nodiscard]] static ParsedElf64 parse_file(const std::filesystem::path& path);
};

} // namespace nexora
