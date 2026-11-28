#include "cpu/cpu.hpp"
#include "memory/memory.hpp"
#include <stdexcept>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
} // namespace

namespace nexora {

void run_cpu_stack_tests() {
    GuestMemory mem(4096);
    Cpu cpu(mem);

    // Test PUSH and POP with RSP manipulation
    // 1. mov rsp, 0x800
    // 2. mov rax, 0xCAFEBABE12345678
    // 3. push rax
    // 4. push 42 (imm8)
    // 5. pop rcx
    // 6. pop rdx
    // 7. hlt
    mem.load(0, {
        0x48, 0xBC, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // mov rsp, 0x800
        0x48, 0xB8, 0x78, 0x56, 0x34, 0x12, 0xBE, 0xBA, 0xFE, 0xCA, // mov rax, 0xCAFEBABE12345678
        0x50,                                                       // push rax
        0x6A, 0x2A,                                                 // push 42
        0x59,                                                       // pop rcx
        0x5A,                                                       // pop rdx
        0xF4
    });

    cpu.state().reset();
    cpu.run(10);

    require(cpu.state().read_gpr64(1) == 42, "POP RCX should yield 42");
    require(cpu.state().read_gpr64(2) == 0xCAFEBABE12345678ull, "POP RDX should yield RAX value");
    require(cpu.state().read_gpr64(4) == 0x800, "RSP should be restored to 0x800");

    // Verify stack memory contents directly
    require(mem.read64(0x800 - 8) == 0xCAFEBABE12345678ull, "Memory at [0x7F8] contains first push");
    require(mem.read64(0x800 - 16) == 42, "Memory at [0x7F0] contains second push");
}

} // namespace nexora
