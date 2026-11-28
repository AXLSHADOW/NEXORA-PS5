#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace nexora {

enum class Reg64 : std::size_t {
    RAX = 0, RCX = 1, RDX = 2, RBX = 3,
    RSP = 4, RBP = 5, RSI = 6, RDI = 7,
    R8  = 8, R9  = 9, R10 = 10, R11 = 11,
    R12 = 12, R13 = 13, R14 = 14, R15 = 15
};

enum class Reg32 : std::size_t {
    EAX = 0, ECX = 1, EDX = 2, EBX = 3,
    ESP = 4, EBP = 5, ESI = 6, EDI = 7,
    R8D = 8, R9D = 9, R10D = 10, R11D = 11,
    R12D = 12, R13D = 13, R14D = 14, R15D = 15
};

enum class Reg16 : std::size_t {
    AX = 0, CX = 1, DX = 2, BX = 3,
    SP = 4, BP = 5, SI = 6, DI = 7,
    R8W = 8, R9W = 9, R10W = 10, R11W = 11,
    R12W = 12, R13W = 13, R14W = 14, R15W = 15
};

enum class Reg8 : std::size_t {
    AL = 0, CL = 1, DL = 2, BL = 3,
    AH_OR_SPL = 4, CH_OR_BPL = 5, DH_OR_SIL = 6, BH_OR_DIL = 7,
    R8B = 8, R9B = 9, R10B = 10, R11B = 11,
    R12B = 12, R13B = 13, R14B = 14, R15B = 15
};

struct CpuState {
    std::array<std::uint64_t, 16> gpr{};
    std::uint64_t rip{0};
    std::uint64_t rflags{0x202}; // IF (bit 9) and reserved bit 1 set by default
    bool halted{false};
    std::uint64_t instructions_executed{0};
    std::uint64_t fs_base{0};
    std::uint64_t gs_base{0};

    [[nodiscard]] std::uint64_t read_gpr64(std::size_t index) const noexcept;
    void write_gpr64(std::size_t index, std::uint64_t value) noexcept;

    [[nodiscard]] std::uint32_t read_gpr32(std::size_t index) const noexcept;
    // Note: Writing a 32-bit subregister ZERO-EXTENDS to 64 bits per x86-64 spec
    void write_gpr32(std::size_t index, std::uint32_t value) noexcept;

    [[nodiscard]] std::uint16_t read_gpr16(std::size_t index) const noexcept;
    // Note: Writing a 16-bit subregister preserves the upper 48 bits
    void write_gpr16(std::size_t index, std::uint16_t value) noexcept;

    [[nodiscard]] std::uint8_t read_gpr8(std::size_t index, bool has_rex) const noexcept;
    // Note: Writing an 8-bit subregister preserves upper bits
    void write_gpr8(std::size_t index, std::uint8_t value, bool has_rex) noexcept;

    void reset() noexcept;
};

std::string_view get_reg64_name(std::size_t index) noexcept;
std::string_view get_reg32_name(std::size_t index) noexcept;
std::string_view get_reg16_name(std::size_t index) noexcept;
std::string_view get_reg8_name(std::size_t index, bool has_rex) noexcept;

} // namespace nexora
