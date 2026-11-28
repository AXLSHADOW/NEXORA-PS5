#include "../test_framework.hpp"
#include "kernel/kernel.hpp"
#include "kernel/process.hpp"
#include "kernel/sync.hpp"
#include <iostream>
#include <vector>

namespace nexora {

namespace {

// Defect 1: Terminating the main thread must terminate the process and all sibling threads,
// clean up their synchronization resources, and unbind CPU memory.
void test_defect_main_thread_termination_cleans_siblings_and_process() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("main_term_proc");
    const auto pid = proc->pid();

    auto t_main = proc->create_main_thread(
        kernel.allocate_tid(), 0x400000, 0x7ffffff10000, 0x7ffffff00000, 64 * 1024, 0x7fffffeff000, "main");
    auto t_sibling = proc->create_thread(
        kernel.allocate_tid(), 0x401000, 64 * 1024, "sibling");

    kernel.scheduler().add_thread(t_main);
    kernel.scheduler().add_thread(t_sibling);

    kernel::GuestMutex mutex;
    // Sibling acquires mutex
    TEST_ASSERT(kernel.mutex_lock(mutex, t_sibling->tid()));
    TEST_ASSERT(mutex.is_locked());
    TEST_ASSERT(mutex.owner() == t_sibling->tid());

    // Terminate main thread via Kernel API
    kernel.terminate_thread(t_main->tid(), 42);

    // Invariant: Main thread termination must terminate entire process
    TEST_ASSERT(kernel.find_process(pid) == nullptr);
    TEST_ASSERT(t_main->is_terminated());
    TEST_ASSERT(t_sibling->is_terminated());

    // Invariant: Sibling must not remain in scheduler
    TEST_ASSERT(kernel.scheduler().ready_count() == 0);

    // Invariant: Sibling's mutex must be cleaned up, not orphaned
    TEST_ASSERT(!mutex.is_locked());
    TEST_ASSERT(mutex.owner() == 0);
}

// Defect 2: Transactional rollback on failed synchronization wait/block
void test_defect_transactional_rollback_on_failed_sync_block() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("sync_rollback_proc");
    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024);
    kernel.scheduler().add_thread(t1);

    kernel::GuestMutex mutex;
    kernel.mutex_lock(mutex, t1->tid());

    // Create a thread in Created state (not scheduled in scheduler)
    auto t_unstarted = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024);
    // Attempting to lock should fail validation because unstarted thread is not runnable
    bool threw = false;
    try {
        kernel.mutex_lock(mutex, t_unstarted->tid());
    } catch (const kernel::KernelException&) {
        threw = true;
    }
    TEST_ASSERT(threw);

    // Mutex wait queue must NOT retain the unstarted thread ID!
    TEST_ASSERT(mutex.waiting_count() == 0);
}

// Defect 3: TID recycling must not issue an ID that is still referenced in wait queues
void test_defect_recycle_tid_stale_wait_queue_protection() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("stale_tid_proc");
    const auto tid = kernel.allocate_tid();

    auto t = proc->create_thread(tid, 0x400000, 64 * 1024);
    kernel.scheduler().add_thread(t);

    kernel::GuestSemaphore sem(0, 5);
    kernel.semaphore_wait(sem, tid); // tid is in sem wait queue and blocked

    // Terminate and reap thread from process tracking without cleaning up sync
    proc->terminate_thread(tid);
    TEST_ASSERT(proc->reap_thread(tid));
    TEST_ASSERT(proc->find_thread(tid) == nullptr);

    // Recycling this TID must be rejected because it is still in sem's wait queue!
    kernel.recycle_tid(tid);

    // The next allocate_tid must NOT reuse this stale TID!
    const auto new_tid = kernel.allocate_tid();
    TEST_ASSERT(new_tid != tid);
}

// Defect 5: Suspending a Created thread before scheduling must be rejected
void test_defect_suspend_created_thread_rejection() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("susp_created_proc");
    auto t = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024);

    bool threw = false;
    try {
        kernel.scheduler().suspend(t->tid());
    } catch (const kernel::KernelException& e) {
        threw = (e.category() == kernel::KernelErrorCategory::InvalidStateTransition);
    }
    TEST_ASSERT(threw);
}

// Defect 7: Destroying a mutex or semaphore must cleanly unregister from kernel
void test_defect_mutex_destructor_auto_unregisters_from_kernel() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("unreg_proc");
    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024);
    kernel.scheduler().add_thread(t1);

    {
        kernel::GuestMutex local_mutex;
        kernel.mutex_lock(local_mutex, t1->tid());
    } // local_mutex destroyed here!

    // cleanup_thread_sync should safely iterate tracked mutexes without crashing
    kernel.cleanup_thread_sync(t1->tid());
}

} // namespace

void run_kernel_audit_regression_tests() {
    test_defect_main_thread_termination_cleans_siblings_and_process();
    test_defect_transactional_rollback_on_failed_sync_block();
    test_defect_recycle_tid_stale_wait_queue_protection();
    test_defect_suspend_created_thread_rejection();
    test_defect_mutex_destructor_auto_unregisters_from_kernel();
}

} // namespace nexora
