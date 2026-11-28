#include "kernel/sync.hpp"
#include <algorithm>
#include <sstream>

namespace nexora::kernel {

bool GuestMutex::lock(ThreadId tid) {
    if (tid == 0) {
        throw KernelException(KernelErrorCategory::InvalidArgument, "Cannot lock mutex with invalid TID=0");
    }

    if (!is_locked_) {
        is_locked_ = true;
        owner_ = tid;
        return true;
    }

    if (owner_ == tid) {
        throw KernelException(KernelErrorCategory::InvalidOwnership, "Recursive mutex lock rejected for TID=" + std::to_string(tid));
    }

    // Check if already in wait queue
    if (std::find(wait_queue_.begin(), wait_queue_.end(), tid) == wait_queue_.end()) {
        wait_queue_.push_back(tid);
    }
    return false;
}

bool GuestMutex::try_lock(ThreadId tid) {
    if (tid == 0) {
        throw KernelException(KernelErrorCategory::InvalidArgument, "Cannot try_lock mutex with invalid TID=0");
    }

    if (!is_locked_) {
        is_locked_ = true;
        owner_ = tid;
        return true;
    }
    return false;
}

std::optional<ThreadId> GuestMutex::unlock(ThreadId tid, const ThreadLivenessCheck& is_alive) {
    if (tid == 0 || !is_locked_ || owner_ != tid) {
        std::ostringstream ss;
        ss << "Thread TID=" << tid << " cannot unlock mutex (current owner=" << owner_ << ")";
        throw KernelException(KernelErrorCategory::InvalidOwnership, ss.str());
    }

    while (!wait_queue_.empty()) {
        const auto next_owner = wait_queue_.front();
        wait_queue_.pop_front();
        if (is_alive && !is_alive(next_owner)) {
            continue;
        }
        owner_ = next_owner;
        // is_locked_ remains true
        return next_owner;
    }

    is_locked_ = false;
    owner_ = 0;
    return std::nullopt;
}

bool GuestMutex::has_waiter(ThreadId tid) const noexcept {
    return std::find(wait_queue_.begin(), wait_queue_.end(), tid) != wait_queue_.end();
}

void GuestMutex::remove_waiter(ThreadId tid) {
    auto it = std::remove(wait_queue_.begin(), wait_queue_.end(), tid);
    wait_queue_.erase(it, wait_queue_.end());
}

std::optional<ThreadId> GuestMutex::handle_owner_terminated(ThreadId tid, const ThreadLivenessCheck& is_alive) {
    if (!is_locked_ || owner_ != tid) {
        return std::nullopt;
    }

    while (!wait_queue_.empty()) {
        const auto next_owner = wait_queue_.front();
        wait_queue_.pop_front();
        if (is_alive && !is_alive(next_owner)) {
            continue;
        }
        owner_ = next_owner;
        return next_owner;
    }

    is_locked_ = false;
    owner_ = 0;
    return std::nullopt;
}

GuestSemaphore::GuestSemaphore(std::size_t initial_count, std::size_t max_count)
    : count_(initial_count), max_count_(max_count) {
    if (max_count == 0) {
        throw KernelException(KernelErrorCategory::InvalidArgument, "Semaphore max_count cannot be 0");
    }
    if (count_ > max_count_) {
        throw KernelException(KernelErrorCategory::InvalidArgument, "Initial semaphore count exceeds max_count");
    }
}

bool GuestSemaphore::wait(ThreadId tid) {
    if (tid == 0) {
        throw KernelException(KernelErrorCategory::InvalidArgument, "Cannot wait on semaphore with invalid TID=0");
    }

    if (count_ > 0) {
        --count_;
        return true;
    }

    if (std::find(wait_queue_.begin(), wait_queue_.end(), tid) == wait_queue_.end()) {
        wait_queue_.push_back(tid);
    }
    return false;
}

bool GuestSemaphore::try_wait(ThreadId tid) {
    if (tid == 0) {
        throw KernelException(KernelErrorCategory::InvalidArgument, "Cannot try_wait on semaphore with invalid TID=0");
    }

    if (count_ > 0) {
        --count_;
        return true;
    }
    return false;
}

std::vector<ThreadId> GuestSemaphore::post(std::size_t release_count, const ThreadLivenessCheck& is_alive) {
    if (release_count == 0) return {};

    // 1. Filter out dead waiters so they never consume posted tokens
    if (is_alive) {
        auto it = std::remove_if(wait_queue_.begin(), wait_queue_.end(),
                                 [&](ThreadId tid) { return !is_alive(tid); });
        wait_queue_.erase(it, wait_queue_.end());
    }

    // 2. Transactional validation before mutating any state (overflow-safe)
    const auto waiters_to_wake = std::min(release_count, wait_queue_.size());
    const auto tokens_to_add = release_count - waiters_to_wake;
    if (tokens_to_add > max_count_ - count_) {
        throw KernelException(KernelErrorCategory::ResourceExhaustion, "Semaphore count exceeds max_count");
    }

    // 3. Mutate queues and counts
    std::vector<ThreadId> woken_threads;
    woken_threads.reserve(waiters_to_wake);
    for (std::size_t i = 0; i < waiters_to_wake; ++i) {
        woken_threads.push_back(wait_queue_.front());
        wait_queue_.pop_front();
    }
    count_ += tokens_to_add;
    return woken_threads;
}

bool GuestSemaphore::has_waiter(ThreadId tid) const noexcept {
    return std::find(wait_queue_.begin(), wait_queue_.end(), tid) != wait_queue_.end();
}

void GuestSemaphore::remove_waiter(ThreadId tid) {
    auto it = std::remove(wait_queue_.begin(), wait_queue_.end(), tid);
    wait_queue_.erase(it, wait_queue_.end());
}

} // namespace nexora::kernel
