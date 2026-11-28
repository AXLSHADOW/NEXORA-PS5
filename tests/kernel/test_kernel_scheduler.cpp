#include "../test_framework.hpp"
#include "kernel/kernel.hpp"
#include <iostream>
#include <vector>

namespace nexora {

namespace {

void test_scheduler_deterministic_round_robin() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("rr_proc");

    // Thread 1, 2, 3: simple HLT
    std::vector<std::uint8_t> hlt_code = { 0xF4 }; // HLT
    proc->memory().map(0x400000, 4096, PageFlags::ReadWrite);
    proc->memory().load(0x400000, hlt_code);
    proc->memory().protect(0x400000, 4096, PageFlags::ReadExecute);

    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t1");
    auto t2 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t2");
    auto t3 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t3");

    kernel.scheduler().add_thread(t1);
    kernel.scheduler().add_thread(t2);
    kernel.scheduler().add_thread(t3);

    TEST_ASSERT(kernel.scheduler().ready_count() == 3);

    // Step 1: executes t1
    TEST_ASSERT(kernel.step());
    TEST_ASSERT(t1->is_terminated());
    TEST_ASSERT(kernel.scheduler().ready_count() == 2);

    // Step 2: executes t2
    TEST_ASSERT(kernel.step());
    TEST_ASSERT(t2->is_terminated());
    TEST_ASSERT(kernel.scheduler().ready_count() == 1);

    // Step 3: executes t3
    TEST_ASSERT(kernel.step());
    TEST_ASSERT(t3->is_terminated());
    TEST_ASSERT(kernel.scheduler().ready_count() == 0);
}

void test_scheduler_context_switching() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("ctx_proc");

    // Code for t1 at 0x400000: mov eax, 42; hlt
    std::vector<std::uint8_t> code1 = { 0xB8, 0x2A, 0x00, 0x00, 0x00, 0xF4 };
    proc->memory().map(0x400000, 4096, PageFlags::ReadWrite);
    proc->memory().load(0x400000, code1);
    proc->memory().protect(0x400000, 4096, PageFlags::ReadExecute);

    // Code for t2 at 0x401000: mov eax, 99; hlt
    std::vector<std::uint8_t> code2 = { 0xB8, 0x63, 0x00, 0x00, 0x00, 0xF4 };
    proc->memory().map(0x401000, 4096, PageFlags::ReadWrite);
    proc->memory().load(0x401000, code2);
    proc->memory().protect(0x401000, 4096, PageFlags::ReadExecute);

    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t1");
    auto t2 = proc->create_thread(kernel.allocate_tid(), 0x401000, 64 * 1024, "t2");

    kernel.scheduler().add_thread(t1);
    kernel.scheduler().add_thread(t2);

    kernel.run(10);

    TEST_ASSERT(t1->is_terminated());
    TEST_ASSERT(t2->is_terminated());
    TEST_ASSERT(t1->context().read_gpr64(0 /* RAX */) == 42);
    TEST_ASSERT(t2->context().read_gpr64(0 /* RAX */) == 99);
}

void test_scheduler_quantum_exhaustion() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("quantum_proc");

    // Loop: 0x400000: add rax, 1 (48 83 C0 01); jmp -6 (EB FA)
    std::vector<std::uint8_t> loop_code = {
        0x48, 0x83, 0xC0, 0x01, // add rax, 1 (4 bytes)
        0xEB, 0xFA              // jmp -6 to 0x400000 (2 bytes)
    };
    proc->memory().map(0x400000, 4096, PageFlags::ReadWrite);
    proc->memory().load(0x400000, loop_code);
    proc->memory().protect(0x400000, 4096, PageFlags::ReadExecute);

    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t1");

    // Configure small quantum: 10 instructions
    kernel.scheduler().set_quantum(10);
    kernel.scheduler().add_thread(t1);

    // Step 1: executes exactly 10 instructions
    TEST_ASSERT(kernel.step());
    TEST_ASSERT(!t1->is_terminated());
    TEST_ASSERT(t1->state() == kernel::ThreadState::Ready);
    TEST_ASSERT(t1->instructions_executed() == 10);
    TEST_ASSERT(kernel.scheduler().ready_count() == 1);

    // Step 2: executes another 10 instructions
    TEST_ASSERT(kernel.step());
    TEST_ASSERT(t1->instructions_executed() == 20);
}

