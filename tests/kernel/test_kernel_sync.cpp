#include "../test_framework.hpp"
#include "kernel/kernel.hpp"
#include "kernel/sync.hpp"
#include <iostream>

namespace nexora {

namespace {

void test_mutex_lock_unlock() {
    kernel::GuestMutex mutex;
    TEST_ASSERT(!mutex.is_locked());
    TEST_ASSERT(mutex.owner() == 0);

    // Acquire lock
    TEST_ASSERT(mutex.lock(1));
    TEST_ASSERT(mutex.is_locked());
    TEST_ASSERT(mutex.owner() == 1);

    // Unlock
    const auto woken = mutex.unlock(1);
    TEST_ASSERT(!woken.has_value());
    TEST_ASSERT(!mutex.is_locked());
    TEST_ASSERT(mutex.owner() == 0);
}

void test_mutex_contention() {
    kernel::GuestMutex mutex;
    TEST_ASSERT(mutex.lock(1));

    // Thread 2 attempts to lock -> blocked and queued
    TEST_ASSERT(!mutex.lock(2));
    TEST_ASSERT(mutex.waiting_count() == 1);
    TEST_ASSERT(mutex.owner() == 1);

    // Thread 3 attempts to lock -> blocked and queued
    TEST_ASSERT(!mutex.lock(3));
    TEST_ASSERT(mutex.waiting_count() == 2);
}

void test_mutex_invalid_ownership() {
    kernel::GuestMutex mutex;
    TEST_ASSERT(mutex.lock(1));

    // Thread 2 tries to unlock Thread 1's mutex -> throws InvalidOwnership
    bool threw = false;
    try {
        mutex.unlock(2);
    } catch (const kernel::KernelException& e) {
        threw = (e.category() == kernel::KernelErrorCategory::InvalidOwnership);
    }
    TEST_ASSERT(threw);

    // Recursive lock attempt by owner -> throws InvalidOwnership
    bool threw_rec = false;
    try {
        mutex.lock(1);
    } catch (const kernel::KernelException& e) {
        threw_rec = (e.category() == kernel::KernelErrorCategory::InvalidOwnership);
    }
    TEST_ASSERT(threw_rec);
}

void test_mutex_waiting_thread_wakeup() {
    kernel::GuestMutex mutex;
    TEST_ASSERT(mutex.lock(1));
    TEST_ASSERT(!mutex.lock(2)); // queued
    TEST_ASSERT(!mutex.lock(3)); // queued

    // Thread 1 unlocks -> Thread 2 receives ownership
    const auto woken = mutex.unlock(1);
    TEST_ASSERT(woken.has_value());
    TEST_ASSERT(woken.value() == 2);
    TEST_ASSERT(mutex.is_locked());
    TEST_ASSERT(mutex.owner() == 2);
    TEST_ASSERT(mutex.waiting_count() == 1);

    // Thread 2 unlocks -> Thread 3 receives ownership
    const auto woken2 = mutex.unlock(2);
    TEST_ASSERT(woken2.has_value());
    TEST_ASSERT(woken2.value() == 3);
    TEST_ASSERT(mutex.owner() == 3);

    // Thread 3 unlocks -> Mutex becomes free
    const auto woken3 = mutex.unlock(3);
    TEST_ASSERT(!woken3.has_value());
    TEST_ASSERT(!mutex.is_locked());
    TEST_ASSERT(mutex.owner() == 0);
}

void test_mutex_waiting_thread_termination() {
    kernel::GuestMutex mutex;
    TEST_ASSERT(mutex.lock(1));
    TEST_ASSERT(!mutex.lock(2)); // queued
    TEST_ASSERT(!mutex.lock(3)); // queued

    // Thread 2 is terminated while waiting
    // Explicitly remove waiter
    mutex.remove_waiter(2);
    TEST_ASSERT(mutex.waiting_count() == 1);

    // When Thread 1 unlocks, Thread 3 receives ownership, skipping Thread 2
    const auto woken = mutex.unlock(1);
    TEST_ASSERT(woken.has_value());
    TEST_ASSERT(woken.value() == 3);
    TEST_ASSERT(mutex.owner() == 3);

    // Also test liveness predicate filtering dead threads
    kernel::GuestMutex mutex2;
    TEST_ASSERT(mutex2.lock(1));
    TEST_ASSERT(!mutex2.lock(2)); // queued
    TEST_ASSERT(!mutex2.lock(3)); // queued
    // Thread 2 dead per predicate
    auto is_alive = [](kernel::ThreadId tid) { return tid != 2; };
    const auto woken2 = mutex2.unlock(1, is_alive);
    TEST_ASSERT(woken2.has_value());
    TEST_ASSERT(woken2.value() == 3);
    TEST_ASSERT(mutex2.owner() == 3);
}

void test_mutex_owner_thread_termination() {
    kernel::GuestMutex mutex;
    TEST_ASSERT(mutex.lock(1));
    TEST_ASSERT(!mutex.lock(2));
    TEST_ASSERT(!mutex.lock(3));

    // Owner Thread 1 terminates unexpectedly
    const auto new_owner = mutex.handle_owner_terminated(1);
    TEST_ASSERT(new_owner.has_value());
    TEST_ASSERT(new_owner.value() == 2);
    TEST_ASSERT(mutex.is_locked());
    TEST_ASSERT(mutex.owner() == 2);

    // Now Thread 2 terminates with no live waiters
    auto is_alive = [](kernel::ThreadId) { return false; }; // no live waiters
    const auto new_owner2 = mutex.handle_owner_terminated(2, is_alive);
    TEST_ASSERT(!new_owner2.has_value());
    TEST_ASSERT(!mutex.is_locked());
    TEST_ASSERT(mutex.owner() == 0);
}

void test_semaphore_token_consumption() {
    kernel::GuestSemaphore sem(2, 5);
    TEST_ASSERT(sem.count() == 2);

    TEST_ASSERT(sem.wait(1));
    TEST_ASSERT(sem.count() == 1);

    TEST_ASSERT(sem.try_wait(2));
    TEST_ASSERT(sem.count() == 0);

    // Further try_wait fails without blocking
    TEST_ASSERT(!sem.try_wait(3));
    TEST_ASSERT(sem.count() == 0);
    TEST_ASSERT(sem.waiting_count() == 0);
}

void test_semaphore_exhaustion() {
    kernel::GuestSemaphore sem(1, 5);
    TEST_ASSERT(sem.wait(1)); // acquires token

    // Next wait blocks
    TEST_ASSERT(!sem.wait(2));
    TEST_ASSERT(sem.waiting_count() == 1);

    TEST_ASSERT(!sem.wait(3));
    TEST_ASSERT(sem.waiting_count() == 2);
}

void test_semaphore_wakeup_no_lost_wakeups() {
    kernel::GuestSemaphore sem(0, 5);

    // Threads 1 and 2 wait on empty semaphore
    TEST_ASSERT(!sem.wait(1));
    TEST_ASSERT(!sem.wait(2));
    TEST_ASSERT(sem.waiting_count() == 2);

    // Post 2 tokens -> both waiting threads woken in FIFO order
    const auto woken = sem.post(2);
    TEST_ASSERT(woken.size() == 2);
    TEST_ASSERT(woken[0] == 1);
    TEST_ASSERT(woken[1] == 2);
    TEST_ASSERT(sem.waiting_count() == 0);
    TEST_ASSERT(sem.count() == 0);

    // Post extra token when no threads waiting
    const auto woken2 = sem.post(1);
    TEST_ASSERT(woken2.empty());
    TEST_ASSERT(sem.count() == 1);
}

void test_semaphore_terminated_waiter() {
    kernel::GuestSemaphore sem(0, 5);
    TEST_ASSERT(!sem.wait(1));
    TEST_ASSERT(!sem.wait(2));
    TEST_ASSERT(!sem.wait(3));
    TEST_ASSERT(sem.waiting_count() == 3);

    // Thread 2 terminated -> filter via liveness check
    auto is_alive = [](kernel::ThreadId tid) { return tid != 2; };
    const auto woken = sem.post(2, is_alive);
    TEST_ASSERT(woken.size() == 2);
    TEST_ASSERT(woken[0] == 1);
    TEST_ASSERT(woken[1] == 3); // TID 2 skipped, TID 3 woken
    TEST_ASSERT(sem.waiting_count() == 0);
    TEST_ASSERT(sem.count() == 0);
}

void test_semaphore_max_count_and_transactional_post() {
    kernel::GuestSemaphore sem(3, 5);
    TEST_ASSERT(sem.count() == 3);

    // Attempting to post 3 tokens would reach 6 > 5
    bool threw = false;
    try {
        sem.post(3);
    } catch (const kernel::KernelException& e) {
        threw = (e.category() == kernel::KernelErrorCategory::ResourceExhaustion);
    }
    TEST_ASSERT(threw);

    // Transactional guarantee: count remains unchanged at 3!
    TEST_ASSERT(sem.count() == 3);

    // Post exactly to maximum
    const auto woken = sem.post(2);
    TEST_ASSERT(woken.empty());
    TEST_ASSERT(sem.count() == 5);

    // Another post fails without exceeding max_count
    bool threw_overflow = false;
    try {
        sem.post(1);
    } catch (const kernel::KernelException& e) {
        threw_overflow = (e.category() == kernel::KernelErrorCategory::ResourceExhaustion);
    }
    TEST_ASSERT(threw_overflow);
    TEST_ASSERT(sem.count() == 5);
}

void test_kernel_sync_thread_termination_lifecycle() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("sync_proc");

    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t1");
    auto t2 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t2");
    auto t3 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t3");

