#include "../test_framework.hpp"
#include "kernel/kernel.hpp"
#include "kernel/process.hpp"
#include "kernel/sync.hpp"
#include <iostream>
#include <vector>

namespace nexora {

namespace {

// Priority 1: Multiple threads executing within one process with shared memory
void test_integration_multithreaded_process_execution() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("multithread_proc");

    // Shared counter address in process virtual memory
    const std::uint64_t shared_counter_addr = 0x0000700000050000ull;
    proc->memory().map(shared_counter_addr, 4096, PageFlags::ReadWrite);
    proc->memory().write64(shared_counter_addr, 0);

    // Thread 1 code at 0x400000:
    // mov rdx, shared_counter_addr
    // add qword ptr [rdx], 1
    // add rax, 5
    // hlt
    // 0x48 0xBA [8-byte addr]
    // 0x48 0x83 0x02 0x01
    // 0x48 0x83 0xC0 0x05
    // 0xF4
    std::vector<std::uint8_t> code1 = {
        0x48, 0xBA, 0x00, 0x00, 0x05, 0x00, 0x00, 0x70, 0x00, 0x00, // mov rdx, 0x0000700000050000
        0x48, 0x83, 0x02, 0x01,                                     // add qword ptr [rdx], 1
        0x48, 0x83, 0xC0, 0x05,                                     // add rax, 5
        0xF4                                                        // hlt
    };
    proc->memory().map(0x400000, 4096, PageFlags::ReadWrite);
    proc->memory().load(0x400000, code1);
    proc->memory().protect(0x400000, 4096, PageFlags::ReadExecute);

    // Thread 2 code at 0x401000:
    // mov rdx, shared_counter_addr
    // add qword ptr [rdx], 10
    // add rax, 20
    // hlt
    std::vector<std::uint8_t> code2 = {
        0x48, 0xBA, 0x00, 0x00, 0x05, 0x00, 0x00, 0x70, 0x00, 0x00, // mov rdx, 0x0000700000050000
        0x48, 0x83, 0x02, 0x0A,                                     // add qword ptr [rdx], 10
        0x48, 0x83, 0xC0, 0x14,                                     // add rax, 20
        0xF4                                                        // hlt
    };
    proc->memory().map(0x401000, 4096, PageFlags::ReadWrite);
    proc->memory().load(0x401000, code2);
    proc->memory().protect(0x401000, 4096, PageFlags::ReadExecute);

    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "worker-1");
    auto t2 = proc->create_thread(kernel.allocate_tid(), 0x401000, 64 * 1024, "worker-2");

    t1->context().write_gpr64(0 /* RAX */, 10);
    t2->context().write_gpr64(0 /* RAX */, 100);

    kernel.scheduler().add_thread(t1);
    kernel.scheduler().add_thread(t2);

    TEST_ASSERT(kernel.scheduler().ready_count() == 2);

    // Run until all threads in process terminate
    const auto steps = kernel.run(20);
    TEST_ASSERT(steps == 2);
    TEST_ASSERT(t1->is_terminated());
    TEST_ASSERT(t2->is_terminated());

    // Both threads successfully executed their work and modified private context + shared memory
    TEST_ASSERT(t1->context().read_gpr64(0 /* RAX */) == 15);
    TEST_ASSERT(t2->context().read_gpr64(0 /* RAX */) == 120);

    // Shared counter = 0 + 1 + 10 = 11
    TEST_ASSERT(proc->memory().read64(shared_counter_addr) == 11);
}

// Priority 2: Multiple processes with isolated address spaces and CPU memory switching
void test_integration_multiprocess_isolation_and_context_switch() {
    kernel::Kernel kernel;
    auto p1 = kernel.create_process("proc1");
    auto p2 = kernel.create_process("proc2");

    // Identical virtual address in both processes
    const std::uint64_t target_vaddr = 0x0000700088880000ull;
    p1->memory().map(target_vaddr, 4096, PageFlags::ReadWrite);
    p2->memory().map(target_vaddr, 4096, PageFlags::ReadWrite);

    p1->memory().write64(target_vaddr, 0x1111111111111111ull);
    p2->memory().write64(target_vaddr, 0x2222222222222222ull);

    // Code at 0x400000:
    // mov rdx, target_vaddr
    // mov rax, [rdx]
    // hlt
    std::vector<std::uint8_t> code = {
        0x48, 0xBA, 0x00, 0x00, 0x88, 0x88, 0x00, 0x70, 0x00, 0x00, // mov rdx, target_vaddr
        0x48, 0x8B, 0x02,                                           // mov rax, [rdx]
        0xF4                                                        // hlt
    };

    p1->memory().map(0x400000, 4096, PageFlags::ReadWrite);
    p1->memory().load(0x400000, code);
    p1->memory().protect(0x400000, 4096, PageFlags::ReadExecute);

    p2->memory().map(0x400000, 4096, PageFlags::ReadWrite);
    p2->memory().load(0x400000, code);
    p2->memory().protect(0x400000, 4096, PageFlags::ReadExecute);

    auto t1 = p1->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "p1-th");
    auto t2 = p2->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "p2-th");

    kernel.scheduler().add_thread(t1);
    kernel.scheduler().add_thread(t2);

    kernel.run(10);

    TEST_ASSERT(t1->is_terminated());
    TEST_ASSERT(t2->is_terminated());

    // Process 1 read its own memory; Process 2 read its own memory
    TEST_ASSERT(t1->context().read_gpr64(0 /* RAX */) == 0x1111111111111111ull);
    TEST_ASSERT(t2->context().read_gpr64(0 /* RAX */) == 0x2222222222222222ull);
    TEST_ASSERT(p1->memory().read64(target_vaddr) == 0x1111111111111111ull);
    TEST_ASSERT(p2->memory().read64(target_vaddr) == 0x2222222222222222ull);
}