void test_scheduler_yield_behavior() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("yield_proc");

    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t1");
    auto t2 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t2");

    kernel.scheduler().add_thread(t1);
    kernel.scheduler().add_thread(t2);

    // Manually yield t1: t1 is rotated to back of ready queue
    kernel.scheduler().yield(t1->tid());

    TEST_ASSERT(kernel.scheduler().ready_count() == 2);
    TEST_ASSERT(t1->state() == kernel::ThreadState::Ready);
    TEST_ASSERT(t2->state() == kernel::ThreadState::Ready);
}

void test_scheduler_duplicate_yield() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("dup_yield_proc");

    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t1");
    kernel.scheduler().add_thread(t1);

    TEST_ASSERT(kernel.scheduler().ready_count() == 1);
    // Yielding ready thread repeatedly must preserve ready queue invariants
    kernel.scheduler().yield(t1->tid());
    TEST_ASSERT(kernel.scheduler().ready_count() == 1);
    kernel.scheduler().yield(t1->tid());
    TEST_ASSERT(kernel.scheduler().ready_count() == 1);
}

void test_scheduler_blocked_thread_exclusion() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("block_proc");

    std::vector<std::uint8_t> hlt_code = { 0xF4 };
    proc->memory().map(0x400000, 4096, PageFlags::ReadWrite);
    proc->memory().load(0x400000, hlt_code);
    proc->memory().protect(0x400000, 4096, PageFlags::ReadExecute);

    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t1");
    auto t2 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t2");

    kernel.scheduler().add_thread(t1);
    kernel.scheduler().add_thread(t2);

    // Mutex contention: t1 locks, t2 blocks
    kernel::GuestMutex mutex;
    TEST_ASSERT(kernel.mutex_lock(mutex, t1->tid()));
    TEST_ASSERT(!kernel.mutex_lock(mutex, t2->tid())); // t2 blocks

    TEST_ASSERT(t2->is_blocked());
    TEST_ASSERT(kernel.scheduler().ready_count() == 1); // only t1 is ready

    // Step scheduler: t1 executes and terminates
    TEST_ASSERT(kernel.step());
    TEST_ASSERT(t1->is_terminated());

    // Ready queue is now empty because t2 is still blocked!
    TEST_ASSERT(kernel.scheduler().ready_count() == 0);
    TEST_ASSERT(!kernel.step()); // Returns false
}

void test_scheduler_blocking_non_current_thread() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("block_nc_proc");

    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t1");
    auto t2 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t2");

    kernel.scheduler().add_thread(t1);
    kernel.scheduler().add_thread(t2);

    TEST_ASSERT(kernel.scheduler().ready_count() == 2);
    // Explicitly block non-current ready thread t2
    kernel.scheduler().block(t2->tid());

    TEST_ASSERT(t2->is_blocked());
    TEST_ASSERT(kernel.scheduler().ready_count() == 1);

    // Duplicate block call is a no-op
    kernel.scheduler().block(t2->tid());
    TEST_ASSERT(t2->is_blocked());
    TEST_ASSERT(kernel.scheduler().ready_count() == 1);
}

void test_scheduler_wakeup_behavior() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("wake_proc");

    std::vector<std::uint8_t> hlt_code = { 0xF4 };
    proc->memory().map(0x400000, 4096, PageFlags::ReadWrite);
    proc->memory().load(0x400000, hlt_code);
    proc->memory().protect(0x400000, 4096, PageFlags::ReadExecute);

    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t1");
    auto t2 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t2");

    kernel.scheduler().add_thread(t1);
    kernel.scheduler().add_thread(t2);

    kernel::GuestMutex mutex;
    kernel.mutex_lock(mutex, t1->tid());
    kernel.mutex_lock(mutex, t2->tid()); // t2 blocked

    // Step executes t1
    kernel.step();
    TEST_ASSERT(t1->is_terminated());

    // Unlock mutex -> wakes t2
    kernel.mutex_unlock(mutex, t1->tid());
    TEST_ASSERT(t2->state() == kernel::ThreadState::Ready);
    TEST_ASSERT(kernel.scheduler().ready_count() == 1);

    // Duplicate wake on already-ready thread is a no-op
    kernel.scheduler().wake(t2);
    TEST_ASSERT(kernel.scheduler().ready_count() == 1);

    // Step executes t2
    TEST_ASSERT(kernel.step());
    TEST_ASSERT(t2->is_terminated());
    TEST_ASSERT(kernel.scheduler().ready_count() == 0);
}

