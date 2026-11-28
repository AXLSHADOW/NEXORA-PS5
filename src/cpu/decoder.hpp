#pragma once

#include "cpu/instruction.hpp"
#include "memory/memory.hpp"
#include <cstdint>
#include <string>

namespace nexora {

class DecodeException : public std::runtime_error {
public:
    DecodeException(std::uint64_t rip, std::string_view message)
        : std::runtime_error("Decode error at RIP 0x" + to_hex(rip) + ": " + std::string(message)),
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

class InstructionDecoder {
public:
    explicit InstructionDecoder(const GuestMemory& memory);

    // Decodes the instruction at the specified guest RIP
    [[nodiscard]] DecodedInstruction decode(std::uint64_t rip) const;

private:
    struct Reader {
        const GuestMemory& memory;
        std::uint64_t current_rip;
        std::uint64_t start_rip;

        std::uint8_t read8() {
            auto val = memory.fetch8(current_rip);
            ++current_rip;
            return val;
        }

        std::uint16_t read16() {
            auto val = memory.fetch16(current_rip);
            current_rip += 2;
            return val;
        }

        std::uint32_t read32() {
            auto val = memory.fetch32(current_rip);
            current_rip += 4;
            return val;
        }

        std::uint64_t read64() {
            auto val = memory.fetch64(current_rip);
            current_rip += 8;
            return val;
        }

        [[nodiscard]] std::uint8_t bytes_read() const noexcept {
            return static_cast<std::uint8_t>(current_rip - start_rip);
        }
    };

    void parse_modrm_sib(Reader& reader, DecodedInstruction& instr) const;

    const GuestMemory& memory_;
};

} // namespace nexora
