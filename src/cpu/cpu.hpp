#pragma once

#include "cpu/decoder.hpp"
#include "cpu/instruction.hpp"
#include "cpu/registers.hpp"
#include "memory/memory.hpp"
#include <cstdint>
#include <stdexcept>
#include <string>

namespace nexora {

class CpuExecutionException : public std::runtime_error {
public:
    CpuExecutionException(std::uint64_t rip, std::string_view message)
        : std::runtime_error("CPU execution fault at RIP 0x" + to_hex(rip) + ": " + std::string(message)),
          rip_(rip) {}

    [[nodiscard]] std::uint64_t rip() const noexcept { return rip_; }

private:
    static std::string to_hex(std::uint64_t val) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%llX", static_cast<unsigned long long>(val));
        return buf;
    }
    std::uint64_t rip_{0};
};

class Cpu {
public:
    explicit Cpu(GuestMemory& memory);

    [[nodiscard]] CpuState& state() noexcept;
    [[nodiscard]] const CpuState& state() const noexcept;

    // Executes one instruction. Returns false if CPU is halted.
    bool step();

    // Executes up to max_instructions, stopping when halted or on error.
    void run(std::uint64_t max_instructions);

    // Stack helpers
    void push64(std::uint64_t value);
    [[nodiscard]] std::uint64_t pop64();

private:
    [[nodiscard]] std::uint64_t compute_effective_address(const DecodedInstruction& instr, std::uint64_t next_rip) const;
    [[nodiscard]] std::uint64_t read_rm(const DecodedInstruction& instr, std::uint64_t next_rip) const;
    void write_rm(const DecodedInstruction& instr, std::uint64_t value, std::uint64_t next_rip);

    [[nodiscard]] std::uint64_t read_reg(const DecodedInstruction& instr) const;
    void write_reg(const DecodedInstruction& instr, std::uint64_t value);

    [[nodiscard]] bool evaluate_condition(Mnemonic m) const noexcept;

    void execute_alu(Mnemonic m, OperandSize size, std::uint64_t lhs, std::uint64_t rhs, bool write_result, auto write_fn);

    GuestMemory& memory_;
    CpuState state_{};
    InstructionDecoder decoder_;
};

} // namespace nexora