void test_scheduler_terminated_thread_exclusion() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("term_proc");

    std::vector<std::uint8_t> hlt_code = { 0xF4 };
    proc->memory().map(0x400000, 4096, PageFlags::ReadWrite);
    proc->memory().load(0x400000, hlt_code);
    proc->memory().protect(0x400000, 4096, PageFlags::ReadExecute);

    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t1");
    kernel.scheduler().add_thread(t1);

    kernel.step();
    TEST_ASSERT(t1->is_terminated());

    // Attempting to re-schedule a terminated thread throws
    bool threw = false;
    try {
        kernel.scheduler().add_thread(t1);
    } catch (const kernel::KernelException& e) {
        threw = (e.category() == kernel::KernelErrorCategory::InvalidStateTransition);
    }
    TEST_ASSERT(threw);

    // Attempting to wake a terminated thread throws
    bool threw_wake = false;
    try {
        kernel.scheduler().wake(t1);
    } catch (const kernel::KernelException& e) {
        threw_wake = (e.category() == kernel::KernelErrorCategory::InvalidStateTransition);
    }
    TEST_ASSERT(threw_wake);
}

void test_scheduler_empty_ready_queue() {
    kernel::Kernel kernel;
    TEST_ASSERT(kernel.scheduler().ready_count() == 0);
    TEST_ASSERT(!kernel.step());
    TEST_ASSERT(kernel.run(10) == 0);
}

void test_scheduler_repeated_scheduling() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("repeat_proc");

    std::vector<std::uint8_t> code = {
        0xB8, 0x01, 0x00, 0x00, 0x00, // mov eax, 1
        0xF4                         // hlt
    };
    proc->memory().map(0x400000, 4096, PageFlags::ReadWrite);
    proc->memory().load(0x400000, code);
    proc->memory().protect(0x400000, 4096, PageFlags::ReadExecute);

    for (std::size_t i = 0; i < 5; ++i) {
        auto t = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024);
        kernel.scheduler().add_thread(t);
    }

    TEST_ASSERT(kernel.scheduler().ready_count() == 5);
    const auto steps = kernel.run(20);
    TEST_ASSERT(steps == 5);
    TEST_ASSERT(kernel.scheduler().ready_count() == 0);
    for (const auto& t : proc->threads()) {
        TEST_ASSERT(t->is_terminated());
        TEST_ASSERT(t->context().read_gpr64(0) == 1);
    }
}