    kernel.scheduler().add_thread(t1);
    kernel.scheduler().add_thread(t2);
    kernel.scheduler().add_thread(t3);

    kernel::GuestMutex mutex;
    kernel::GuestSemaphore sem(0, 5);

    // 1. T1 acquires mutex
    TEST_ASSERT(kernel.mutex_lock(mutex, t1->tid()));
    TEST_ASSERT(mutex.is_locked());
    TEST_ASSERT(mutex.owner() == t1->tid());

    // 2. T2 attempts lock -> blocks in mutex wait queue
    TEST_ASSERT(!kernel.mutex_lock(mutex, t2->tid()));
    TEST_ASSERT(t2->is_blocked());
    TEST_ASSERT(mutex.waiting_count() == 1);

    // 3. T3 attempts wait on empty semaphore -> blocks in semaphore wait queue
    TEST_ASSERT(!kernel.semaphore_wait(sem, t3->tid()));
    TEST_ASSERT(t3->is_blocked());
    TEST_ASSERT(sem.waiting_count() == 1);

    // 4. Terminate waiting thread T3 through Kernel API
    kernel.terminate_thread(t3->tid(), 0);
    TEST_ASSERT(t3->is_terminated());
    // T3 must be removed from semaphore wait queue automatically without manual helper invocation!
    TEST_ASSERT(sem.waiting_count() == 0);

