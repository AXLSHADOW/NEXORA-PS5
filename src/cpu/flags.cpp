#include "cpu/flags.hpp"

namespace nexora {

std::uint64_t compute_flags_add64(std::uint64_t lhs, std::uint64_t rhs, std::uint64_t result) noexcept {
    std::uint64_t flags = RFLAGS_RESERVED_1;
    if (result < lhs) flags |= RFLAGS_CF;
    if (calculate_parity(static_cast<std::uint8_t>(result & 0xFF))) flags |= RFLAGS_PF;
    if (((lhs ^ rhs ^ result) & 0x10) != 0) flags |= RFLAGS_AF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & (1ull << 63)) != 0) flags |= RFLAGS_SF;
    if (((lhs ^ result) & (rhs ^ result) & (1ull << 63)) != 0) flags |= RFLAGS_OF;
    return flags;
}

std::uint64_t compute_flags_add32(std::uint32_t lhs, std::uint32_t rhs, std::uint32_t result) noexcept {
    std::uint64_t flags = RFLAGS_RESERVED_1;
    if (result < lhs) flags |= RFLAGS_CF;
    if (calculate_parity(static_cast<std::uint8_t>(result & 0xFF))) flags |= RFLAGS_PF;
    if (((lhs ^ rhs ^ result) & 0x10) != 0) flags |= RFLAGS_AF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & 0x80000000u) != 0) flags |= RFLAGS_SF;
    if (((lhs ^ result) & (rhs ^ result) & 0x80000000u) != 0) flags |= RFLAGS_OF;
    return flags;
}

std::uint64_t compute_flags_add16(std::uint16_t lhs, std::uint16_t rhs, std::uint16_t result) noexcept {
    std::uint64_t flags = RFLAGS_RESERVED_1;
    if (result < lhs) flags |= RFLAGS_CF;
    if (calculate_parity(static_cast<std::uint8_t>(result & 0xFF))) flags |= RFLAGS_PF;
    if (((lhs ^ rhs ^ result) & 0x10) != 0) flags |= RFLAGS_AF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & 0x8000u) != 0) flags |= RFLAGS_SF;
    if (((lhs ^ result) & (rhs ^ result) & 0x8000u) != 0) flags |= RFLAGS_OF;
    return flags;
}

std::uint64_t compute_flags_add8(std::uint8_t lhs, std::uint8_t rhs, std::uint8_t result) noexcept {
    std::uint64_t flags = RFLAGS_RESERVED_1;
    if (result < lhs) flags |= RFLAGS_CF;
    if (calculate_parity(result)) flags |= RFLAGS_PF;
    if (((lhs ^ rhs ^ result) & 0x10) != 0) flags |= RFLAGS_AF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & 0x80u) != 0) flags |= RFLAGS_SF;
    if (((lhs ^ result) & (rhs ^ result) & 0x80u) != 0) flags |= RFLAGS_OF;
    return flags;
}

std::uint64_t compute_flags_adc64(std::uint64_t lhs, std::uint64_t rhs, std::uint64_t carry_in, std::uint64_t result) noexcept {
    std::uint64_t flags = RFLAGS_RESERVED_1;
    const bool carry_out = (carry_in != 0) ? (result <= lhs) : (result < lhs);
    if (carry_out) flags |= RFLAGS_CF;
    if (calculate_parity(static_cast<std::uint8_t>(result & 0xFF))) flags |= RFLAGS_PF;
    if (((lhs ^ rhs ^ result) & 0x10) != 0) flags |= RFLAGS_AF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & (1ull << 63)) != 0) flags |= RFLAGS_SF;
    if (((lhs ^ result) & (rhs ^ result) & (1ull << 63)) != 0) flags |= RFLAGS_OF;
    return flags;
}

std::uint64_t compute_flags_adc32(std::uint32_t lhs, std::uint32_t rhs, std::uint32_t carry_in, std::uint32_t result) noexcept {
    std::uint64_t flags = RFLAGS_RESERVED_1;
    const bool carry_out = (carry_in != 0) ? (result <= lhs) : (result < lhs);
    if (carry_out) flags |= RFLAGS_CF;
    if (calculate_parity(static_cast<std::uint8_t>(result & 0xFF))) flags |= RFLAGS_PF;
    if (((lhs ^ rhs ^ result) & 0x10) != 0) flags |= RFLAGS_AF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & 0x80000000u) != 0) flags |= RFLAGS_SF;
    if (((lhs ^ result) & (rhs ^ result) & 0x80000000u) != 0) flags |= RFLAGS_OF;
    return flags;
}

