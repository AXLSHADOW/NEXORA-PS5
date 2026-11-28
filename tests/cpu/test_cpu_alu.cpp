#include "cpu/cpu.hpp"
#include "cpu/flags.hpp"
#include "memory/memory.hpp"
#include <stdexcept>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
} // namespace

namespace nexora {

void run_cpu_alu_tests() {
    GuestMemory mem(4096);
    Cpu cpu(mem);

    // 1. ADD 64-bit with carry and overflow
    // MOV RAX, 0xFFFFFFFFFFFFFFFF; ADD RAX, 1 -> RAX=0, CF=1, ZF=1, SF=0, OF=0
    mem.load(0, {
        0x48, 0xB8, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, // mov rax, -1
        0x48, 0x83, 0xC0, 0x01,                                     // add rax, 1
        0xF4                                                        // hlt
    });
    cpu.state().reset();
    cpu.run(10);
    require(cpu.state().read_gpr64(0) == 0, "ADD -1 + 1 should be 0");
    require((cpu.state().rflags & RFLAGS_CF) != 0, "Carry flag must be set on wrap");
    require((cpu.state().rflags & RFLAGS_ZF) != 0, "Zero flag must be set");

    // 2. SUB / CMP with borrow and sign flag
    // MOV RAX, 5; SUB RAX, 10 -> RAX = -5, CF=1 (borrow), SF=1, ZF=0
    mem.load(20, {
        0x48, 0xB8, 0x05, 0, 0, 0, 0, 0, 0, 0, // mov rax, 5
        0x48, 0x83, 0xE8, 0x0A,               // sub rax, 10
        0xF4
    });
    cpu.state().reset();
    cpu.state().rip = 20;
    cpu.run(10);
    require(static_cast<std::int64_t>(cpu.state().read_gpr64(0)) == -5, "SUB 5 - 10 should be -5");
    require((cpu.state().rflags & RFLAGS_CF) != 0, "Borrow must set CF");
    require((cpu.state().rflags & RFLAGS_SF) != 0, "Negative result must set SF");

    // 3. XOR zeroing idiom: XOR EAX, EAX (31 C0)
    // Should zero RAX and clear CF, OF; set ZF, PF; clear SF
    mem.load(40, {
        0x48, 0xB8, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, // mov rax, nonzero
        0x31, 0xC0,                                                 // xor eax, eax
        0xF4
    });
    cpu.state().reset();
    cpu.state().rip = 40;
    cpu.run(10);
    require(cpu.state().read_gpr64(0) == 0, "xor eax, eax must zero RAX completely");
    require((cpu.state().rflags & RFLAGS_ZF) != 0, "ZF must be set");
    require((cpu.state().rflags & RFLAGS_CF) == 0, "CF must be 0 after XOR");
    require((cpu.state().rflags & RFLAGS_OF) == 0, "OF must be 0 after XOR");

    // 4. TEST instruction: TEST EAX, EAX should set flags without modifying EAX
    mem.load(60, {
        0xB8, 0x80, 0x00, 0x00, 0x00, // mov eax, 0x80
        0x85, 0xC0,                   // test eax, eax
        0xF4
    });
    cpu.state().reset();
    cpu.state().rip = 60;
    cpu.run(10);
    require(cpu.state().read_gpr32(0) == 0x80, "TEST must not modify register");
    require((cpu.state().rflags & RFLAGS_ZF) == 0, "ZF should be 0");
    require((cpu.state().rflags & RFLAGS_CF) == 0, "CF should be 0");

    // 5. INC and DEC preserving CF
    // Set CF, INC RAX -> CF must remain 1!
    mem.load(80, {
        // Set CF by doing 0 - 1
        0x48, 0x31, 0xC0,       // xor rax, rax
        0x48, 0x83, 0xE8, 0x01, // sub rax, 1 -> CF=1
        0x48, 0xFF, 0xC0,       // inc rax -> RAX=0, CF should remain 1!
        0xF4
    });
    cpu.state().reset();
    cpu.state().rip = 80;
    cpu.run(10);
    require(cpu.state().read_gpr64(0) == 0, "INC -1 gives 0");
    require((cpu.state().rflags & RFLAGS_CF) != 0, "INC must preserve CF flag");
    require((cpu.state().rflags & RFLAGS_ZF) != 0, "INC 0 must set ZF");

    // 6. NEG instruction
    // NEG 5 -> -5, CF=1
    mem.load(100, {
        0x48, 0xC7, 0xC0, 0x05, 0x00, 0x00, 0x00, // mov rax, 5
        0x48, 0xF7, 0xD8,                         // neg rax
        0xF4
    });
    cpu.state().reset();
    cpu.state().rip = 100;
    cpu.run(10);
    require(static_cast<std::int64_t>(cpu.state().read_gpr64(0)) == -5, "NEG 5 should be -5");
    require((cpu.state().rflags & RFLAGS_CF) != 0, "NEG non-zero sets CF");

    // 7. LEA instruction: LEA RAX, [RBX + RCX * 4 + 0x10]
    // Should NOT touch memory or flags
    mem.load(120, {
        0x48, 0xBB, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // mov rbx, 0x1000
        0x48, 0xB9, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // mov rcx, 8
        0x48, 0x8D, 0x44, 0x8B, 0x10,                               // lea rax, [rbx + rcx*4 + 0x10]
        0xF4
    });
    cpu.state().reset();
    cpu.state().rip = 120;
    cpu.run(10);
    // 0x1000 + 8 * 4 + 0x10 = 0x1000 + 32 + 16 = 0x1030
    require(cpu.state().read_gpr64(0) == 0x1030, "LEA calculation 0x1000 + 8*4 + 16 == 0x1030");
}

} // namespace nexora
