#include "cpu/decoder.hpp"

namespace nexora {

InstructionDecoder::InstructionDecoder(const GuestMemory& memory)
    : memory_(&memory) {}

void InstructionDecoder::parse_modrm_sib(Reader& reader, DecodedInstruction& instr) const {
    const auto modrm_byte = reader.read8();
    instr.modrm.present = true;
    instr.modrm.mod = static_cast<std::uint8_t>((modrm_byte >> 6) & 3);
    instr.modrm.reg = static_cast<std::uint8_t>(((modrm_byte >> 3) & 7) | (instr.rex.r ? 8 : 0));
    instr.modrm.rm = static_cast<std::uint8_t>((modrm_byte & 7) | (instr.rex.b ? 8 : 0));

    if (instr.modrm.mod == 3) {
        // Direct register
        instr.ea.mode = AddressingMode::DirectRegister;
        instr.ea.base_reg = instr.modrm.rm;
        instr.ea.has_base = true;
        return;
    }

    // Memory addressing
    const auto raw_rm = modrm_byte & 7;
    if (raw_rm == 4) {
        // SIB byte follows
        const auto sib_byte = reader.read8();
        instr.sib.present = true;
        instr.sib.scale = static_cast<std::uint8_t>(1 << ((sib_byte >> 6) & 3));
        const auto raw_index = (sib_byte >> 3) & 7;
        const auto raw_base = sib_byte & 7;

        instr.sib.has_index = (raw_index != 4) || instr.rex.x;
        instr.sib.index_reg = static_cast<std::uint8_t>(raw_index | (instr.rex.x ? 8 : 0));

        instr.ea.mode = AddressingMode::MemorySib;
        instr.ea.scale = instr.sib.scale;
        instr.ea.has_index = instr.sib.has_index;
        instr.ea.index_reg = instr.sib.index_reg;

        if (raw_base == 5 && instr.modrm.mod == 0) {
            // No base register; 32-bit signed displacement
            instr.sib.has_base = false;
            instr.ea.has_base = false;
            const auto disp32 = static_cast<std::int32_t>(reader.read32());
            instr.displacement = disp32;
            instr.ea.displacement = disp32;
        } else {
            instr.sib.has_base = true;
            instr.sib.base_reg = static_cast<std::uint8_t>(raw_base | (instr.rex.b ? 8 : 0));
            instr.ea.has_base = true;
            instr.ea.base_reg = instr.sib.base_reg;

            if (instr.modrm.mod == 1) {
                const auto disp8 = static_cast<std::int8_t>(reader.read8());
                instr.displacement = disp8;
                instr.ea.displacement = disp8;
            } else if (instr.modrm.mod == 2) {
                const auto disp32 = static_cast<std::int32_t>(reader.read32());
                instr.displacement = disp32;
                instr.ea.displacement = disp32;
            }
        }
    } else if (instr.modrm.mod == 0 && raw_rm == 5) {
        // RIP-relative addressing in 64-bit mode
        instr.ea.mode = AddressingMode::MemoryRipRelative;
        instr.ea.has_base = false;
        instr.ea.has_index = false;
        const auto disp32 = static_cast<std::int32_t>(reader.read32());
        instr.displacement = disp32;
        instr.ea.displacement = disp32;
    } else {
        // Standard base + displacement
        instr.ea.has_base = true;
        instr.ea.base_reg = instr.modrm.rm;
        if (instr.modrm.mod == 0) {
            instr.ea.mode = AddressingMode::MemoryBaseOnly;
        } else if (instr.modrm.mod == 1) {
            instr.ea.mode = AddressingMode::MemoryBaseDisp;
            const auto disp8 = static_cast<std::int8_t>(reader.read8());
            instr.displacement = disp8;
            instr.ea.displacement = disp8;
        } else if (instr.modrm.mod == 2) {
            instr.ea.mode = AddressingMode::MemoryBaseDisp;
            const auto disp32 = static_cast<std::int32_t>(reader.read32());
            instr.displacement = disp32;
            instr.ea.displacement = disp32;
        }
    }
}

DecodedInstruction InstructionDecoder::decode(std::uint64_t rip) const {
    if (!memory_) {
        throw DecodeException(rip, "Decoder cannot decode: No guest memory bound to decoder");
    }

    Reader reader{*memory_, rip, rip};
    DecodedInstruction instr{};
    instr.instruction_rip = rip;

    bool has_operand_size_override = false;
    SegmentOverride seg_override = SegmentOverride::None;
    RexPrefix rex{};

    // 1. Fetch prefixes (max 15 bytes total instruction length enforced by Reader)
    while (true) {
        const auto byte = reader.read8();

        // Reject unsupported x86-64 instruction prefixes deterministically
        if (byte == 0xF0 /* LOCK */ || byte == 0xF2 /* REPNE */ || byte == 0xF3 /* REP */ ||
            byte == 0x67 /* Address size override */ || byte == 0x2E /* CS override */ ||
            byte == 0x36 /* SS override */ || byte == 0x3E /* DS override */ || byte == 0x26 /* ES override */) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "Unsupported instruction prefix: 0x%02X", byte);
            throw DecodeException(rip, buf);
        }

