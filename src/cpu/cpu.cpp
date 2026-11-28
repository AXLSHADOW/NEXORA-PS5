#include "cpu/cpu.hpp"
#include "cpu/flags.hpp"
#include <iostream>

namespace nexora {

Cpu::Cpu(GuestMemory& memory)
    : memory_(&memory), decoder_(memory) {}

CpuState& Cpu::state() noexcept { return state_; }
const CpuState& Cpu::state() const noexcept { return state_; }

void Cpu::bind_memory(GuestMemory& memory) noexcept {
    memory_ = &memory;
    decoder_.bind_memory(memory);
}

void Cpu::unbind_memory() noexcept {
    memory_ = nullptr;
    decoder_.unbind_memory();
}

void Cpu::load_context(const CpuState& state) noexcept {
    state_ = state;
}

void Cpu::save_context(CpuState& state) const noexcept {
    state = state_;
}

CpuExecutionResult Cpu::execute(std::uint64_t instruction_budget) {
    CpuExecutionResult result;
    std::uint64_t executed = 0;
    try {
        while (executed < instruction_budget) {
            if (state_.halted) {
                result.status = CpuStatus::Halted;
                result.instructions_executed = executed;
                return result;
            }
            if (!step()) {
                result.status = CpuStatus::Halted;
                result.instructions_executed = executed;
                return result;
            }
            ++executed;
        }
        result.status = state_.halted ? CpuStatus::Halted : CpuStatus::BudgetExhausted;
        result.instructions_executed = executed;
    } catch (const std::exception& e) {
        result.status = CpuStatus::Faulted;
        result.instructions_executed = executed;
        result.fault_message = e.what();
    }
    return result;
}

void Cpu::push64(std::uint64_t value) {
    if (!memory_) {
        throw CpuExecutionException(state_.rip, "CPU execution fault: No guest memory bound");
    }
    auto& rsp = state_.gpr[static_cast<std::size_t>(Reg64::RSP)];
    rsp -= 8;
    memory_->write64(rsp, value);
}

std::uint64_t Cpu::pop64() {
    if (!memory_) {
        throw CpuExecutionException(state_.rip, "CPU execution fault: No guest memory bound");
    }
    auto& rsp = state_.gpr[static_cast<std::size_t>(Reg64::RSP)];
    const auto val = memory_->read64(rsp);
    rsp += 8;
    return val;
}

std::uint64_t Cpu::compute_effective_address(const DecodedInstruction& instr, std::uint64_t next_rip) const {
    switch (instr.ea.mode) {
        case AddressingMode::DirectRegister:
            throw CpuExecutionException(instr.instruction_rip, "Operand is register, not memory");

        case AddressingMode::MemoryRipRelative:
            return static_cast<std::uint64_t>(static_cast<std::int64_t>(next_rip) + instr.ea.displacement);

        case AddressingMode::MemoryBaseOnly:
            return state_.read_gpr64(instr.ea.base_reg);

        case AddressingMode::MemoryBaseDisp:
            return static_cast<std::uint64_t>(
                static_cast<std::int64_t>(state_.read_gpr64(instr.ea.base_reg)) + instr.ea.displacement);

        case AddressingMode::MemorySib: {
            std::uint64_t addr = 0;
            if (instr.ea.has_base) {
                addr += state_.read_gpr64(instr.ea.base_reg);
            }
            if (instr.ea.has_index) {
                addr += state_.read_gpr64(instr.ea.index_reg) * instr.ea.scale;
            }
            return static_cast<std::uint64_t>(static_cast<std::int64_t>(addr) + instr.ea.displacement);
        }
    }
    return 0;
}

std::uint64_t Cpu::resolve_memory_address(const DecodedInstruction& instr, std::uint64_t next_rip) const {
    const auto offset = compute_effective_address(instr, next_rip);
    std::uint64_t seg_base = 0;
    if (instr.ea.segment == SegmentOverride::FS) {
        seg_base = state_.fs_base;
    } else if (instr.ea.segment == SegmentOverride::GS) {
        seg_base = state_.gs_base;
    }
    return seg_base + offset;
}

std::uint64_t Cpu::read_rm(const DecodedInstruction& instr, std::uint64_t next_rip) const {
    if (instr.ea.mode == AddressingMode::DirectRegister) {
        switch (instr.op_size) {
            case OperandSize::Byte:
                return state_.read_gpr8(instr.ea.base_reg, instr.rex.present);
            case OperandSize::Word:
                return state_.read_gpr16(instr.ea.base_reg);
            case OperandSize::Dword:
                return state_.read_gpr32(instr.ea.base_reg);
            case OperandSize::Qword:
                return state_.read_gpr64(instr.ea.base_reg);
        }
    }

    if (!memory_) {
        throw CpuExecutionException(instr.instruction_rip, "CPU execution fault: No guest memory bound");
    }

    const auto addr = resolve_memory_address(instr, next_rip);
    switch (instr.op_size) {
        case OperandSize::Byte:  return memory_->read8(addr);
        case OperandSize::Word:  return memory_->read16(addr);
        case OperandSize::Dword: return memory_->read32(addr);
        case OperandSize::Qword: return memory_->read64(addr);
    }
    return 0;
}

void Cpu::write_rm(const DecodedInstruction& instr, std::uint64_t value, std::uint64_t next_rip) {
    if (instr.ea.mode == AddressingMode::DirectRegister) {
        switch (instr.op_size) {
            case OperandSize::Byte:
                state_.write_gpr8(instr.ea.base_reg, static_cast<std::uint8_t>(value), instr.rex.present);
                return;
            case OperandSize::Word:
                state_.write_gpr16(instr.ea.base_reg, static_cast<std::uint16_t>(value));
                return;
            case OperandSize::Dword:
                // Zero-extends to full 64 bits per x86-64 specification
                state_.write_gpr32(instr.ea.base_reg, static_cast<std::uint32_t>(value));
                return;
            case OperandSize::Qword:
                state_.write_gpr64(instr.ea.base_reg, value);
                return;
        }
    }

    if (!memory_) {
        throw CpuExecutionException(instr.instruction_rip, "CPU execution fault: No guest memory bound");
    }

    const auto addr = resolve_memory_address(instr, next_rip);
    switch (instr.op_size) {
        case OperandSize::Byte:
            memory_->write8(addr, static_cast<std::uint8_t>(value));
            break;
        case OperandSize::Word:
            memory_->write16(addr, static_cast<std::uint16_t>(value));
            break;
        case OperandSize::Dword:
            memory_->write32(addr, static_cast<std::uint32_t>(value));
            break;
        case OperandSize::Qword:
            memory_->write64(addr, value);
            break;
    }
}

std::uint64_t Cpu::read_reg(const DecodedInstruction& instr) const {
    switch (instr.op_size) {
        case OperandSize::Byte:
            return state_.read_gpr8(instr.modrm.reg, instr.rex.present);
        case OperandSize::Word:
            return state_.read_gpr16(instr.modrm.reg);
        case OperandSize::Dword:
            return state_.read_gpr32(instr.modrm.reg);
        case OperandSize::Qword:
            return state_.read_gpr64(instr.modrm.reg);
    }
    return 0;
}

void Cpu::write_reg(const DecodedInstruction& instr, std::uint64_t value) {
    switch (instr.op_size) {
        case OperandSize::Byte:
            state_.write_gpr8(instr.modrm.reg, static_cast<std::uint8_t>(value), instr.rex.present);
            break;
        case OperandSize::Word:
            state_.write_gpr16(instr.modrm.reg, static_cast<std::uint16_t>(value));
            break;
        case OperandSize::Dword:
            state_.write_gpr32(instr.modrm.reg, static_cast<std::uint32_t>(value));
            break;
        case OperandSize::Qword:
            state_.write_gpr64(instr.modrm.reg, value);
            break;
    }
}

bool Cpu::evaluate_condition(Mnemonic m) const noexcept {
    const auto rf = state_.rflags;
    const bool cf = (rf & RFLAGS_CF) != 0;
    const bool pf = (rf & RFLAGS_PF) != 0;
    const bool zf = (rf & RFLAGS_ZF) != 0;
    const bool sf = (rf & RFLAGS_SF) != 0;
    const bool of = (rf & RFLAGS_OF) != 0;

    switch (m) {
        case Mnemonic::JO:  return of;
        case Mnemonic::JNO: return !of;
        case Mnemonic::JB:  return cf;
        case Mnemonic::JAE: return !cf;
        case Mnemonic::JE:  return zf;
        case Mnemonic::JNE: return !zf;
        case Mnemonic::JBE: return cf || zf;
        case Mnemonic::JA:  return !cf && !zf;
        case Mnemonic::JS:  return sf;
        case Mnemonic::JNS: return !sf;
        case Mnemonic::JP:  return pf;
        case Mnemonic::JNP: return !pf;
        case Mnemonic::JL:  return sf != of;
        case Mnemonic::JGE: return sf == of;
        case Mnemonic::JLE: return zf || (sf != of);
        case Mnemonic::JG:  return !zf && (sf == of);
        default: return false;
    }
}

void Cpu::execute_alu(Mnemonic m, OperandSize size, std::uint64_t lhs, std::uint64_t rhs, bool write_result, auto write_fn) {
    std::uint64_t result = 0;
    std::uint64_t new_flags = 0;
    const auto old_flags = state_.rflags;
    const auto cf_in = (old_flags & RFLAGS_CF) ? 1ull : 0ull;

    switch (m) {
        case Mnemonic::ADD: {
            if (size == OperandSize::Qword) {
                result = lhs + rhs;
                new_flags = compute_flags_add64(lhs, rhs, result);
            } else if (size == OperandSize::Dword) {
                auto r32 = static_cast<std::uint32_t>(lhs) + static_cast<std::uint32_t>(rhs);
                result = r32;
                new_flags = compute_flags_add32(static_cast<std::uint32_t>(lhs), static_cast<std::uint32_t>(rhs), r32);
            } else if (size == OperandSize::Word) {
                auto r16 = static_cast<std::uint16_t>(static_cast<std::uint16_t>(lhs) + static_cast<std::uint16_t>(rhs));
                result = r16;
                new_flags = compute_flags_add16(static_cast<std::uint16_t>(lhs), static_cast<std::uint16_t>(rhs), r16);
            } else {
                auto r8 = static_cast<std::uint8_t>(static_cast<std::uint8_t>(lhs) + static_cast<std::uint8_t>(rhs));
                result = r8;
                new_flags = compute_flags_add8(static_cast<std::uint8_t>(lhs), static_cast<std::uint8_t>(rhs), r8);
            }
            break;
        }

        case Mnemonic::ADC: {
            if (size == OperandSize::Qword) {
                result = lhs + rhs + cf_in;
                new_flags = compute_flags_adc64(lhs, rhs, cf_in, result);
            } else {
                auto r32 = static_cast<std::uint32_t>(lhs) + static_cast<std::uint32_t>(rhs) + static_cast<std::uint32_t>(cf_in);
                result = r32;
                new_flags = compute_flags_adc32(static_cast<std::uint32_t>(lhs), static_cast<std::uint32_t>(rhs), static_cast<std::uint32_t>(cf_in), r32);
            }
            break;
        }

        case Mnemonic::SUB:
        case Mnemonic::CMP: {
            if (size == OperandSize::Qword) {
                result = lhs - rhs;
                new_flags = compute_flags_sub64(lhs, rhs, result);
            } else if (size == OperandSize::Dword) {
                auto r32 = static_cast<std::uint32_t>(lhs) - static_cast<std::uint32_t>(rhs);
                result = r32;
                new_flags = compute_flags_sub32(static_cast<std::uint32_t>(lhs), static_cast<std::uint32_t>(rhs), r32);
            } else if (size == OperandSize::Word) {
                auto r16 = static_cast<std::uint16_t>(static_cast<std::uint16_t>(lhs) - static_cast<std::uint16_t>(rhs));
                result = r16;
                new_flags = compute_flags_sub16(static_cast<std::uint16_t>(lhs), static_cast<std::uint16_t>(rhs), r16);
            } else {
                auto r8 = static_cast<std::uint8_t>(static_cast<std::uint8_t>(lhs) - static_cast<std::uint8_t>(rhs));
                result = r8;
                new_flags = compute_flags_sub8(static_cast<std::uint8_t>(lhs), static_cast<std::uint8_t>(rhs), r8);
            }
            break;
        }

        case Mnemonic::SBB: {
            if (size == OperandSize::Qword) {
                result = lhs - rhs - cf_in;
                new_flags = compute_flags_sbb64(lhs, rhs, cf_in, result);
            } else {
                auto r32 = static_cast<std::uint32_t>(lhs) - static_cast<std::uint32_t>(rhs) - static_cast<std::uint32_t>(cf_in);
                result = r32;
                new_flags = compute_flags_sbb32(static_cast<std::uint32_t>(lhs), static_cast<std::uint32_t>(rhs), static_cast<std::uint32_t>(cf_in), r32);
            }
            break;
        }

        case Mnemonic::AND:
        case Mnemonic::TEST: {
            result = lhs & rhs;
            if (size == OperandSize::Qword) new_flags = compute_flags_logic64(result);
            else if (size == OperandSize::Dword) new_flags = compute_flags_logic32(static_cast<std::uint32_t>(result));
            else if (size == OperandSize::Word) new_flags = compute_flags_logic16(static_cast<std::uint16_t>(result));
            else new_flags = compute_flags_logic8(static_cast<std::uint8_t>(result));
            break;
        }

        case Mnemonic::OR: {
            result = lhs | rhs;
            if (size == OperandSize::Qword) new_flags = compute_flags_logic64(result);
            else if (size == OperandSize::Dword) new_flags = compute_flags_logic32(static_cast<std::uint32_t>(result));
            else if (size == OperandSize::Word) new_flags = compute_flags_logic16(static_cast<std::uint16_t>(result));
            else new_flags = compute_flags_logic8(static_cast<std::uint8_t>(result));
            break;
        }

        case Mnemonic::XOR: {
            result = lhs ^ rhs;
            if (size == OperandSize::Qword) new_flags = compute_flags_logic64(result);
            else if (size == OperandSize::Dword) new_flags = compute_flags_logic32(static_cast<std::uint32_t>(result));
            else if (size == OperandSize::Word) new_flags = compute_flags_logic16(static_cast<std::uint16_t>(result));
            else new_flags = compute_flags_logic8(static_cast<std::uint8_t>(result));
            break;
        }

        default:
            return;
    }

    // Update status flags
    state_.rflags = (state_.rflags & ~RFLAGS_STATUS_MASK) | (new_flags & RFLAGS_STATUS_MASK);

    if (write_result) {
        write_fn(result);
    }
}

bool Cpu::step() {
    if (!memory_) {
        throw CpuExecutionException(state_.rip, "CPU execution fault: No guest memory bound");
    }
    if (state_.halted) return false;

    const auto rip = state_.rip;
    const auto instr = decoder_.decode(rip);
    const auto next_rip = rip + instr.length;
    state_.rip = next_rip; // Advance RIP by default

    switch (instr.mnemonic) {
        case Mnemonic::NOP:
            break;

        case Mnemonic::HLT:
            state_.halted = true;
            break;

        case Mnemonic::MOV: {
            if (instr.opcode >= 0xB8 && instr.opcode <= 0xBF) {
                // MOV reg, imm
                if (instr.op_size == OperandSize::Qword) {
                    state_.write_gpr64(instr.ea.base_reg, instr.immediate);
                } else {
                    state_.write_gpr32(instr.ea.base_reg, static_cast<std::uint32_t>(instr.immediate));
                }
            } else if (instr.opcode == 0xC6 || instr.opcode == 0xC7) {
                // MOV r/m, imm
                write_rm(instr, instr.immediate, next_rip);
            } else if (instr.opcode == 0x88 || instr.opcode == 0x89) {
                // MOV r/m, reg
                const auto val = read_reg(instr);
                write_rm(instr, val, next_rip);
            } else if (instr.opcode == 0x8A || instr.opcode == 0x8B) {
                // MOV reg, r/m
                const auto val = read_rm(instr, next_rip);
                write_reg(instr, val);
            }
            break;
        }

        case Mnemonic::LEA: {
            const auto effective_address = compute_effective_address(instr, next_rip);
            if (instr.op_size == OperandSize::Qword) {
                state_.write_gpr64(instr.modrm.reg, effective_address);
            } else {
                state_.write_gpr32(instr.modrm.reg, static_cast<std::uint32_t>(effective_address));
            }
            break;
        }

        case Mnemonic::PUSH: {
            if (instr.opcode >= 0x50 && instr.opcode <= 0x57) {
                push64(state_.read_gpr64(instr.ea.base_reg));
            } else if (instr.opcode == 0x6A || instr.opcode == 0x68) {
                push64(instr.immediate);
            } else if (instr.opcode == 0xFF) {
                push64(read_rm(instr, next_rip));
            }
            break;
        }

        case Mnemonic::POP: {
            const auto val = pop64();
            state_.write_gpr64(instr.ea.base_reg, val);
            break;
        }

        case Mnemonic::CALL: {
            push64(next_rip);
            if (instr.opcode == 0xE8) {
                state_.rip = static_cast<std::uint64_t>(static_cast<std::int64_t>(next_rip) + instr.displacement);
            } else if (instr.opcode == 0xFF) {
                state_.rip = read_rm(instr, next_rip);
            }
            break;
        }

        case Mnemonic::RET: {
            state_.rip = pop64();
            if (instr.immediate > 0) {
                state_.gpr[static_cast<std::size_t>(Reg64::RSP)] += instr.immediate;
            }
            break;
        }

        case Mnemonic::JMP: {
            if (instr.opcode == 0xEB || instr.opcode == 0xE9) {
                state_.rip = static_cast<std::uint64_t>(static_cast<std::int64_t>(next_rip) + instr.displacement);
            } else if (instr.opcode == 0xFF) {
                state_.rip = read_rm(instr, next_rip);
            }
            break;
        }

        // Conditional branches
        case Mnemonic::JO:  case Mnemonic::JNO:
        case Mnemonic::JB:  case Mnemonic::JAE:
        case Mnemonic::JE:  case Mnemonic::JNE:
        case Mnemonic::JBE: case Mnemonic::JA:
        case Mnemonic::JS:  case Mnemonic::JNS:
        case Mnemonic::JP:  case Mnemonic::JNP:
        case Mnemonic::JL:  case Mnemonic::JGE:
        case Mnemonic::JLE: case Mnemonic::JG: {
            if (evaluate_condition(instr.mnemonic)) {
                state_.rip = static_cast<std::uint64_t>(static_cast<std::int64_t>(next_rip) + instr.displacement);
            }
            break;
        }

        // ALU Operations
        case Mnemonic::ADD:
        case Mnemonic::ADC:
        case Mnemonic::SUB:
        case Mnemonic::SBB:
        case Mnemonic::AND:
        case Mnemonic::OR:
        case Mnemonic::XOR:
        case Mnemonic::CMP: {
            const auto form = instr.opcode & 7;
            if (instr.opcode == 0x80 || instr.opcode == 0x81 || instr.opcode == 0x83) {
                // r/m, imm
                const auto lhs = read_rm(instr, next_rip);
                const auto rhs = instr.immediate;
                const bool write_res = (instr.mnemonic != Mnemonic::CMP);
                execute_alu(instr.mnemonic, instr.op_size, lhs, rhs, write_res, [&](std::uint64_t res) {
                    write_rm(instr, res, next_rip);
                });
            } else if (form == 0 || form == 1) {
                // r/m, r
                const auto lhs = read_rm(instr, next_rip);
                const auto rhs = read_reg(instr);
                const bool write_res = (instr.mnemonic != Mnemonic::CMP);
                execute_alu(instr.mnemonic, instr.op_size, lhs, rhs, write_res, [&](std::uint64_t res) {
                    write_rm(instr, res, next_rip);
                });
            } else if (form == 2 || form == 3) {
                // r, r/m
                const auto lhs = read_reg(instr);
                const auto rhs = read_rm(instr, next_rip);
                const bool write_res = (instr.mnemonic != Mnemonic::CMP);
                execute_alu(instr.mnemonic, instr.op_size, lhs, rhs, write_res, [&](std::uint64_t res) {
                    write_reg(instr, res);
                });
            } else if (form == 4 || form == 5) {
                // rAX, imm
                const auto lhs = (instr.op_size == OperandSize::Byte) 
                    ? state_.read_gpr8(0, false)
                    : (instr.op_size == OperandSize::Qword ? state_.read_gpr64(0) : state_.read_gpr32(0));
                const auto rhs = instr.immediate;
                const bool write_res = (instr.mnemonic != Mnemonic::CMP);
                execute_alu(instr.mnemonic, instr.op_size, lhs, rhs, write_res, [&](std::uint64_t res) {
                    if (instr.op_size == OperandSize::Byte) state_.write_gpr8(0, static_cast<std::uint8_t>(res), false);
                    else if (instr.op_size == OperandSize::Qword) state_.write_gpr64(0, res);
                    else state_.write_gpr32(0, static_cast<std::uint32_t>(res));
                });
            }
            break;
        }

        case Mnemonic::TEST: {
            if (instr.opcode == 0x84 || instr.opcode == 0x85) {
                const auto lhs = read_rm(instr, next_rip);
                const auto rhs = read_reg(instr);
                execute_alu(Mnemonic::TEST, instr.op_size, lhs, rhs, false, [](std::uint64_t) {});
            } else if (instr.opcode == 0xF6 || instr.opcode == 0xF7) {
                const auto lhs = read_rm(instr, next_rip);
                const auto rhs = instr.immediate;
                execute_alu(Mnemonic::TEST, instr.op_size, lhs, rhs, false, [](std::uint64_t) {});
            }
            break;
        }

        case Mnemonic::NOT: {
            const auto val = read_rm(instr, next_rip);
            const auto res = ~val;
            write_rm(instr, res, next_rip);
            // Flags are not affected by NOT
            break;
        }

        case Mnemonic::NEG: {
            const auto val = read_rm(instr, next_rip);
            std::uint64_t res = 0;
            std::uint64_t new_flags = 0;
            if (instr.op_size == OperandSize::Qword) {
                res = ~val + 1;
                new_flags = compute_flags_neg64(val, res);
            } else {
                auto v32 = static_cast<std::uint32_t>(val);
                auto r32 = ~v32 + 1;
                res = r32;
                new_flags = compute_flags_neg32(v32, r32);
            }
            state_.rflags = (state_.rflags & ~RFLAGS_STATUS_MASK) | (new_flags & RFLAGS_STATUS_MASK);
            write_rm(instr, res, next_rip);
            break;
        }

        case Mnemonic::INC: {
            const auto val = read_rm(instr, next_rip);
            std::uint64_t res = 0;
            std::uint64_t new_flags = 0;
            if (instr.op_size == OperandSize::Qword) {
                res = val + 1;
                new_flags = compute_flags_inc64(val, res, state_.rflags);
            } else {
                auto v32 = static_cast<std::uint32_t>(val);
                auto r32 = v32 + 1;
                res = r32;
                new_flags = compute_flags_inc32(v32, r32, state_.rflags);
            }
            state_.rflags = (state_.rflags & ~RFLAGS_STATUS_MASK) | (new_flags & RFLAGS_STATUS_MASK);
            write_rm(instr, res, next_rip);
            break;
        }

        case Mnemonic::DEC: {
            const auto val = read_rm(instr, next_rip);
            std::uint64_t res = 0;
            std::uint64_t new_flags = 0;
            if (instr.op_size == OperandSize::Qword) {
                res = val - 1;
                new_flags = compute_flags_dec64(val, res, state_.rflags);
            } else {
                auto v32 = static_cast<std::uint32_t>(val);
                auto r32 = v32 - 1;
                res = r32;
                new_flags = compute_flags_dec32(v32, r32, state_.rflags);
            }
            state_.rflags = (state_.rflags & ~RFLAGS_STATUS_MASK) | (new_flags & RFLAGS_STATUS_MASK);
            write_rm(instr, res, next_rip);
            break;
        }

        default:
            throw CpuExecutionException(rip, "Unhandled mnemonic execution");
    }

    ++state_.instructions_executed;
    return !state_.halted;
}

void Cpu::run(std::uint64_t max_instructions) {
    for (std::uint64_t i = 0; i < max_instructions && !state_.halted; ++i) {
        step();
    }
}

} // namespace nexora