    // 5. Terminate mutex owner T1 through Kernel API
    kernel.terminate_thread(t1->tid(), 0);
    TEST_ASSERT(t1->is_terminated());

    // Invariant: Mutex ownership must be transferred to the first live waiter in FIFO order (T2)
    // No terminated thread can retain ownership!
    TEST_ASSERT(mutex.is_locked());
    TEST_ASSERT(mutex.owner() == t2->tid());
    TEST_ASSERT(mutex.waiting_count() == 0);
    // T2 was woken and re-added to ready queue by kernel
    TEST_ASSERT(t2->state() == kernel::ThreadState::Ready);
    TEST_ASSERT(kernel.scheduler().ready_count() == 1);

    // 6. Terminate T2 (current owner) through Kernel API with no remaining waiters
    kernel.terminate_thread(t2->tid(), 0);
    TEST_ASSERT(t2->is_terminated());
    TEST_ASSERT(!mutex.is_locked());
    TEST_ASSERT(mutex.owner() == 0);
}

void test_semaphore_invalid_max_count() {
    bool threw = false;
    try {
        kernel::GuestSemaphore sem(0, 0);
    } catch (const kernel::KernelException& e) {
        threw = (e.category() == kernel::KernelErrorCategory::InvalidArgument);
    }
    TEST_ASSERT(threw);
}

void test_semaphore_post_overflow_protection() {
    kernel::GuestSemaphore sem(1, 10);
    bool threw = false;
    try {
        sem.post(std::numeric_limits<std::size_t>::max());
    } catch (const kernel::KernelException& e) {
        threw = (e.category() == kernel::KernelErrorCategory::ResourceExhaustion);
    }
    TEST_ASSERT(threw);
    TEST_ASSERT(sem.count() == 1);
}

void test_sync_terminated_thread_rejection() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("term_sync_proc");
    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024);
    kernel.scheduler().add_thread(t1);

    kernel::GuestMutex mutex;
    kernel::GuestSemaphore sem(1, 5);

    kernel.terminate_thread(t1->tid(), 0);
    TEST_ASSERT(t1->is_terminated());

    // Terminated thread cannot acquire mutex
    bool threw_mutex = false;
    try {
        kernel.mutex_lock(mutex, t1->tid());
    } catch (const kernel::KernelException& e) {
        threw_mutex = (e.category() == kernel::KernelErrorCategory::InvalidStateTransition);
    }
    TEST_ASSERT(threw_mutex);

    // Terminated thread cannot wait on semaphore
    bool threw_sem = false;
    try {
        kernel.semaphore_wait(sem, t1->tid());
    } catch (const kernel::KernelException& e) {
        threw_sem = (e.category() == kernel::KernelErrorCategory::InvalidStateTransition);
    }
    TEST_ASSERT(threw_sem);
}