        if (byte == 0x66) {
            has_operand_size_override = true;
            rex = {}; // Legacy prefix cancels prior REX in x86-64
            continue;
        }
        if (byte == 0x64) {
            seg_override = SegmentOverride::FS;
            rex = {}; // Legacy prefix cancels prior REX in x86-64
            continue;
        }
        if (byte == 0x65) {
            seg_override = SegmentOverride::GS;
            rex = {}; // Legacy prefix cancels prior REX in x86-64
            continue;
        }
        // REX prefix: 0x40 to 0x4F
        if ((byte & 0xF0) == 0x40) {
            rex.present = true;
            rex.w = (byte & 0x08) != 0;
            rex.r = (byte & 0x04) != 0;
            rex.x = (byte & 0x02) != 0;
            rex.b = (byte & 0x01) != 0;
            continue;
        }

        // First non-prefix byte is opcode
        instr.opcode = byte;
        break;
    }

    instr.ea.segment = seg_override;
    instr.rex = rex;

    // Default operand size: 32-bit (Dword) unless REX.W (Qword) or 0x66 (Word)
    if (instr.rex.w) {
        instr.op_size = OperandSize::Qword;
    } else if (has_operand_size_override) {
        instr.op_size = OperandSize::Word;
    } else {
        instr.op_size = OperandSize::Dword;
    }

    // 2. Decode opcodes
    if (instr.opcode == 0x0F) {
        // Two-byte opcode escape
        instr.is_two_byte_opcode = true;
        instr.opcode2 = reader.read8();

        if (instr.opcode2 >= 0x80 && instr.opcode2 <= 0x8F) {
            // Near conditional jumps Jcc rel32
            const auto cond = instr.opcode2 & 0x0F;
            const Mnemonic jcc_table[] = {
                Mnemonic::JO,  Mnemonic::JNO, Mnemonic::JB,  Mnemonic::JAE,
                Mnemonic::JE,  Mnemonic::JNE, Mnemonic::JBE, Mnemonic::JA,
                Mnemonic::JS,  Mnemonic::JNS, Mnemonic::JP,  Mnemonic::JNP,
                Mnemonic::JL,  Mnemonic::JGE, Mnemonic::JLE, Mnemonic::JG
            };
            instr.mnemonic = jcc_table[cond];
            instr.displacement = static_cast<std::int32_t>(reader.read32());
            instr.length = reader.bytes_read();
            return instr;
        }
        throw DecodeException(rip, "Unsupported two-byte opcode 0x0F 0x" + std::to_string(instr.opcode2));
    }

    // Single-byte opcodes
    switch (instr.opcode) {
        case 0x90: // NOP
            instr.mnemonic = Mnemonic::NOP;
            break;

        case 0xF4: // HLT
            instr.mnemonic = Mnemonic::HLT;
            break;

        // PUSH reg: 0x50..0x57
        case 0x50: case 0x51: case 0x52: case 0x53:
        case 0x54: case 0x55: case 0x56: case 0x57:
            instr.mnemonic = Mnemonic::PUSH;
            instr.op_size = OperandSize::Qword;
            instr.ea.mode = AddressingMode::DirectRegister;
            instr.ea.base_reg = static_cast<std::size_t>((instr.opcode - 0x50) | (instr.rex.b ? 8 : 0));
            instr.ea.has_base = true;
            break;

        // POP reg: 0x58..0x5F
        case 0x58: case 0x59: case 0x5A: case 0x5B:
        case 0x5C: case 0x5D: case 0x5E: case 0x5F:
            instr.mnemonic = Mnemonic::POP;
            instr.op_size = OperandSize::Qword;
            instr.ea.mode = AddressingMode::DirectRegister;
            instr.ea.base_reg = static_cast<std::size_t>((instr.opcode - 0x58) | (instr.rex.b ? 8 : 0));
            instr.ea.has_base = true;
            break;

        case 0x6A: // PUSH imm8
            instr.mnemonic = Mnemonic::PUSH;
            instr.op_size = OperandSize::Qword;
            instr.immediate = static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int8_t>(reader.read8())));
            break;

        case 0x68: // PUSH imm32
            instr.mnemonic = Mnemonic::PUSH;
            instr.op_size = OperandSize::Qword;
            instr.immediate = static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(reader.read32())));
            break;

        // MOV reg, imm (0xB8..0xBF)
        case 0xB8: case 0xB9: case 0xBA: case 0xBB:
        case 0xBC: case 0xBD: case 0xBE: case 0xBF: {
            instr.mnemonic = Mnemonic::MOV;
            instr.ea.mode = AddressingMode::DirectRegister;
            instr.ea.base_reg = static_cast<std::size_t>((instr.opcode - 0xB8) | (instr.rex.b ? 8 : 0));
            instr.ea.has_base = true;
            if (instr.rex.w) {
                instr.op_size = OperandSize::Qword;
                instr.immediate = reader.read64();
            } else {
                instr.op_size = OperandSize::Dword;
                instr.immediate = reader.read32();
            }
            break;
        }

        // MOV r/m8, imm8
        case 0xC6: {
            parse_modrm_sib(reader, instr);
            instr.op_size = OperandSize::Byte;
            const auto subop = (instr.modrm.reg & 7);
            if (subop == 0) {
                instr.mnemonic = Mnemonic::MOV;
                instr.immediate = reader.read8();
            } else {
                throw DecodeException(rip, "Unsupported 0xC6 extension /" + std::to_string(subop));
            }
            break;
        }

        // MOV r/m, imm32
        case 0xC7: {
            parse_modrm_sib(reader, instr);
            const auto subop = (instr.modrm.reg & 7);
            if (subop == 0) {
                instr.mnemonic = Mnemonic::MOV;
                if (instr.op_size == OperandSize::Qword) {
                    instr.immediate = static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(reader.read32())));
                } else if (instr.op_size == OperandSize::Word) {
                    instr.immediate = reader.read16();
                } else {
                    instr.immediate = reader.read32();
                }
            } else {
                throw DecodeException(rip, "Unsupported 0xC7 extension /" + std::to_string(subop));
            }
            break;
        }

        // MOV r/m8, r8
        case 0x88:
            parse_modrm_sib(reader, instr);
            instr.op_size = OperandSize::Byte;
            instr.mnemonic = Mnemonic::MOV;
            break;

        // MOV r/m, r
        case 0x89:
            parse_modrm_sib(reader, instr);
            instr.mnemonic = Mnemonic::MOV;
            break;

        // MOV r8, r/m8
        case 0x8A:
            parse_modrm_sib(reader, instr);
            instr.op_size = OperandSize::Byte;
            instr.mnemonic = Mnemonic::MOV;
            break;

        // MOV r, r/m
        case 0x8B:
            parse_modrm_sib(reader, instr);
            instr.mnemonic = Mnemonic::MOV;
            break;

        // LEA r, m
        case 0x8D:
            parse_modrm_sib(reader, instr);
            if (instr.modrm.mod == 3) {
                throw DecodeException(rip, "LEA requires memory operand");
            }
            instr.mnemonic = Mnemonic::LEA;
            break;

        // Short conditional jumps Jcc rel8: 0x70..0x7F
        case 0x70: case 0x71: case 0x72: case 0x73:
        case 0x74: case 0x75: case 0x76: case 0x77:
        case 0x78: case 0x79: case 0x7A: case 0x7B:
        case 0x7C: case 0x7D: case 0x7E: case 0x7F: {
            const auto cond = instr.opcode & 0x0F;
            const Mnemonic jcc_table[] = {
                Mnemonic::JO,  Mnemonic::JNO, Mnemonic::JB,  Mnemonic::JAE,
                Mnemonic::JE,  Mnemonic::JNE, Mnemonic::JBE, Mnemonic::JA,
                Mnemonic::JS,  Mnemonic::JNS, Mnemonic::JP,  Mnemonic::JNP,
                Mnemonic::JL,  Mnemonic::JGE, Mnemonic::JLE, Mnemonic::JG
            };
            instr.mnemonic = jcc_table[cond];
            instr.displacement = static_cast<std::int8_t>(reader.read8());
            break;
        }

        // JMP rel8
        case 0xEB:
            instr.mnemonic = Mnemonic::JMP;
            instr.displacement = static_cast<std::int8_t>(reader.read8());
            break;

        // JMP rel32
        case 0xE9:
            instr.mnemonic = Mnemonic::JMP;
            instr.displacement = static_cast<std::int32_t>(reader.read32());
            break;

        // CALL rel32
        case 0xE8:
            instr.mnemonic = Mnemonic::CALL;
            instr.displacement = static_cast<std::int32_t>(reader.read32());
            break;

        // RET near
        case 0xC3:
            instr.mnemonic = Mnemonic::RET;
            instr.immediate = 0;
            break;

        // RET imm16
        case 0xC2:
            instr.mnemonic = Mnemonic::RET;
            instr.immediate = reader.read16();
            break;

        // Standard 2-operand ALU operations:
        // ADD (00..05), OR (08..0D), ADC (10..15), SBB (18..1D),
        // AND (20..25), SUB (28..2D), XOR (30..35), CMP (38..3D)
        case 0x00: case 0x01: case 0x02: case 0x03: case 0x04: case 0x05: // ADD
        case 0x08: case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D: // OR
        case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: // ADC
        case 0x18: case 0x19: case 0x1A: case 0x1B: case 0x1C: case 0x1D: // SBB
        case 0x20: case 0x21: case 0x22: case 0x23: case 0x24: case 0x25: // AND
        case 0x28: case 0x29: case 0x2A: case 0x2B: case 0x2C: case 0x2D: // SUB
        case 0x30: case 0x31: case 0x32: case 0x33: case 0x34: case 0x35: // XOR
        case 0x38: case 0x39: case 0x3A: case 0x3B: case 0x3C: case 0x3D: // CMP
        {
            const auto alu_op = (instr.opcode >> 3) & 7;
            const Mnemonic table[] = {
                Mnemonic::ADD, Mnemonic::OR,  Mnemonic::ADC, Mnemonic::SBB,
                Mnemonic::AND, Mnemonic::SUB, Mnemonic::XOR, Mnemonic::CMP
            };
            instr.mnemonic = table[alu_op];
            const auto form = instr.opcode & 7;
            if (form == 0) {
                // r/m8, r8
                parse_modrm_sib(reader, instr);
                instr.op_size = OperandSize::Byte;
            } else if (form == 1) {
                // r/m, r
                parse_modrm_sib(reader, instr);
            } else if (form == 2) {
                // r8, r/m8
                parse_modrm_sib(reader, instr);
                instr.op_size = OperandSize::Byte;
            } else if (form == 3) {
                // r, r/m
                parse_modrm_sib(reader, instr);
            } else if (form == 4) {
                // AL, imm8
                instr.op_size = OperandSize::Byte;
                instr.ea.mode = AddressingMode::DirectRegister;
                instr.ea.base_reg = 0; // AL
                instr.ea.has_base = true;
                instr.immediate = reader.read8();
            } else if (form == 5) {
                // rAX, imm32
                instr.ea.mode = AddressingMode::DirectRegister;
                instr.ea.base_reg = 0; // rAX
                instr.ea.has_base = true;
                if (instr.op_size == OperandSize::Qword) {
                    instr.immediate = static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(reader.read32())));
                } else if (instr.op_size == OperandSize::Word) {
                    instr.immediate = reader.read16();
                } else {
                    instr.immediate = reader.read32();
                }
            }
            break;
        }

        // Group 1: 0x80 (r/m8, imm8), 0x81 (r/m, imm32), 0x83 (r/m, imm8 sign-ext)
        case 0x80:
        case 0x81:
        case 0x83: {
            parse_modrm_sib(reader, instr);
            const auto subop = instr.modrm.reg & 7;
            const Mnemonic table[] = {
                Mnemonic::ADD, Mnemonic::OR,  Mnemonic::ADC, Mnemonic::SBB,
                Mnemonic::AND, Mnemonic::SUB, Mnemonic::XOR, Mnemonic::CMP
            };
            instr.mnemonic = table[subop];

            if (instr.opcode == 0x80) {
                instr.op_size = OperandSize::Byte;
                instr.immediate = reader.read8();
            } else if (instr.opcode == 0x81) {
                if (instr.op_size == OperandSize::Qword) {
                    instr.immediate = static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(reader.read32())));
                } else if (instr.op_size == OperandSize::Word) {
                    instr.immediate = reader.read16();
                } else {
                    instr.immediate = reader.read32();
                }
            } else { // 0x83: sign-extended imm8
                const auto imm8_val = static_cast<std::int8_t>(reader.read8());
                if (instr.op_size == OperandSize::Qword) {
                    instr.immediate = static_cast<std::uint64_t>(static_cast<std::int64_t>(imm8_val));
                } else if (instr.op_size == OperandSize::Word) {
                    instr.immediate = static_cast<std::uint16_t>(static_cast<std::int16_t>(imm8_val));
                } else {
                    instr.immediate = static_cast<std::uint32_t>(static_cast<std::int32_t>(imm8_val));
                }
            }
            break;
        }

        // TEST r/m8, r8
        case 0x84:
            parse_modrm_sib(reader, instr);
            instr.op_size = OperandSize::Byte;
            instr.mnemonic = Mnemonic::TEST;
            break;

        // TEST r/m, r
        case 0x85:
            parse_modrm_sib(reader, instr);
            instr.mnemonic = Mnemonic::TEST;
            break;

        // Group 3: 0xF6 (8-bit) and 0xF7 (16/32/64-bit)
        case 0xF6:
        case 0xF7: {
            parse_modrm_sib(reader, instr);
            if (instr.opcode == 0xF6) instr.op_size = OperandSize::Byte;
            const auto subop = instr.modrm.reg & 7;
            switch (subop) {
                case 0: // TEST r/m, imm
                    instr.mnemonic = Mnemonic::TEST;
                    if (instr.opcode == 0xF6) {
                        instr.immediate = reader.read8();
                    } else if (instr.op_size == OperandSize::Word) {
                        instr.immediate = reader.read16();
                    } else {
                        instr.immediate = reader.read32();
                    }
                    break;
                case 2: // NOT r/m
                    instr.mnemonic = Mnemonic::NOT;
                    break;
                case 3: // NEG r/m
                    instr.mnemonic = Mnemonic::NEG;
                    break;
                default:
                    throw DecodeException(rip, "Unsupported 0xF6/0xF7 extension /" + std::to_string(subop));
            }
            break;
        }

        // Group 4 & 5: 0xFE & 0xFF
        case 0xFE: {
            parse_modrm_sib(reader, instr);
            instr.op_size = OperandSize::Byte;
            const auto subop = instr.modrm.reg & 7;
            if (subop == 0) instr.mnemonic = Mnemonic::INC;
            else if (subop == 1) instr.mnemonic = Mnemonic::DEC;
            else throw DecodeException(rip, "Unsupported 0xFE extension /" + std::to_string(subop));
            break;
        }

        case 0xFF: {
            parse_modrm_sib(reader, instr);
            const auto subop = instr.modrm.reg & 7;
            switch (subop) {
                case 0: instr.mnemonic = Mnemonic::INC; break;
                case 1: instr.mnemonic = Mnemonic::DEC; break;
                case 2: instr.mnemonic = Mnemonic::CALL; instr.op_size = OperandSize::Qword; break;
                case 4: instr.mnemonic = Mnemonic::JMP; instr.op_size = OperandSize::Qword; break;
                case 6: instr.mnemonic = Mnemonic::PUSH; instr.op_size = OperandSize::Qword; break;
                default:
                    throw DecodeException(rip, "Unsupported 0xFF extension /" + std::to_string(subop));
            }
            break;
        }

        default:
            throw DecodeException(rip, "Unsupported opcode 0x" + std::to_string(instr.opcode));
    }

    instr.length = reader.bytes_read();
    if (instr.length > 15) {
        throw DecodeException(rip, "Instruction exceeds 15-byte architectural limit");
    }
    if (instr.length == 0) {
        throw DecodeException(rip, "Decoded zero-length instruction");
    }
    return instr;
}

} // namespace nexora
