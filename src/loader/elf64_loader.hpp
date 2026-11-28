#pragma once

#include "cpu/cpu.hpp"
#include "loader/elf64.hpp"
#include "loader/elf64_parser.hpp"
#include "loader/loader_error.hpp"
#include "memory/memory.hpp"
#include "memory/page_flags.hpp"
#include <filesystem>
#include <string>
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

struct StackAllocation {
    std::uint64_t guard_address{0};
    std::uint64_t stack_base{0};
    std::size_t stack_size{0};
    std::uint64_t initial_rsp{0};
};

enum class ExecutionStatus : std::uint8_t {
    Halted,
    InstructionLimitReached,
    Faulted
};

struct ExecutionResult {
    ExecutionStatus status{ExecutionStatus::Halted};
    std::uint64_t instructions_executed{0};
    int exit_code{0};
    std::string message;
};

class Elf64Loader {
public:
    // Translate ELF segment flags (PF_R, PF_W, PF_X) into PageFlags, enforcing strict W^X
    [[nodiscard]] static PageFlags translate_flags(std::uint32_t elf_flags);

    // Load an already parsed ELF64 structure into guest memory with failure-safe transactional rollback
    [[nodiscard]] static Elf64LoadResult load(const ParsedElf64& parsed_elf, GuestMemory& memory);

    // Load an ELF64 binary file from filesystem path into guest memory
    [[nodiscard]] static Elf64LoadResult load_file(const std::filesystem::path& path, GuestMemory& memory);

    // Setup guest user stack with bottom guard page, collision detection, and 16-byte alignment
    [[nodiscard]] static StackAllocation setup_user_stack(
        GuestMemory& memory,
        const Elf64LoadResult& load_result,
        std::uint64_t preferred_base = 0x7FFFFFF00000ull,
        std::size_t stack_size = 64 * 1024,
        std::size_t guard_size = 4096);

    // Run guest execution loop with strict exit-status reporting
    [[nodiscard]] static ExecutionResult run_guest_program(
        Cpu& cpu,
        std::uint64_t max_instructions = 1'000'000);
};

} // namespace nexora