void test_scheduler_deterministic_two_thread_context_switch_lifecycle() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("multithread_ctx_proc");

    // Thread 1 code at 0x400000:
    // add rax, 1   (48 83 C0 01) - 4 bytes
    // add rbx, 2   (48 83 C3 02) - 4 bytes
    // jmp -10      (EB F6)       - 2 bytes (jumps back to 0x400000)
    std::vector<std::uint8_t> code1 = {
        0x48, 0x83, 0xC0, 0x01,
        0x48, 0x83, 0xC3, 0x02,
        0xEB, 0xF6
    };
    proc->memory().map(0x400000, 4096, PageFlags::ReadWrite);
    proc->memory().load(0x400000, code1);
    proc->memory().protect(0x400000, 4096, PageFlags::ReadExecute);

    // Thread 2 code at 0x401000:
    // add rax, 10  (48 83 C0 0A) - 4 bytes
    // add rbx, 20  (48 83 C3 14) - 4 bytes
    // jmp -10      (EB F6)       - 2 bytes (jumps back to 0x401000)
    std::vector<std::uint8_t> code2 = {
        0x48, 0x83, 0xC0, 0x0A,
        0x48, 0x83, 0xC3, 0x14,
        0xEB, 0xF6
    };
    proc->memory().map(0x401000, 4096, PageFlags::ReadWrite);
    proc->memory().load(0x401000, code2);
    proc->memory().protect(0x401000, 4096, PageFlags::ReadExecute);

    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "worker-1");
    auto t2 = proc->create_thread(kernel.allocate_tid(), 0x401000, 64 * 1024, "worker-2");

    // Initialize distinct register states for T1
    t1->context().write_gpr64(static_cast<std::size_t>(Reg64::RAX), 100);
    t1->context().write_gpr64(static_cast<std::size_t>(Reg64::RBX), 200);
    t1->set_fs_base(0x0000700010000000ull);
    t1->set_gs_base(0x0000700020000000ull);

    // Initialize distinct register states for T2
    t2->context().write_gpr64(static_cast<std::size_t>(Reg64::RAX), 1000);
    t2->context().write_gpr64(static_cast<std::size_t>(Reg64::RBX), 2000);
    t2->set_fs_base(0x0000700030000000ull);
    t2->set_gs_base(0x0000700040000000ull);

    // Quantum of exactly 3 instructions (one full loop iteration: add, add, jmp)
    kernel.scheduler().set_quantum(3);
    kernel.scheduler().add_thread(t1);
    kernel.scheduler().add_thread(t2);

    TEST_ASSERT(kernel.scheduler().ready_count() == 2);

    // Step 1: Dispatches T1 through actual scheduler dispatch path
    TEST_ASSERT(kernel.step());
    TEST_ASSERT(t1->context().read_gpr64(static_cast<std::size_t>(Reg64::RAX)) == 101);
    TEST_ASSERT(t1->context().read_gpr64(static_cast<std::size_t>(Reg64::RBX)) == 202);
    TEST_ASSERT(t1->context().rip == 0x400000);
    TEST_ASSERT(t1->context().fs_base == 0x0000700010000000ull);
    TEST_ASSERT(t1->context().gs_base == 0x0000700020000000ull);
    // T2 must remain untouched
    TEST_ASSERT(t2->context().read_gpr64(static_cast<std::size_t>(Reg64::RAX)) == 1000);
    TEST_ASSERT(t2->context().read_gpr64(static_cast<std::size_t>(Reg64::RBX)) == 2000);

    // Step 2: Dispatches T2 through actual scheduler dispatch path
    TEST_ASSERT(kernel.step());
    TEST_ASSERT(t2->context().read_gpr64(static_cast<std::size_t>(Reg64::RAX)) == 1010);
    TEST_ASSERT(t2->context().read_gpr64(static_cast<std::size_t>(Reg64::RBX)) == 2020);
    TEST_ASSERT(t2->context().rip == 0x401000);
    TEST_ASSERT(t2->context().fs_base == 0x0000700030000000ull);
    TEST_ASSERT(t2->context().gs_base == 0x0000700040000000ull);

    // Step 3: Resumes T1 again (second yield and resume cycle)
    TEST_ASSERT(kernel.step());
    TEST_ASSERT(t1->context().read_gpr64(static_cast<std::size_t>(Reg64::RAX)) == 102);
    TEST_ASSERT(t1->context().read_gpr64(static_cast<std::size_t>(Reg64::RBX)) == 204);
    TEST_ASSERT(t1->context().rip == 0x400000);

    // Step 4: Resumes T2 again (second yield and resume cycle)
    TEST_ASSERT(kernel.step());
    TEST_ASSERT(t2->context().read_gpr64(static_cast<std::size_t>(Reg64::RAX)) == 1020);
    TEST_ASSERT(t2->context().read_gpr64(static_cast<std::size_t>(Reg64::RBX)) == 2040);
    TEST_ASSERT(t2->context().rip == 0x401000);

    // Verify context isolation: registers, RIP, FS, GS, RFLAGS
    TEST_ASSERT(t1->context().fs_base == 0x0000700010000000ull);
    TEST_ASSERT(t1->context().gs_base == 0x0000700020000000ull);
    TEST_ASSERT(t2->context().fs_base == 0x0000700030000000ull);
    TEST_ASSERT(t2->context().gs_base == 0x0000700040000000ull);
    TEST_ASSERT(t1->instructions_executed() == 6);
    TEST_ASSERT(t2->instructions_executed() == 6);
}