void test_sync_non_runnable_thread_rejection() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("blocked_sync_proc");
    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024);
    auto t2 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024);
    kernel.scheduler().add_thread(t1);
    kernel.scheduler().add_thread(t2);

    kernel::GuestMutex m1;
    kernel::GuestMutex m2;

    // T1 acquires m1, T2 contends on m1 -> T2 blocked
    kernel.mutex_lock(m1, t1->tid());
    kernel.mutex_lock(m1, t2->tid());
    TEST_ASSERT(t2->is_blocked());

    // Blocked thread T2 attempting to acquire m2 while already blocked must be rejected
    bool threw = false;
    try {
        kernel.mutex_lock(m2, t2->tid());
    } catch (const kernel::KernelException& e) {
        threw = (e.category() == kernel::KernelErrorCategory::InvalidStateTransition);
    }
    TEST_ASSERT(threw);
}

} // namespace

void run_kernel_sync_tests() {
    test_mutex_lock_unlock();
    test_mutex_contention();
    test_mutex_invalid_ownership();
    test_mutex_waiting_thread_wakeup();
    test_mutex_waiting_thread_termination();
    test_mutex_owner_thread_termination();
    test_semaphore_token_consumption();
    test_semaphore_exhaustion();
    test_semaphore_wakeup_no_lost_wakeups();
    test_semaphore_terminated_waiter();
    test_semaphore_max_count_and_transactional_post();
    test_kernel_sync_thread_termination_lifecycle();

    // M0.6 Hardening tests
    test_semaphore_invalid_max_count();
    test_semaphore_post_overflow_protection();
    test_sync_terminated_thread_rejection();
    test_sync_non_runnable_thread_rejection();
}

} // namespace nexora
