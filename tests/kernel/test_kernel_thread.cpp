#include "kernel/kernel.hpp"
#include "kernel/process.hpp"
#include "kernel/thread.hpp"
#include "../test_framework.hpp"
#include <iostream>
#include <vector>

namespace nexora {

namespace {

void test_thread_independent_cpu_contexts() {
    kernel::Thread t1(1, 100, "t1");
    kernel::Thread t2(2, 100, "t2");

    t1.context().write_gpr64(0, 0x1111111122222222ull);
    t2.context().write_gpr64(0, 0x3333333344444444ull);

    TEST_ASSERT(t1.context().read_gpr64(0) == 0x1111111122222222ull);
    TEST_ASSERT(t2.context().read_gpr64(0) == 0x3333333344444444ull);
}

void test_thread_register_preservation() {
    kernel::Thread thread(1, 100, "test_thread");
    for (std::size_t i = 0; i < 16; ++i) {
        thread.context().write_gpr64(i, 0x1000ull + i * 0x100ull);
    }

    // Save and load through Cpu
    GuestMemory mem(1024 * 1024);
    Cpu cpu(mem);
    cpu.load_context(thread.context());

    for (std::size_t i = 0; i < 16; ++i) {
        TEST_ASSERT(cpu.state().read_gpr64(i) == (0x1000ull + i * 0x100ull));
    }

    cpu.state().write_gpr64(3, 0xDEADBEEFull);
    cpu.save_context(thread.context());

    TEST_ASSERT(thread.context().read_gpr64(3) == 0xDEADBEEFull);
}

void test_thread_rip_rflags_preservation() {
    kernel::Thread thread(1, 100, "test_thread");
    thread.context().rip = 0x401234ull;
    thread.context().rflags = 0x246ull;

    GuestMemory mem(1024 * 1024);
    Cpu cpu(mem);
    cpu.load_context(thread.context());

    TEST_ASSERT(cpu.state().rip == 0x401234ull);
    TEST_ASSERT(cpu.state().rflags == 0x246ull);

    cpu.state().rip = 0x405678ull;
    cpu.state().rflags = 0x202ull;
    cpu.save_context(thread.context());

    TEST_ASSERT(thread.context().rip == 0x405678ull);
    TEST_ASSERT(thread.context().rflags == 0x202ull);
}

void test_thread_fs_gs_base_isolation() {
    kernel::Thread t1(1, 100, "t1");
    kernel::Thread t2(2, 100, "t2");

    t1.set_fs_base(0x0000700010000000ull);
    t1.set_gs_base(0x0000700020000000ull);

    t2.set_fs_base(0x0000700030000000ull);
    t2.set_gs_base(0x0000700040000000ull);

    TEST_ASSERT(t1.fs_base() == 0x0000700010000000ull);
    TEST_ASSERT(t1.gs_base() == 0x0000700020000000ull);
    TEST_ASSERT(t2.fs_base() == 0x0000700030000000ull);
    TEST_ASSERT(t2.gs_base() == 0x0000700040000000ull);

    // Verify CPU context save/restore preserves FS/GS
    GuestMemory mem(1024 * 1024);
    Cpu cpu(mem);
    cpu.load_context(t1.context());
    TEST_ASSERT(cpu.state().fs_base == 0x0000700010000000ull);
    TEST_ASSERT(cpu.state().gs_base == 0x0000700020000000ull);

    cpu.state().fs_base = 0x0000700099990000ull;
    cpu.save_context(t1.context());
    TEST_ASSERT(t1.fs_base() == 0x0000700099990000ull);
}

void test_thread_state_transitions() {
    kernel::Thread thread(1, 100, "worker");
    TEST_ASSERT(thread.state() == kernel::ThreadState::Created);

    thread.transition_to(kernel::ThreadState::Ready);
    TEST_ASSERT(thread.state() == kernel::ThreadState::Ready);

    thread.transition_to(kernel::ThreadState::Running);
    TEST_ASSERT(thread.state() == kernel::ThreadState::Running);

    thread.transition_to(kernel::ThreadState::Blocked);
    TEST_ASSERT(thread.state() == kernel::ThreadState::Blocked);

    thread.transition_to(kernel::ThreadState::Ready);
    TEST_ASSERT(thread.state() == kernel::ThreadState::Ready);

    thread.transition_to(kernel::ThreadState::Running);
    thread.transition_to(kernel::ThreadState::Terminated);
    TEST_ASSERT(thread.state() == kernel::ThreadState::Terminated);

    // Invalid transition: Terminated -> Ready must throw
    bool threw = false;
    try {
        thread.transition_to(kernel::ThreadState::Ready);
    } catch (const kernel::KernelException& e) {
        threw = (e.category() == kernel::KernelErrorCategory::InvalidStateTransition);
    }
    TEST_ASSERT(threw);
}

void test_thread_stack_alignment() {
    kernel::Process proc(1, "test_proc");
    const auto th = proc.create_thread(1, 0x400000, 64 * 1024, "aligned_th");

    TEST_ASSERT(th->initial_rsp() != 0);
    TEST_ASSERT((th->initial_rsp() % 16) == 0);
    TEST_ASSERT(th->context().read_gpr64(4 /* RSP */) == th->initial_rsp());
}

void test_thread_stack_guard_violations() {
    kernel::Process proc(1, "test_proc");
    const auto th = proc.create_thread(1, 0x400000, 64 * 1024, "guarded_th");

    const auto guard = th->guard_address();
    TEST_ASSERT(guard != 0);

    // Guard page read violation
    bool read_viol = false;
    try {
        static_cast<void>(proc.memory().read8(guard));
    } catch (const MemoryFaultException& e) {
        read_viol = (e.category() == FaultCategory::GuardPageViolation);
    }
    TEST_ASSERT(read_viol);

    // Guard page write violation
    bool write_viol = false;
    try {
        proc.memory().write8(guard, 0xFF);
    } catch (const MemoryFaultException& e) {
        write_viol = (e.category() == FaultCategory::GuardPageViolation);
    }
    TEST_ASSERT(write_viol);
}

void test_thread_failed_creation_cleanup() {
    kernel::Process proc(1, "small_proc", 1024 * 1024); // 1 MB memory
    bool threw = false;
    try {
        static_cast<void>(proc.create_thread(1, 0x400000, 1234 /* unaligned */));
    } catch (const kernel::KernelException& e) {
        threw = (e.category() == kernel::KernelErrorCategory::InvalidArgument);
    }
    TEST_ASSERT(threw);
    TEST_ASSERT(proc.threads().empty());
}

// Execution-level tests for FS/GS and LEA behavior
void test_thread_fs_memory_read_execution() {
    GuestMemory mem(1024 * 1024);
    Cpu cpu(mem);

    // Code at 0x1000: mov rax, fs:[rcx + 0x20]; hlt
    // 0x64 0x48 0x8B 0x41 0x20, 0xF4
    mem.load(0x1000, {0x64, 0x48, 0x8B, 0x41, 0x20, 0xF4});
    // Target address: fs_base(0x20000) + rcx(0) + 0x20 = 0x20020
    mem.write64(0x20020, 0x1122334455667788ull);

    cpu.state().rip = 0x1000;
    cpu.state().fs_base = 0x20000;
    cpu.state().write_gpr64(1 /* RCX */, 0);

    TEST_ASSERT(cpu.step()); // executes mov rax, fs:[rcx + 0x20]
    TEST_ASSERT(cpu.state().read_gpr64(0 /* RAX */) == 0x1122334455667788ull);
}

void test_thread_gs_memory_read_execution() {
    GuestMemory mem(1024 * 1024);
    Cpu cpu(mem);

    // Code at 0x1000: mov rax, gs:[rcx + 0x10]; hlt
    // 0x65 0x48 0x8B 0x41 0x10, 0xF4
    mem.load(0x1000, {0x65, 0x48, 0x8B, 0x41, 0x10, 0xF4});
    // Target address: gs_base(0x30000) + rcx(0) + 0x10 = 0x30010
    mem.write64(0x30010, 0xDEADBEEFCAFEull);

    cpu.state().rip = 0x1000;
    cpu.state().gs_base = 0x30000;
    cpu.state().write_gpr64(1 /* RCX */, 0);

    TEST_ASSERT(cpu.step());
    TEST_ASSERT(cpu.state().read_gpr64(0 /* RAX */) == 0xDEADBEEFCAFEull);
}

void test_thread_fs_memory_write_execution() {
    GuestMemory mem(1024 * 1024);
    Cpu cpu(mem);

    // Code at 0x1000: mov fs:[rcx + 0x40], rax; hlt
    // 0x64 0x48 0x89 0x41 0x40, 0xF4
    mem.load(0x1000, {0x64, 0x48, 0x89, 0x41, 0x40, 0xF4});

    cpu.state().rip = 0x1000;
    cpu.state().fs_base = 0x40000;
    cpu.state().write_gpr64(1 /* RCX */, 0);
    cpu.state().write_gpr64(0 /* RAX */, 0xCAFEBABE12345678ull);

    TEST_ASSERT(cpu.step());
    TEST_ASSERT(mem.read64(0x40040) == 0xCAFEBABE12345678ull);
}

void test_thread_gs_memory_write_execution() {
    GuestMemory mem(1024 * 1024);
    Cpu cpu(mem);

    // Code at 0x1000: mov gs:[rcx + 0x50], rax; hlt
    // 0x65 0x48 0x89 0x41 0x50, 0xF4
    mem.load(0x1000, {0x65, 0x48, 0x89, 0x41, 0x50, 0xF4});

    cpu.state().rip = 0x1000;
    cpu.state().gs_base = 0x50000;
    cpu.state().write_gpr64(1 /* RCX */, 0);
    cpu.state().write_gpr64(0 /* RAX */, 0x9999AAAABBBBCCCCull);

    TEST_ASSERT(cpu.step());
    TEST_ASSERT(mem.read64(0x50050) == 0x9999AAAABBBBCCCCull);
}

void test_thread_lea_ignores_fs_override() {
    GuestMemory mem(1024 * 1024);
    Cpu cpu(mem);

    // Code at 0x1000: lea rax, fs:[rcx + 0x20]; hlt
    // 0x64 0x48 0x8D 0x41 0x20, 0xF4
    mem.load(0x1000, {0x64, 0x48, 0x8D, 0x41, 0x20, 0xF4});

    cpu.state().rip = 0x1000;
    cpu.state().fs_base = 0x70000; // Must NOT be added to LEA!
    cpu.state().write_gpr64(1 /* RCX */, 0x500);

    TEST_ASSERT(cpu.step());
    // LEA must calculate unsegmented offset (0x500 + 0x20 = 0x520), NOT 0x70520!
    TEST_ASSERT(cpu.state().read_gpr64(0 /* RAX */) == 0x520ull);
}

void test_thread_lea_ignores_gs_override() {
    GuestMemory mem(1024 * 1024);
    Cpu cpu(mem);

    // Code at 0x1000: lea rax, gs:[rcx + 0x30]; hlt
    // 0x65 0x48 0x8D 0x41 0x30, 0xF4
    mem.load(0x1000, {0x65, 0x48, 0x8D, 0x41, 0x30, 0xF4});

    cpu.state().rip = 0x1000;
    cpu.state().gs_base = 0x90000; // Must NOT be added to LEA!
    cpu.state().write_gpr64(1 /* RCX */, 0x800);

    TEST_ASSERT(cpu.step());
    // LEA must calculate unsegmented offset (0x800 + 0x30 = 0x830), NOT 0x90830!
    TEST_ASSERT(cpu.state().read_gpr64(0 /* RAX */) == 0x830ull);
}

void test_thread_ordinary_unsegmented_execution() {
    GuestMemory mem(1024 * 1024);
    Cpu cpu(mem);

    // Code at 0x1000: mov rax, [rcx + 0x20]; hlt (no prefix)
    // 0x48 0x8B 0x41 0x20, 0xF4
    mem.load(0x1000, {0x48, 0x8B, 0x41, 0x20, 0xF4});
    mem.write64(0x1020, 0x77778888ull);

    cpu.state().rip = 0x1000;
    cpu.state().fs_base = 0x50000; // Active segment bases
    cpu.state().gs_base = 0x60000;
    cpu.state().write_gpr64(1 /* RCX */, 0x1000);

    TEST_ASSERT(cpu.step());
    // Standard unsegmented read at 0x1000 + 0x20 = 0x1020
    TEST_ASSERT(cpu.state().read_gpr64(0 /* RAX */) == 0x77778888ull);
}

void test_thread_invalid_tid_rejection() {
    bool threw = false;
    try {
        kernel::Thread t(0, 100, "invalid_th");
    } catch (const kernel::KernelException& e) {
        threw = (e.category() == kernel::KernelErrorCategory::InvalidArgument);
    }
    TEST_ASSERT(threw);
}

void test_thread_suspended_transitions() {
    kernel::Thread t(1, 100, "susp_th");
    TEST_ASSERT(!t.is_suspended());

    // Created -> Suspended is invalid
    bool threw_created = false;
    try {
        t.transition_to(kernel::ThreadState::Suspended);
    } catch (const kernel::KernelException& e) {
        threw_created = (e.category() == kernel::KernelErrorCategory::InvalidStateTransition);
    }
    TEST_ASSERT(threw_created);

    t.transition_to(kernel::ThreadState::Ready);
    t.transition_to(kernel::ThreadState::Suspended);
    TEST_ASSERT(t.is_suspended());

    // Suspended -> Ready
    t.transition_to(kernel::ThreadState::Ready);
    TEST_ASSERT(t.state() == kernel::ThreadState::Ready);
    TEST_ASSERT(!t.is_suspended());

    // Blocked -> Suspended -> Blocked
    t.transition_to(kernel::ThreadState::Blocked);
    t.transition_to(kernel::ThreadState::Suspended);
    TEST_ASSERT(t.is_suspended());
    t.transition_to(kernel::ThreadState::Blocked);
    TEST_ASSERT(t.is_blocked());

    // Suspended -> Running is invalid (must go through Ready)
    t.transition_to(kernel::ThreadState::Suspended);
    bool threw_running = false;
    try {
        t.transition_to(kernel::ThreadState::Running);
    } catch (const kernel::KernelException& e) {
        threw_running = (e.category() == kernel::KernelErrorCategory::InvalidStateTransition);
    }
    TEST_ASSERT(threw_running);

    // Suspended -> Terminated is valid
    t.transition_to(kernel::ThreadState::Terminated);
    TEST_ASSERT(t.is_terminated());
}

void test_thread_last_error_diagnostics() {
    kernel::Thread t(1, 100, "diag_th");
    TEST_ASSERT(t.last_error().empty());
    t.set_last_error("Invalid opcode fault");
    TEST_ASSERT(t.last_error() == "Invalid opcode fault");
}

} // namespace

void run_kernel_thread_tests() {
    test_thread_independent_cpu_contexts();
    test_thread_register_preservation();
    test_thread_rip_rflags_preservation();
    test_thread_fs_gs_base_isolation();
    test_thread_state_transitions();
    test_thread_stack_alignment();
    test_thread_stack_guard_violations();
    test_thread_failed_creation_cleanup();

    // Execution-level tests for FS/GS and LEA
    test_thread_fs_memory_read_execution();
    test_thread_gs_memory_read_execution();
    test_thread_fs_memory_write_execution();
    test_thread_gs_memory_write_execution();
    test_thread_lea_ignores_fs_override();
    test_thread_lea_ignores_gs_override();
    test_thread_ordinary_unsegmented_execution();

    // M0.6 Hardening tests
    test_thread_invalid_tid_rejection();
    test_thread_suspended_transitions();
    test_thread_last_error_diagnostics();
}

} // namespace nexora