std::uint64_t compute_flags_sub64(std::uint64_t lhs, std::uint64_t rhs, std::uint64_t result) noexcept {
    std::uint64_t flags = RFLAGS_RESERVED_1;
    if (lhs < rhs) flags |= RFLAGS_CF;
    if (calculate_parity(static_cast<std::uint8_t>(result & 0xFF))) flags |= RFLAGS_PF;
    if (((lhs ^ rhs ^ result) & 0x10) != 0) flags |= RFLAGS_AF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & (1ull << 63)) != 0) flags |= RFLAGS_SF;
    if (((lhs ^ rhs) & (lhs ^ result) & (1ull << 63)) != 0) flags |= RFLAGS_OF;
    return flags;
}

std::uint64_t compute_flags_sub32(std::uint32_t lhs, std::uint32_t rhs, std::uint32_t result) noexcept {
    std::uint64_t flags = RFLAGS_RESERVED_1;
    if (lhs < rhs) flags |= RFLAGS_CF;
    if (calculate_parity(static_cast<std::uint8_t>(result & 0xFF))) flags |= RFLAGS_PF;
    if (((lhs ^ rhs ^ result) & 0x10) != 0) flags |= RFLAGS_AF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & 0x80000000u) != 0) flags |= RFLAGS_SF;
    if (((lhs ^ rhs) & (lhs ^ result) & 0x80000000u) != 0) flags |= RFLAGS_OF;
    return flags;
}

std::uint64_t compute_flags_sub16(std::uint16_t lhs, std::uint16_t rhs, std::uint16_t result) noexcept {
    std::uint64_t flags = RFLAGS_RESERVED_1;
    if (lhs < rhs) flags |= RFLAGS_CF;
    if (calculate_parity(static_cast<std::uint8_t>(result & 0xFF))) flags |= RFLAGS_PF;
    if (((lhs ^ rhs ^ result) & 0x10) != 0) flags |= RFLAGS_AF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & 0x8000u) != 0) flags |= RFLAGS_SF;
    if (((lhs ^ rhs) & (lhs ^ result) & 0x8000u) != 0) flags |= RFLAGS_OF;
    return flags;
}

std::uint64_t compute_flags_sub8(std::uint8_t lhs, std::uint8_t rhs, std::uint8_t result) noexcept {
    std::uint64_t flags = RFLAGS_RESERVED_1;
    if (lhs < rhs) flags |= RFLAGS_CF;
    if (calculate_parity(result)) flags |= RFLAGS_PF;
    if (((lhs ^ rhs ^ result) & 0x10) != 0) flags |= RFLAGS_AF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & 0x80u) != 0) flags |= RFLAGS_SF;
    if (((lhs ^ rhs) & (lhs ^ result) & 0x80u) != 0) flags |= RFLAGS_OF;
    return flags;
}

std::uint64_t compute_flags_sbb64(std::uint64_t lhs, std::uint64_t rhs, std::uint64_t borrow_in, std::uint64_t result) noexcept {
    std::uint64_t flags = RFLAGS_RESERVED_1;
    const bool borrow_out = (borrow_in != 0) ? (lhs <= rhs) : (lhs < rhs);
    if (borrow_out) flags |= RFLAGS_CF;
    if (calculate_parity(static_cast<std::uint8_t>(result & 0xFF))) flags |= RFLAGS_PF;
    if (((lhs ^ rhs ^ result) & 0x10) != 0) flags |= RFLAGS_AF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & (1ull << 63)) != 0) flags |= RFLAGS_SF;
    if (((lhs ^ rhs) & (lhs ^ result) & (1ull << 63)) != 0) flags |= RFLAGS_OF;
    return flags;
}

std::uint64_t compute_flags_sbb32(std::uint32_t lhs, std::uint32_t rhs, std::uint32_t borrow_in, std::uint32_t result) noexcept {
    std::uint64_t flags = RFLAGS_RESERVED_1;
    const bool borrow_out = (borrow_in != 0) ? (lhs <= rhs) : (lhs < rhs);
    if (borrow_out) flags |= RFLAGS_CF;
    if (calculate_parity(static_cast<std::uint8_t>(result & 0xFF))) flags |= RFLAGS_PF;
    if (((lhs ^ rhs ^ result) & 0x10) != 0) flags |= RFLAGS_AF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & 0x80000000u) != 0) flags |= RFLAGS_SF;
    if (((lhs ^ rhs) & (lhs ^ result) & 0x80000000u) != 0) flags |= RFLAGS_OF;
    return flags;
}

std::uint64_t compute_flags_inc64(std::uint64_t lhs, std::uint64_t result, std::uint64_t old_flags) noexcept {
    std::uint64_t flags = old_flags & RFLAGS_CF; // Preserve CF
    flags |= RFLAGS_RESERVED_1;
    if (calculate_parity(static_cast<std::uint8_t>(result & 0xFF))) flags |= RFLAGS_PF;
    if (((lhs ^ 1ull ^ result) & 0x10) != 0) flags |= RFLAGS_AF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & (1ull << 63)) != 0) flags |= RFLAGS_SF;
    if (lhs == 0x7FFFFFFFFFFFFFFFull) flags |= RFLAGS_OF;
    return flags;
}