// Priority 3: Thread blocking and waking through synchronization
void test_integration_sync_blocking_and_waking_workflow() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("sync_integration_proc");

    std::vector<std::uint8_t> hlt_code = { 0xF4 };
    proc->memory().map(0x400000, 4096, PageFlags::ReadWrite);
    proc->memory().load(0x400000, hlt_code);
    proc->memory().protect(0x400000, 4096, PageFlags::ReadExecute);

    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t1");
    auto t2 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t2");

    kernel.scheduler().add_thread(t1);
    kernel.scheduler().add_thread(t2);

    kernel::GuestMutex mutex;

    // T1 acquires mutex
    TEST_ASSERT(kernel.mutex_lock(mutex, t1->tid()));
    TEST_ASSERT(mutex.is_locked());
    TEST_ASSERT(mutex.owner() == t1->tid());

    // T2 attempts to acquire mutex -> contention blocks T2
    TEST_ASSERT(!kernel.mutex_lock(mutex, t2->tid()));
    TEST_ASSERT(t2->is_blocked());
    TEST_ASSERT(kernel.scheduler().ready_count() == 1); // only T1 in ready queue

    // Execute T1
    TEST_ASSERT(kernel.step());
    TEST_ASSERT(t1->is_terminated());
    TEST_ASSERT(kernel.scheduler().ready_count() == 0); // T2 still blocked

    // T1 unlocks mutex -> ownership transfers to T2 and wakes T2
    kernel.mutex_unlock(mutex, t1->tid());
    TEST_ASSERT(mutex.is_locked());
    TEST_ASSERT(mutex.owner() == t2->tid());
    TEST_ASSERT(t2->state() == kernel::ThreadState::Ready);
    TEST_ASSERT(kernel.scheduler().ready_count() == 1);

    // Execute T2
    TEST_ASSERT(kernel.step());
    TEST_ASSERT(t2->is_terminated());
    TEST_ASSERT(kernel.scheduler().ready_count() == 0);
}

// Priority 4: Thread termination while other threads remain active
void test_integration_thread_termination_sibling_active() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("sibling_proc");

    std::vector<std::uint8_t> code = {
        0x48, 0x83, 0xC0, 0x01, // add rax, 1
        0xF4                    // hlt
    };
    proc->memory().map(0x400000, 4096, PageFlags::ReadWrite);
    proc->memory().load(0x400000, code);
    proc->memory().protect(0x400000, 4096, PageFlags::ReadExecute);

    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t1");
    auto t2 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t2");
    auto t3 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t3");

    t1->context().write_gpr64(0, 10);
    t2->context().write_gpr64(0, 20);
    t3->context().write_gpr64(0, 30);

    kernel.scheduler().add_thread(t1);
    kernel.scheduler().add_thread(t2);
    kernel.scheduler().add_thread(t3);

    TEST_ASSERT(kernel.scheduler().ready_count() == 3);

    // Prematurely terminate t2 before it gets scheduled
    kernel.terminate_thread(t2->tid(), 99);
    TEST_ASSERT(t2->is_terminated());
    TEST_ASSERT(t2->exit_code() == 99);
    TEST_ASSERT(kernel.scheduler().ready_count() == 2);

    // Run scheduler: t1 and t3 should execute and finish unaffected
    const auto steps = kernel.run(10);
    TEST_ASSERT(steps == 2);
    TEST_ASSERT(t1->is_terminated());
    TEST_ASSERT(t3->is_terminated());
    TEST_ASSERT(t1->context().read_gpr64(0) == 11);
    TEST_ASSERT(t3->context().read_gpr64(0) == 31);
}

