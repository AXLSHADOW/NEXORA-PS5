#include "cpu/registers.hpp"

namespace nexora {

namespace {
constexpr std::array<std::string_view, 16> REG64_NAMES = {
    "rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi",
    "r8",  "r9",  "r10", "r11", "r12", "r13", "r14", "r15"
};

constexpr std::array<std::string_view, 16> REG32_NAMES = {
    "eax",  "ecx",  "edx",  "ebx",  "esp",  "ebp",  "esi",  "edi",
    "r8d",  "r9d",  "r10d", "r11d", "r12d", "r13d", "r14d", "r15d"
};

constexpr std::array<std::string_view, 16> REG16_NAMES = {
    "ax",   "cx",   "dx",   "bx",   "sp",   "bp",   "si",   "di",
    "r8w",  "r9w",  "r10w", "r11w", "r12w", "r13w", "r14w", "r15w"
};

constexpr std::array<std::string_view, 16> REG8_NAMES_REX = {
    "al",   "cl",   "dl",   "bl",   "spl",  "bpl",  "sil",  "dil",
    "r8b",  "r9b",  "r10b", "r11b", "r12b", "r13b", "r14b", "r15b"
};

constexpr std::array<std::string_view, 8> REG8_NAMES_NOREX = {
    "al", "cl", "dl", "bl", "ah", "ch", "dh", "bh"
};
} // namespace

std::uint64_t CpuState::read_gpr64(std::size_t index) const noexcept {
    return gpr[index & 0xF];
}

void CpuState::write_gpr64(std::size_t index, std::uint64_t value) noexcept {
    gpr[index & 0xF] = value;
}

std::uint32_t CpuState::read_gpr32(std::size_t index) const noexcept {
    return static_cast<std::uint32_t>(gpr[index & 0xF] & 0xFFFFFFFFull);
}

void CpuState::write_gpr32(std::size_t index, std::uint32_t value) noexcept {
    // x86-64 architecture rule: 32-bit destination zero-extends to full 64-bit register
    gpr[index & 0xF] = static_cast<std::uint64_t>(value);
}

std::uint16_t CpuState::read_gpr16(std::size_t index) const noexcept {
    return static_cast<std::uint16_t>(gpr[index & 0xF] & 0xFFFFull);
}

void CpuState::write_gpr16(std::size_t index, std::uint16_t value) noexcept {
    // x86-64 rule: 16-bit destination leaves upper 48 bits unmodified
    auto& reg = gpr[index & 0xF];
    reg = (reg & ~0xFFFFull) | (static_cast<std::uint64_t>(value) & 0xFFFFull);
}

std::uint8_t CpuState::read_gpr8(std::size_t index, bool has_rex) const noexcept {
    const auto idx = index & 0xF;
    if (has_rex) {
        return static_cast<std::uint8_t>(gpr[idx] & 0xFFull);
    }
    if (idx < 4) {
        return static_cast<std::uint8_t>(gpr[idx] & 0xFFull);
    }
    if (idx < 8) {
        // AH (4), CH (5), DH (6), BH (7) access bits [15:8] of RAX, RCX, RDX, RBX
        const auto high_reg_index = idx - 4;
        return static_cast<std::uint8_t>((gpr[high_reg_index] >> 8) & 0xFFull);
    }
    return static_cast<std::uint8_t>(gpr[idx] & 0xFFull);
}

void CpuState::write_gpr8(std::size_t index, std::uint8_t value, bool has_rex) noexcept {
    const auto idx = index & 0xF;
    if (has_rex) {
        auto& reg = gpr[idx];
        reg = (reg & ~0xFFull) | (static_cast<std::uint64_t>(value) & 0xFFull);
        return;
    }
    if (idx < 4) {
        auto& reg = gpr[idx];
        reg = (reg & ~0xFFull) | (static_cast<std::uint64_t>(value) & 0xFFull);
        return;
    }
    if (idx < 8) {
        const auto high_reg_index = idx - 4;
        auto& reg = gpr[high_reg_index];
        reg = (reg & ~0xFF00ull) | ((static_cast<std::uint64_t>(value) & 0xFFull) << 8);
        return;
    }
    auto& reg = gpr[idx];
    reg = (reg & ~0xFFull) | (static_cast<std::uint64_t>(value) & 0xFFull);
}

void CpuState::reset() noexcept {
    gpr.fill(0);
    rip = 0;
    rflags = 0x202; // IF (bit 9) and reserved bit 1 set
    halted = false;
    instructions_executed = 0;
    fs_base = 0;
    gs_base = 0;
}

std::string_view get_reg64_name(std::size_t index) noexcept {
    return REG64_NAMES[index & 0xF];
}

std::string_view get_reg32_name(std::size_t index) noexcept {
    return REG32_NAMES[index & 0xF];
}

std::string_view get_reg16_name(std::size_t index) noexcept {
    return REG16_NAMES[index & 0xF];
}

std::string_view get_reg8_name(std::size_t index, bool has_rex) noexcept {
    if (has_rex) {
        return REG8_NAMES_REX[index & 0xF];
    }
    if (index < 8) {
        return REG8_NAMES_NOREX[index];
    }
    return REG8_NAMES_REX[index & 0xF];
}

} // namespace nexora