std::uint64_t compute_flags_inc32(std::uint32_t lhs, std::uint32_t result, std::uint64_t old_flags) noexcept {
    std::uint64_t flags = old_flags & RFLAGS_CF; // Preserve CF
    flags |= RFLAGS_RESERVED_1;
    if (calculate_parity(static_cast<std::uint8_t>(result & 0xFF))) flags |= RFLAGS_PF;
    if (((lhs ^ 1u ^ result) & 0x10) != 0) flags |= RFLAGS_AF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & 0x80000000u) != 0) flags |= RFLAGS_SF;
    if (lhs == 0x7FFFFFFFu) flags |= RFLAGS_OF;
    return flags;
}

std::uint64_t compute_flags_dec64(std::uint64_t lhs, std::uint64_t result, std::uint64_t old_flags) noexcept {
    std::uint64_t flags = old_flags & RFLAGS_CF; // Preserve CF
    flags |= RFLAGS_RESERVED_1;
    if (calculate_parity(static_cast<std::uint8_t>(result & 0xFF))) flags |= RFLAGS_PF;
    if (((lhs ^ 1ull ^ result) & 0x10) != 0) flags |= RFLAGS_AF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & (1ull << 63)) != 0) flags |= RFLAGS_SF;
    if (lhs == 0x8000000000000000ull) flags |= RFLAGS_OF;
    return flags;
}

std::uint64_t compute_flags_dec32(std::uint32_t lhs, std::uint32_t result, std::uint64_t old_flags) noexcept {
    std::uint64_t flags = old_flags & RFLAGS_CF; // Preserve CF
    flags |= RFLAGS_RESERVED_1;
    if (calculate_parity(static_cast<std::uint8_t>(result & 0xFF))) flags |= RFLAGS_PF;
    if (((lhs ^ 1u ^ result) & 0x10) != 0) flags |= RFLAGS_AF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & 0x80000000u) != 0) flags |= RFLAGS_SF;
    if (lhs == 0x80000000u) flags |= RFLAGS_OF;
    return flags;
}

std::uint64_t compute_flags_neg64(std::uint64_t src, std::uint64_t result) noexcept {
    std::uint64_t flags = RFLAGS_RESERVED_1;
    if (src != 0) flags |= RFLAGS_CF;
    if (calculate_parity(static_cast<std::uint8_t>(result & 0xFF))) flags |= RFLAGS_PF;
    if (((src ^ result) & 0x10) != 0) flags |= RFLAGS_AF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & (1ull << 63)) != 0) flags |= RFLAGS_SF;
    if (src == 0x8000000000000000ull) flags |= RFLAGS_OF;
    return flags;
}

std::uint64_t compute_flags_neg32(std::uint32_t src, std::uint32_t result) noexcept {
    std::uint64_t flags = RFLAGS_RESERVED_1;
    if (src != 0) flags |= RFLAGS_CF;
    if (calculate_parity(static_cast<std::uint8_t>(result & 0xFF))) flags |= RFLAGS_PF;
    if (((src ^ result) & 0x10) != 0) flags |= RFLAGS_AF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & 0x80000000u) != 0) flags |= RFLAGS_SF;
    if (src == 0x80000000u) flags |= RFLAGS_OF;
    return flags;
}

std::uint64_t compute_flags_logic64(std::uint64_t result) noexcept {
    std::uint64_t flags = RFLAGS_RESERVED_1;
    if (calculate_parity(static_cast<std::uint8_t>(result & 0xFF))) flags |= RFLAGS_PF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & (1ull << 63)) != 0) flags |= RFLAGS_SF;
    // CF and OF cleared per x86 spec
    return flags;
}

std::uint64_t compute_flags_logic32(std::uint32_t result) noexcept {
    std::uint64_t flags = RFLAGS_RESERVED_1;
    if (calculate_parity(static_cast<std::uint8_t>(result & 0xFF))) flags |= RFLAGS_PF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & 0x80000000u) != 0) flags |= RFLAGS_SF;
    // CF and OF cleared
    return flags;
}

std::uint64_t compute_flags_logic16(std::uint16_t result) noexcept {
    std::uint64_t flags = RFLAGS_RESERVED_1;
    if (calculate_parity(static_cast<std::uint8_t>(result & 0xFF))) flags |= RFLAGS_PF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & 0x8000u) != 0) flags |= RFLAGS_SF;
    return flags;
}

std::uint64_t compute_flags_logic8(std::uint8_t result) noexcept {
    std::uint64_t flags = RFLAGS_RESERVED_1;
    if (calculate_parity(result)) flags |= RFLAGS_PF;
    if (result == 0) flags |= RFLAGS_ZF;
    if ((result & 0x80u) != 0) flags |= RFLAGS_SF;
    return flags;
}

} // namespace nexora