// Priority 5: Process destruction and associated resource cleanup
void test_integration_process_destruction_cleanup() {
    kernel::Kernel kernel;
    auto p1 = kernel.create_process("doomed_proc");
    auto p2 = kernel.create_process("surviving_proc");

    std::vector<std::uint8_t> hlt_code = { 0xF4 };
    p1->memory().map(0x400000, 4096, PageFlags::ReadWrite);
    p1->memory().load(0x400000, hlt_code);
    p1->memory().protect(0x400000, 4096, PageFlags::ReadExecute);

    p2->memory().map(0x400000, 4096, PageFlags::ReadWrite);
    p2->memory().load(0x400000, hlt_code);
    p2->memory().protect(0x400000, 4096, PageFlags::ReadExecute);

    auto t1 = p1->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "p1-t1");
    auto t2 = p2->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "p2-t1");

    kernel.scheduler().add_thread(t1);
    kernel.scheduler().add_thread(t2);

    TEST_ASSERT(kernel.scheduler().ready_count() == 2);

    // Destroy process 1
    const auto p1_pid = p1->pid();
    kernel.terminate_process(p1_pid, 0);

    TEST_ASSERT(kernel.find_process(p1_pid) == nullptr);
    TEST_ASSERT(t1->is_terminated());
    TEST_ASSERT(kernel.scheduler().ready_count() == 1); // only p2 thread remains

    // Execute surviving process thread
    TEST_ASSERT(kernel.step());
    TEST_ASSERT(t2->is_terminated());
    TEST_ASSERT(kernel.scheduler().ready_count() == 0);
}

// Priority 6: Scheduler behavior with mixed runnable, blocked, suspended, and terminated threads
void test_integration_mixed_scheduler_states() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("mixed_proc");

    std::vector<std::uint8_t> hlt_code = { 0xF4 };
    proc->memory().map(0x400000, 4096, PageFlags::ReadWrite);
    proc->memory().load(0x400000, hlt_code);
    proc->memory().protect(0x400000, 4096, PageFlags::ReadExecute);

    auto t_ready = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "ready_th");
    auto t_blocked = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "blocked_th");
    auto t_suspended = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "suspended_th");
    auto t_term = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "term_th");

    kernel.scheduler().add_thread(t_ready);
    kernel.scheduler().add_thread(t_blocked);
    kernel.scheduler().add_thread(t_suspended);

    // Block t_blocked via mutex
    kernel::GuestMutex mutex;
    kernel.mutex_lock(mutex, t_ready->tid());
    kernel.mutex_lock(mutex, t_blocked->tid()); // blocks t_blocked

    // Suspend t_suspended
    kernel.scheduler().suspend(t_suspended->tid());
    TEST_ASSERT(t_suspended->is_suspended());

    // Terminate t_term directly
    kernel.terminate_thread(t_term->tid(), 0);
    TEST_ASSERT(t_term->is_terminated());

    // Only t_ready should be in ready queue
    TEST_ASSERT(kernel.scheduler().ready_count() == 1);

    // Execute t_ready
    TEST_ASSERT(kernel.step());
    TEST_ASSERT(t_ready->is_terminated());
    TEST_ASSERT(kernel.scheduler().ready_count() == 0);

    // Resume suspended thread
    kernel.scheduler().resume(t_suspended->tid());
    TEST_ASSERT(t_suspended->state() == kernel::ThreadState::Ready);
    TEST_ASSERT(kernel.scheduler().ready_count() == 1);

    // Unlock mutex to wake blocked thread
    kernel.mutex_unlock(mutex, t_ready->tid());
    TEST_ASSERT(t_blocked->state() == kernel::ThreadState::Ready);
    TEST_ASSERT(kernel.scheduler().ready_count() == 2);

    // Step remaining two threads to completion
    TEST_ASSERT(kernel.step());
    TEST_ASSERT(kernel.step());
    TEST_ASSERT(kernel.scheduler().ready_count() == 0);
    TEST_ASSERT(t_suspended->is_terminated());
    TEST_ASSERT(t_blocked->is_terminated());
}

// Priority 7: Failure handling and TID recycling
void test_integration_failure_handling_and_tid_recycling() {
    kernel::Kernel kernel;

    // 1. Failure handling: non-existent file load
    bool load_threw = false;
    try {
        kernel.load_executable("non_existent_file.elf");
    } catch (const std::exception&) {
        load_threw = true;
    }
    TEST_ASSERT(load_threw);
    // Rolled back: zero zombie processes in kernel
    TEST_ASSERT(kernel.process_count() == 0);

    // 2. TID recycling: allocate, terminate, reap, recycle
    auto proc = kernel.create_process("recycle_proc");
    const auto tid1 = kernel.allocate_tid();
    const auto tid2 = kernel.allocate_tid();
    TEST_ASSERT(tid1 != tid2);

    auto t1 = proc->create_thread(tid1, 0x400000, 64 * 1024, "t1");
    auto t2 = proc->create_thread(tid2, 0x400000, 64 * 1024, "t2");

    // Terminate and reap t1
    proc->terminate_thread(tid1, 0);
    TEST_ASSERT(proc->reap_thread(tid1));
    kernel.recycle_tid(tid1);

    // Next allocate_tid reuses recycled tid1!
    const auto tid_reused = kernel.allocate_tid();
    TEST_ASSERT(tid_reused == tid1);

    // Clean up
    proc->terminate(0);
}

} // namespace

void run_kernel_integration_tests() {
    test_integration_multithreaded_process_execution();
    test_integration_multiprocess_isolation_and_context_switch();
    test_integration_sync_blocking_and_waking_workflow();
    test_integration_thread_termination_sibling_active();
    test_integration_process_destruction_cleanup();
    test_integration_mixed_scheduler_states();
    test_integration_failure_handling_and_tid_recycling();
}

} // namespace nexora
