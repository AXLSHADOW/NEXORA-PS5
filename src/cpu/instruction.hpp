#pragma once

#include <cstddef>
#include <cstdint>

namespace nexora {

enum class OperandSize : std::uint8_t {
    Byte = 1,
    Word = 2,
    Dword = 4,
    Qword = 8
};

struct RexPrefix {
    bool present{false};
    bool w{false}; // 1 = 64-bit operand size
    bool r{false}; // ModRM reg extension (bit 3)
    bool x{false}; // SIB index extension (bit 3)
    bool b{false}; // ModRM r/m, SIB base, or opcode reg extension (bit 3)
};

struct ModRm {
    bool present{false};
    std::uint8_t mod{0}; // 0 = indirect, 1 = disp8, 2 = disp32, 3 = register direct
    std::uint8_t reg{0}; // Register / opcode extension (0..7, extended by REX.R to 0..15)
    std::uint8_t rm{0};  // Register / memory base (0..7, extended by REX.B to 0..15)
};

struct Sib {
    bool present{false};
    std::uint8_t scale{1};      // 1, 2, 4, 8
    std::uint8_t index_reg{0};  // Extended by REX.X (0..15)
    bool has_index{false};      // False if index == 4 without REX.X
    std::uint8_t base_reg{0};   // Extended by REX.B (0..15)
    bool has_base{true};        // False if base == 5 and mod == 0
};

enum class AddressingMode : std::uint8_t {
    DirectRegister,
    MemoryBaseOnly,
    MemoryBaseDisp,
    MemorySib,
    MemoryRipRelative
};

enum class SegmentOverride : std::uint8_t {
    None,
    FS,
    GS
};

struct EffectiveAddress {
    AddressingMode mode{AddressingMode::DirectRegister};
    SegmentOverride segment{SegmentOverride::None};
    std::size_t base_reg{0};
    std::size_t index_reg{0};
    std::uint8_t scale{1};
    bool has_base{false};
    bool has_index{false};
    std::int64_t displacement{0};
};

enum class Mnemonic : std::uint16_t {
    Unknown,
    NOP,
    HLT,
    MOV,
    LEA,
    ADD,
    OR,
    ADC,
    SBB,
    AND,
    SUB,
    XOR,
    CMP,
    TEST,
    NOT,
    NEG,
    INC,
    DEC,
    PUSH,
    POP,
    CALL,
    RET,
    JMP,
    JO, JNO,
    JB, JAE,
    JE, JNE,
    JBE, JA,
    JS, JNS,
    JP, JNP,
    JL, JGE,
    JLE, JG
};

struct DecodedInstruction {
    Mnemonic mnemonic{Mnemonic::Unknown};
    RexPrefix rex{};
    ModRm modrm{};
    Sib sib{};
    EffectiveAddress ea{};
    OperandSize op_size{OperandSize::Dword};
    std::uint8_t opcode{0};
    bool is_two_byte_opcode{false};
    std::uint8_t opcode2{0};
    std::uint64_t immediate{0};
    std::int64_t displacement{0};
    std::uint8_t length{0}; // Total instruction bytes
    std::uint64_t instruction_rip{0}; // Guest RIP where instruction started
};

} // namespace nexora