void test_scheduler_suspend_resume_lifecycle() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("susp_proc");
    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t1");
    auto t2 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t2");

    kernel.scheduler().add_thread(t1);
    kernel.scheduler().add_thread(t2);
    TEST_ASSERT(kernel.scheduler().ready_count() == 2);

    // Suspend t1: removed from ready queue
    kernel.scheduler().suspend(t1->tid());
    TEST_ASSERT(t1->is_suspended());
    TEST_ASSERT(kernel.scheduler().ready_count() == 1);

    // Duplicate suspend is no-op
    kernel.scheduler().suspend(t1->tid());
    TEST_ASSERT(t1->is_suspended());
    TEST_ASSERT(kernel.scheduler().ready_count() == 1);

    // Resume t1: transitions to Ready and added back to ready queue
    kernel.scheduler().resume(t1->tid());
    TEST_ASSERT(t1->state() == kernel::ThreadState::Ready);
    TEST_ASSERT(kernel.scheduler().ready_count() == 2);

    // Duplicate resume is no-op
    kernel.scheduler().resume(t1->tid());
    TEST_ASSERT(kernel.scheduler().ready_count() == 2);

    // Terminated thread rejects suspend and resume
    proc->terminate_thread(t1->tid(), 0);
    TEST_ASSERT(t1->is_terminated());

    bool threw_susp = false;
    try {
        kernel.scheduler().suspend(t1->tid());
    } catch (const kernel::KernelException& e) {
        threw_susp = (e.category() == kernel::KernelErrorCategory::InvalidStateTransition);
    }
    TEST_ASSERT(threw_susp);

    bool threw_resume = false;
    try {
        kernel.scheduler().resume(t1->tid());
    } catch (const kernel::KernelException& e) {
        threw_resume = (e.category() == kernel::KernelErrorCategory::InvalidStateTransition);
    }
    TEST_ASSERT(threw_resume);
}

void test_scheduler_invalid_add_thread_states() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("inv_add_proc");
    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t1");
    kernel.scheduler().add_thread(t1);

    // Suspend t1
    kernel.scheduler().suspend(t1->tid());
    TEST_ASSERT(t1->is_suspended());

    // Adding Suspended thread directly to ready queue must throw
    bool threw_susp = false;
    try {
        kernel.scheduler().add_thread(t1);
    } catch (const kernel::KernelException& e) {
        threw_susp = (e.category() == kernel::KernelErrorCategory::InvalidStateTransition);
    }
    TEST_ASSERT(threw_susp);
}

void test_scheduler_step_pruning_invalid_entries() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("prune_proc");

    std::vector<std::uint8_t> hlt_code = { 0xF4 };
    proc->memory().map(0x400000, 4096, PageFlags::ReadWrite);
    proc->memory().load(0x400000, hlt_code);
    proc->memory().protect(0x400000, 4096, PageFlags::ReadExecute);

    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t1");
    auto t2 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t2");

    kernel.scheduler().add_thread(t1);
    kernel.scheduler().add_thread(t2);

    // Block t1 directly without removing from ready queue to simulate stale entry
    t1->transition_to(kernel::ThreadState::Blocked);

    // Step should prune t1 from the front and execute t2
    TEST_ASSERT(kernel.step());
    TEST_ASSERT(t2->is_terminated());
    TEST_ASSERT(kernel.scheduler().ready_count() == 0);
}

} // namespace

void run_kernel_scheduler_tests() {
    test_scheduler_deterministic_round_robin();
    test_scheduler_context_switching();
    test_scheduler_quantum_exhaustion();
    test_scheduler_yield_behavior();
    test_scheduler_duplicate_yield();
    test_scheduler_blocked_thread_exclusion();
    test_scheduler_blocking_non_current_thread();
    test_scheduler_wakeup_behavior();
    test_scheduler_terminated_thread_exclusion();
    test_scheduler_empty_ready_queue();
    test_scheduler_repeated_scheduling();
    test_scheduler_deterministic_two_thread_context_switch_lifecycle();

    // M0.6 Hardening tests
    test_scheduler_suspend_resume_lifecycle();
    test_scheduler_invalid_add_thread_states();
    test_scheduler_step_pruning_invalid_entries();
}

} // namespace nexora
