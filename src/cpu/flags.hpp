#pragma once

#include <cstdint>

namespace nexora {

// x86-64 RFLAGS bit masks
inline constexpr std::uint64_t RFLAGS_CF = 1ull << 0;  // Carry Flag
inline constexpr std::uint64_t RFLAGS_RESERVED_1 = 1ull << 1; // Always 1 in x86
inline constexpr std::uint64_t RFLAGS_PF = 1ull << 2;  // Parity Flag
inline constexpr std::uint64_t RFLAGS_AF = 1ull << 4;  // Auxiliary Carry Flag
inline constexpr std::uint64_t RFLAGS_ZF = 1ull << 6;  // Zero Flag
inline constexpr std::uint64_t RFLAGS_SF = 1ull << 7;  // Sign Flag
inline constexpr std::uint64_t RFLAGS_TF = 1ull << 8;  // Trap Flag
inline constexpr std::uint64_t RFLAGS_IF = 1ull << 9;  // Interrupt Enable Flag
inline constexpr std::uint64_t RFLAGS_DF = 1ull << 10; // Direction Flag
inline constexpr std::uint64_t RFLAGS_OF = 1ull << 11; // Overflow Flag

// Mask of the 6 standard status flags
inline constexpr std::uint64_t RFLAGS_STATUS_MASK = 
    RFLAGS_CF | RFLAGS_PF | RFLAGS_AF | RFLAGS_ZF | RFLAGS_SF | RFLAGS_OF;

// Calculate Parity Flag (true if even number of 1s in lowest byte)
[[nodiscard]] constexpr bool calculate_parity(std::uint8_t value) noexcept {
    value ^= value >> 4;
    value ^= value >> 2;
    value ^= value >> 1;
    return (~value & 1) != 0;
}

// Compute status flags for ADD operations
[[nodiscard]] std::uint64_t compute_flags_add64(std::uint64_t lhs, std::uint64_t rhs, std::uint64_t result) noexcept;
[[nodiscard]] std::uint64_t compute_flags_add32(std::uint32_t lhs, std::uint32_t rhs, std::uint32_t result) noexcept;
[[nodiscard]] std::uint64_t compute_flags_add16(std::uint16_t lhs, std::uint16_t rhs, std::uint16_t result) noexcept;
[[nodiscard]] std::uint64_t compute_flags_add8(std::uint8_t lhs, std::uint8_t rhs, std::uint8_t result) noexcept;

// Compute status flags for ADC operations
[[nodiscard]] std::uint64_t compute_flags_adc64(std::uint64_t lhs, std::uint64_t rhs, std::uint64_t carry_in, std::uint64_t result) noexcept;
[[nodiscard]] std::uint64_t compute_flags_adc32(std::uint32_t lhs, std::uint32_t rhs, std::uint32_t carry_in, std::uint32_t result) noexcept;

// Compute status flags for SUB/CMP operations
[[nodiscard]] std::uint64_t compute_flags_sub64(std::uint64_t lhs, std::uint64_t rhs, std::uint64_t result) noexcept;
[[nodiscard]] std::uint64_t compute_flags_sub32(std::uint32_t lhs, std::uint32_t rhs, std::uint32_t result) noexcept;
[[nodiscard]] std::uint64_t compute_flags_sub16(std::uint16_t lhs, std::uint16_t rhs, std::uint16_t result) noexcept;
[[nodiscard]] std::uint64_t compute_flags_sub8(std::uint8_t lhs, std::uint8_t rhs, std::uint8_t result) noexcept;

// Compute status flags for SBB operations
[[nodiscard]] std::uint64_t compute_flags_sbb64(std::uint64_t lhs, std::uint64_t rhs, std::uint64_t borrow_in, std::uint64_t result) noexcept;
[[nodiscard]] std::uint64_t compute_flags_sbb32(std::uint32_t lhs, std::uint32_t rhs, std::uint32_t borrow_in, std::uint32_t result) noexcept;

// Compute status flags for INC/DEC operations (preserves CF!)
[[nodiscard]] std::uint64_t compute_flags_inc64(std::uint64_t lhs, std::uint64_t result, std::uint64_t old_flags) noexcept;
[[nodiscard]] std::uint64_t compute_flags_inc32(std::uint32_t lhs, std::uint32_t result, std::uint64_t old_flags) noexcept;
[[nodiscard]] std::uint64_t compute_flags_dec64(std::uint64_t lhs, std::uint64_t result, std::uint64_t old_flags) noexcept;
[[nodiscard]] std::uint64_t compute_flags_dec32(std::uint32_t lhs, std::uint32_t result, std::uint64_t old_flags) noexcept;

// Compute status flags for NEG operations
[[nodiscard]] std::uint64_t compute_flags_neg64(std::uint64_t src, std::uint64_t result) noexcept;
[[nodiscard]] std::uint64_t compute_flags_neg32(std::uint32_t src, std::uint32_t result) noexcept;

// Compute status flags for logical operations (AND, OR, XOR, TEST)
// Logic clears CF and OF; computes SF, ZF, PF; AF is undefined (cleared here)
[[nodiscard]] std::uint64_t compute_flags_logic64(std::uint64_t result) noexcept;
[[nodiscard]] std::uint64_t compute_flags_logic32(std::uint32_t result) noexcept;
[[nodiscard]] std::uint64_t compute_flags_logic16(std::uint16_t result) noexcept;
[[nodiscard]] std::uint64_t compute_flags_logic8(std::uint8_t result) noexcept;

} // namespace nexora
