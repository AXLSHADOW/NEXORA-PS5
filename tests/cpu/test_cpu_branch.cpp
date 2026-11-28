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

void run_cpu_branch_tests() {
    GuestMemory mem(4096);
    Cpu cpu(mem);

    // 1. Test unconditional JMP rel8 (EB cb)
    // 0: JMP +4 (to offset 6)
    // 2: MOV RAX, 99 (skipped)
    // 6: MOV RAX, 42
    // 16: HLT
    mem.load(0, {
        0xEB, 0x04,                                                 // jmp +4 -> to offset 6
        0x48, 0xC7, 0xC0, 0x63, 0x00, 0x00,                         // mov rax, 99 (skipped)
        0x48, 0xC7, 0xC0, 0x2A, 0x00, 0x00, 0x00,                   // mov rax, 42
        0xF4                                                        // hlt
    });
    cpu.state().reset();
    cpu.run(10);
    require(cpu.state().read_gpr64(0) == 42, "JMP rel8 should skip instructions");

    // 2. Test conditional jump JZ / JE taken and not taken
    // Program:
    // xor eax, eax (ZF=1)
    // jz target (+4)
    // mov rbx, 1 (skipped)
    // target:
    // mov rbx, 2
    // hlt
    mem.load(30, {
        0x31, 0xC0,                                                 // xor eax, eax (ZF=1)
        0x74, 0x07,                                                 // jz +7 (to 0x2A)
        0x48, 0xC7, 0xC3, 0x01, 0x00, 0x00, 0x00,                   // mov rbx, 1 (skipped)
        0x48, 0xC7, 0xC3, 0x02, 0x00, 0x00, 0x00,                   // mov rbx, 2 (target)
        0xF4
    });
    cpu.state().reset();
    cpu.state().rip = 30;
    cpu.run(10);
    require(cpu.state().read_gpr64(3) == 2, "JZ taken should jump to target");

    // Test JZ not taken:
    // mov eax, 1 (ZF=0)
    // jz target
    // mov rbx, 1
    // hlt
    mem.load(60, {
        0xB8, 0x01, 0x00, 0x00, 0x00,                               // mov eax, 1
        0x85, 0xC0,                                                 // test eax, eax (ZF=0)
        0x74, 0x07,                                                 // jz +7 (not taken)
        0x48, 0xC7, 0xC3, 0x01, 0x00, 0x00, 0x00,                   // mov rbx, 1
        0xF4
    });
    cpu.state().reset();
    cpu.state().rip = 60;
    cpu.run(10);
    require(cpu.state().read_gpr64(3) == 1, "JZ not taken should fall through");

    // 3. Test CALL and RET
    // 0x100 (10 bytes): mov rsp, 0x800
    // 0x10A (5 bytes):  call +5 -> next_rip is 0x10F + 5 = 0x114 (subroutine)
    // 0x10F (4 bytes):  add rax, 10
    // 0x113 (1 byte):   hlt
    // Subroutine (at 0x114):
    // 0x114 (7 bytes):  mov rax, 32
    // 0x11B (1 byte):   ret
    mem.load(0x100, {
        0x48, 0xBC, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // mov rsp, 0x800 (10 bytes)
        0xE8, 0x05, 0x00, 0x00, 0x00,                               // call +5 -> to 0x114
        0x48, 0x83, 0xC0, 0x0A,                                     // add rax, 10 (4 bytes)
        0xF4,                                                       // hlt
        // Subroutine (at 0x114):
        0x48, 0xC7, 0xC0, 0x20, 0x00, 0x00, 0x00,                   // mov rax, 32
        0xC3                                                        // ret
    });
    cpu.state().reset();
    cpu.state().rip = 0x100;
    cpu.run(20);
    require(cpu.state().read_gpr64(0) == 42, "CALL and RET must compute 32 + 10 = 42");
    require(cpu.state().read_gpr64(4) == 0x800, "RSP must be preserved across call/ret");
}

} // namespace nexora
