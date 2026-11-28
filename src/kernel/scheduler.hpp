#pragma once

#include "cpu/cpu.hpp"
#include "kernel/kernel_error.hpp"
#include "kernel/thread.hpp"
#include "memory/memory.hpp"
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>

namespace nexora::kernel {

class Scheduler {
public:
    explicit Scheduler(Cpu& cpu, std::uint64_t default_quantum = 100'000);

    [[nodiscard]] std::size_t ready_count() const noexcept { return ready_queue_.size(); }
    [[nodiscard]] std::shared_ptr<Thread> current_thread() const noexcept { return current_thread_; }

    [[nodiscard]] std::uint64_t quantum() const noexcept { return quantum_instructions_; }
    void set_quantum(std::uint64_t quantum) noexcept { quantum_instructions_ = quantum; }

    using ThreadExitHandler = std::function<void(ThreadId, int)>;
    using ThreadLookupHandler = std::function<std::shared_ptr<Thread>(ThreadId)>;

    void set_thread_exit_handler(ThreadExitHandler handler) noexcept { exit_handler_ = std::move(handler); }
    void set_thread_lookup(ThreadLookupHandler lookup) noexcept { thread_lookup_ = std::move(lookup); }

    // Enqueue thread for execution. If thread is Created, transitions it to Ready.
    void add_thread(std::shared_ptr<Thread> thread);

    // Yield quantum.
    // - Current Running thread: transitions to Ready, moved to back of ready queue.
    // - Non-current Ready thread in queue: rotated to back of ready queue (preserving its runnable state).
    // - Blocked, Terminated, or Unknown thread: documented no-op.
    void yield(ThreadId tid);

    // Transition a thread to Blocked.
    // - Current Running thread: transitions to Blocked, current_thread_ unset.
    // - Non-current Ready thread: removed from ready queue, transitions to Blocked.
    // - Already Blocked: no-op.
    // - Terminated: throws InvalidStateTransition.
    void block(ThreadId tid, const std::function<std::shared_ptr<Thread>(ThreadId)>& thread_lookup = nullptr);

    // Transition a Blocked thread to Ready and re-enqueue in ready queue (at most once).
    // Rejects Terminated threads.
    void wake(std::shared_ptr<Thread> thread);

    // Suspend a thread (removes from ready queue if Ready, or unsets current if Running)
    void suspend(ThreadId tid);

    // Resume a suspended thread back to Ready and re-enqueue in ready queue
    void resume(ThreadId tid);
    void resume(std::shared_ptr<Thread> thread);

    // Terminate a thread and remove it from scheduling
    void terminate(ThreadId tid, int exit_code = 0);

    // Executes one instruction quantum for the front ready thread.
    // mem_lookup: function providing the thread's process GuestMemory instance.
    bool step(const std::function<GuestMemory*(ProcessId)>& mem_lookup);

    // Run scheduler loop until all threads terminate or max_steps reached
    std::uint64_t run(const std::function<GuestMemory*(ProcessId)>& mem_lookup, std::uint64_t max_total_steps = 100'000);

    void shutdown();

private:
    void remove_from_ready_queue(ThreadId tid);

    Cpu& cpu_;
    std::uint64_t quantum_instructions_{100'000};
    std::deque<std::shared_ptr<Thread>> ready_queue_;
    std::shared_ptr<Thread> current_thread_{nullptr};

    ThreadExitHandler exit_handler_{nullptr};
    ThreadLookupHandler thread_lookup_{nullptr};
    bool terminating_{false};
};

} // namespace nexora::kernel
