#include "kernel/scheduler.hpp"
#include <algorithm>

namespace nexora::kernel {

Scheduler::Scheduler(Cpu& cpu, std::uint64_t default_quantum)
    : cpu_(cpu), quantum_instructions_(default_quantum) {}

void Scheduler::remove_from_ready_queue(ThreadId tid) {
    auto it = std::remove_if(ready_queue_.begin(), ready_queue_.end(),
                             [tid](const auto& t) { return t->tid() == tid; });
    ready_queue_.erase(it, ready_queue_.end());
}

void Scheduler::add_thread(std::shared_ptr<Thread> thread) {
    if (!thread) {
        throw KernelException(KernelErrorCategory::InvalidArgument, "Cannot add null thread to scheduler");
    }
    if (thread->is_terminated()) {
        throw KernelException(KernelErrorCategory::InvalidStateTransition, "Cannot schedule a Terminated thread");
    }
    if (thread->state() == ThreadState::Blocked) {
        throw KernelException(KernelErrorCategory::InvalidStateTransition, "Cannot add a Blocked thread directly to ready queue; use wake()");
    }
    if (thread->state() == ThreadState::Suspended) {
        throw KernelException(KernelErrorCategory::InvalidStateTransition, "Cannot add a Suspended thread directly to ready queue; use resume()");
    }
    if (thread->state() == ThreadState::Running || current_thread_ == thread) {
        throw KernelException(KernelErrorCategory::InvalidStateTransition, "Cannot add a Running thread to ready queue; use yield()");
    }

    if (thread->state() == ThreadState::Created) {
        thread->transition_to(ThreadState::Ready);
    }

    // Avoid duplicate enqueueing in ready queue
    auto it = std::find_if(ready_queue_.begin(), ready_queue_.end(),
                           [tid = thread->tid()](const auto& t) { return t->tid() == tid; });
    if (it == ready_queue_.end()) {
        ready_queue_.push_back(thread);
    }
}

void Scheduler::yield(ThreadId tid) {
    if (current_thread_ && current_thread_->tid() == tid) {
        current_thread_->transition_to(ThreadState::Ready);
        ready_queue_.push_back(current_thread_);
        current_thread_ = nullptr;
        return;
    }

    // If thread is currently in the ready queue, rotate it to the back (cooperative yield)
    auto it = std::find_if(ready_queue_.begin(), ready_queue_.end(),
                           [tid](const auto& t) { return t->tid() == tid; });
    if (it != ready_queue_.end()) {
        auto thread = *it;
        ready_queue_.erase(it);
        ready_queue_.push_back(thread);
        return;
    }

    // Non-ready or non-queued thread: documented no-op
}

void Scheduler::block(ThreadId tid, const std::function<std::shared_ptr<Thread>(ThreadId)>& thread_lookup) {
    if (current_thread_ && current_thread_->tid() == tid) {
        current_thread_->transition_to(ThreadState::Blocked);
        current_thread_ = nullptr;
        return;
    }

    auto it = std::find_if(ready_queue_.begin(), ready_queue_.end(),
                           [tid](const auto& t) { return t->tid() == tid; });
    if (it != ready_queue_.end()) {
        auto thread = *it;
        ready_queue_.erase(it);
        thread->transition_to(ThreadState::Blocked);
        return;
    }

    // If not in ready queue, check if thread exists via lookup to validate transition
    const auto lookup = thread_lookup ? thread_lookup : thread_lookup_;
    if (lookup) {
        if (auto th = lookup(tid)) {
            if (th->is_terminated()) {
                throw KernelException(KernelErrorCategory::InvalidStateTransition, "Cannot block a Terminated thread");
            }
            if (th->state() == ThreadState::Ready) {
                th->transition_to(ThreadState::Blocked);
            } else if (th->state() == ThreadState::Created) {
                throw KernelException(KernelErrorCategory::InvalidStateTransition, "Cannot block a Created thread before scheduling");
            }
        }
    }
}

void Scheduler::wake(std::shared_ptr<Thread> thread) {
    if (!thread) return;
    if (thread->is_terminated()) {
        throw KernelException(KernelErrorCategory::InvalidStateTransition, "Cannot wake a Terminated thread");
    }
    if (thread->state() != ThreadState::Blocked) {
        return; // Only Blocked threads can be awakened
    }

    thread->transition_to(ThreadState::Ready);
    auto it = std::find_if(ready_queue_.begin(), ready_queue_.end(),
                           [tid = thread->tid()](const auto& t) { return t->tid() == tid; });
    if (it == ready_queue_.end()) {
        ready_queue_.push_back(thread);
    }
}

void Scheduler::suspend(ThreadId tid) {
    if (current_thread_ && current_thread_->tid() == tid) {
        current_thread_->transition_to(ThreadState::Suspended);
        current_thread_ = nullptr;
        return;
    }

    auto it = std::find_if(ready_queue_.begin(), ready_queue_.end(),
                           [tid](const auto& t) { return t->tid() == tid; });
    if (it != ready_queue_.end()) {
        auto thread = *it;
        ready_queue_.erase(it);
        thread->transition_to(ThreadState::Suspended);
        return;
    }

    const auto lookup = thread_lookup_;
    if (lookup) {
        if (auto th = lookup(tid)) {
            if (th->is_terminated()) {
                throw KernelException(KernelErrorCategory::InvalidStateTransition, "Cannot suspend a Terminated thread");
            }
            if (th->state() == ThreadState::Created) {
                throw KernelException(KernelErrorCategory::InvalidStateTransition, "Cannot suspend a Created thread");
            }
            if (th->state() == ThreadState::Blocked || th->state() == ThreadState::Ready) {
                th->transition_to(ThreadState::Suspended);
            }
        }
    }
}

void Scheduler::resume(std::shared_ptr<Thread> thread) {
    if (!thread) return;
    if (thread->is_terminated()) {
        throw KernelException(KernelErrorCategory::InvalidStateTransition, "Cannot resume a Terminated thread");
    }
    if (thread->state() != ThreadState::Suspended) {
        return;
    }

    thread->transition_to(ThreadState::Ready);
    auto it = std::find_if(ready_queue_.begin(), ready_queue_.end(),
                           [tid = thread->tid()](const auto& t) { return t->tid() == tid; });
    if (it == ready_queue_.end()) {
        ready_queue_.push_back(thread);
    }
}

void Scheduler::resume(ThreadId tid) {
    std::shared_ptr<Thread> thread = nullptr;
    if (thread_lookup_) {
        thread = thread_lookup_(tid);
    }
    if (thread) {
        resume(thread);
    }
}

void Scheduler::terminate(ThreadId tid, int exit_code) {
    if (terminating_) return;
    terminating_ = true;

    if (current_thread_ && current_thread_->tid() == tid) {
        current_thread_->set_exit_code(exit_code);
        current_thread_->transition_to(ThreadState::Terminated);
        current_thread_ = nullptr;
    }
    for (auto& t : ready_queue_) {
        if (t->tid() == tid) {
            t->set_exit_code(exit_code);
            if (!t->is_terminated()) {
                t->transition_to(ThreadState::Terminated);
            }
        }
    }
    remove_from_ready_queue(tid);

    if (thread_lookup_) {
        if (auto th = thread_lookup_(tid)) {
            th->set_exit_code(exit_code);
            if (!th->is_terminated()) {
                th->transition_to(ThreadState::Terminated);
            }
        }
    }
    terminating_ = false;
}

bool Scheduler::step(const std::function<GuestMemory*(ProcessId)>& mem_lookup) {
    std::shared_ptr<Thread> thread = nullptr;

    // Pop the next runnable thread, purging dead or invalid threads from the front
    while (!ready_queue_.empty()) {
        thread = ready_queue_.front();
        ready_queue_.pop_front();

        if (thread && !thread->is_terminated() && !thread->is_blocked() && !thread->is_suspended()) {
            break;
        }
        thread = nullptr;
    }

    if (!thread) {
        return false;
    }

    auto* proc_mem = mem_lookup(thread->pid());
    if (!proc_mem) {
        thread->set_exit_code(1);
        thread->set_last_error("Process memory lookup failed");
        thread->transition_to(ThreadState::Terminated);
        cpu_.unbind_memory();
        if (exit_handler_) {
            exit_handler_(thread->tid(), 1);
        }
        return !ready_queue_.empty();
    }

    // 1. Context Switch: Bind memory and load thread CPU state
    cpu_.bind_memory(*proc_mem);
    cpu_.load_context(thread->context());

    // 2. Set Running state
    thread->transition_to(ThreadState::Running);
    current_thread_ = thread;

    // 3. Execute instruction quantum
    const auto exec_res = cpu_.execute(quantum_instructions_);

    // 4. Context Switch: Save CPU state back to thread
    cpu_.save_context(thread->context());
    thread->add_instructions(exec_res.instructions_executed);

    // 5. Evaluate execution result
    if (exec_res.status == CpuStatus::Halted) {
        thread->set_exit_code(0);
        thread->transition_to(ThreadState::Terminated);
        current_thread_ = nullptr;
        if (exit_handler_) {
            exit_handler_(thread->tid(), 0);
        }
    } else if (exec_res.status == CpuStatus::Faulted) {
        thread->set_exit_code(1);
        thread->set_last_error(exec_res.fault_message);
        thread->transition_to(ThreadState::Terminated);
        current_thread_ = nullptr;
        if (exit_handler_) {
            exit_handler_(thread->tid(), 1);
        }
    } else {
        // Budget exhausted: re-queue if still running
        if (thread->state() == ThreadState::Running) {
            thread->transition_to(ThreadState::Ready);
            ready_queue_.push_back(thread);
        }
        current_thread_ = nullptr;
    }

    return true;
}

std::uint64_t Scheduler::run(const std::function<GuestMemory*(ProcessId)>& mem_lookup, std::uint64_t max_total_steps) {
    std::uint64_t steps = 0;
    while (!ready_queue_.empty() && steps < max_total_steps) {
        if (!step(mem_lookup)) {
            break;
        }
        ++steps;
    }
    return steps;
}

void Scheduler::shutdown() {
    ready_queue_.clear();
    current_thread_ = nullptr;
    cpu_.unbind_memory();
}

} // namespace nexora::kernel
