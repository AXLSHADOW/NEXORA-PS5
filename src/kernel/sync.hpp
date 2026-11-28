#pragma once

#include "kernel/kernel_error.hpp"
#include "kernel/thread.hpp"
#include <cstddef>
#include <deque>
#include <functional>
#include <optional>
#include <vector>

namespace nexora::kernel {

using ThreadLivenessCheck = std::function<bool(ThreadId)>;

class GuestMutex {
public:
    GuestMutex() = default;
    ~GuestMutex() {
        if (on_destroy_) {
            try { on_destroy_(); } catch (...) {}
        }
    }

    void set_destroy_callback(std::function<void()> cb) noexcept { on_destroy_ = std::move(cb); }

    [[nodiscard]] bool is_locked() const noexcept { return is_locked_; }
    [[nodiscard]] ThreadId owner() const noexcept { return owner_; }
    [[nodiscard]] std::size_t waiting_count() const noexcept { return wait_queue_.size(); }
    [[nodiscard]] bool has_waiter(ThreadId tid) const noexcept;

    // Attempt to acquire mutex. Returns true if acquired immediately, false if blocked and enqueued.
    bool lock(ThreadId tid);

    // Non-blocking try-lock. Returns true if acquired, false otherwise without enqueuing.
    bool try_lock(ThreadId tid);

    // Release mutex. Transfers ownership to next valid live waiter if available, or unlocks.
    // An optional liveness checker filters out dead/terminated waiters.
    std::optional<ThreadId> unlock(ThreadId tid, const ThreadLivenessCheck& is_alive = nullptr);

    // Explicitly remove a thread from the wait queue (e.g. upon thread termination)
    void remove_waiter(ThreadId tid);

    // Handle termination of current owner thread. If owner == tid, deterministically transfers
    // ownership to next live waiter or unlocks.
    std::optional<ThreadId> handle_owner_terminated(ThreadId tid, const ThreadLivenessCheck& is_alive = nullptr);

private:
    ThreadId owner_{0};
    bool is_locked_{false};
    std::deque<ThreadId> wait_queue_;
    std::function<void()> on_destroy_{nullptr};
};

class GuestSemaphore {
public:
    explicit GuestSemaphore(std::size_t initial_count, std::size_t max_count = 1024);
    ~GuestSemaphore() {
        if (on_destroy_) {
            try { on_destroy_(); } catch (...) {}
        }
    }

    void set_destroy_callback(std::function<void()> cb) noexcept { on_destroy_ = std::move(cb); }

    [[nodiscard]] std::size_t count() const noexcept { return count_; }
    [[nodiscard]] std::size_t max_count() const noexcept { return max_count_; }
    [[nodiscard]] std::size_t waiting_count() const noexcept { return wait_queue_.size(); }
    [[nodiscard]] bool has_waiter(ThreadId tid) const noexcept;

    // Wait on semaphore. Returns true if token acquired immediately, false if blocked and enqueued.
    bool wait(ThreadId tid);

    // Non-blocking try-wait. Returns true if token acquired, false otherwise without enqueuing.
    bool try_wait(ThreadId tid);

    // Post/release tokens. Wakes waiting threads in FIFO order and/or increases count.
    // Transactional: validates capacity before modifying state.
    // Liveness checker filters out terminated waiters so they do not consume tokens.
    std::vector<ThreadId> post(std::size_t release_count = 1, const ThreadLivenessCheck& is_alive = nullptr);

    // Explicitly remove a thread from the wait queue (e.g. upon thread termination)
    void remove_waiter(ThreadId tid);

private:
    std::size_t count_{0};
    std::size_t max_count_{1024};
    std::deque<ThreadId> wait_queue_;
    std::function<void()> on_destroy_{nullptr};
};

} // namespace nexora::kernel
