#include "cpu/registers.hpp"
#include <stdexcept>
#include <string>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
} // namespace

namespace nexora {

void run_cpu_registers_tests() {
    CpuState state{};
    state.reset();

    // 1. Verify 16 GPR zero initialization
    for (std::size_t i = 0; i < 16; ++i) {
        require(state.read_gpr64(i) == 0, "GPR should be initialized to 0");
    }

    // 2. Test 64-bit write and read on all 16 registers
    for (std::size_t i = 0; i < 16; ++i) {
        const std::uint64_t val = 0x0123456789ABCDEFull ^ (static_cast<std::uint64_t>(i) << 48);
        state.write_gpr64(i, val);
        require(state.read_gpr64(i) == val, "64-bit register write/read mismatch");
    }

    // 3. Test 32-bit write ZERO EXTENSION to 64-bit register (x86-64 fundamental rule)
    state.write_gpr64(0, 0xFFFFFFFFFFFFFFFFull); // RAX = all 1s
    state.write_gpr32(0, 0x12345678u);          // EAX write
    require(state.read_gpr64(0) == 0x0000000012345678ull, 
            "32-bit register write must zero-extend to 64 bits in RAX");

    state.write_gpr64(8, 0xAAAAAAAAAAAAAAAAull); // R8
    state.write_gpr32(8, 0x55555555u);          // R8D
    require(state.read_gpr64(8) == 0x0000000055555555ull, 
            "32-bit register write must zero-extend in extended register R8");

    // 4. Test 16-bit write preserves upper 48 bits
    state.write_gpr64(1, 0x1122334455667788ull); // RCX
    state.write_gpr16(1, 0x99AAu);               // CX
    require(state.read_gpr64(1) == 0x11223344556699AAull, 
            "16-bit register write must preserve upper 48 bits");

    // 5. Test 8-bit low writes preserve upper 56 bits
    state.write_gpr64(2, 0x1122334455667788ull); // RDX
    state.write_gpr8(2, 0xEE, true);             // DL with REX
    require(state.read_gpr64(2) == 0x11223344556677EEull, 
            "8-bit write must preserve upper 56 bits");

    // 6. Test 8-bit high registers (AH, CH, DH, BH) when has_rex == false
    // AH is index 4 when has_rex is false -> maps to bits [15:8] of RAX (index 0)
    state.write_gpr64(0, 0x0123456789ABCDEFull);
    require(state.read_gpr8(4, false) == 0xCD, "AH should read bits [15:8] of RAX without REX");
    state.write_gpr8(4, 0x42, false); // Write to AH
    require(state.read_gpr64(0) == 0x0123456789AB42EFull, "Write to AH must update bits [15:8] of RAX");

    // When has_rex is true, index 4 is SPL
    state.write_gpr64(4, 0xFEDCBA9876543210ull); // RSP
    require(state.read_gpr8(4, true) == 0x10, "SPL should read bits [7:0] of RSP with REX");

    // 7. Verify register naming
    require(get_reg64_name(0) == "rax", "RAX name mismatch");
    require(get_reg64_name(15) == "r15", "R15 name mismatch");
    require(get_reg32_name(0) == "eax", "EAX name mismatch");
    require(get_reg16_name(0) == "ax", "AX name mismatch");
    require(get_reg8_name(0, false) == "al", "AL name mismatch");
    require(get_reg8_name(4, false) == "ah", "AH name mismatch");
    require(get_reg8_name(4, true) == "spl", "SPL name mismatch");
}

} // namespace nexora
