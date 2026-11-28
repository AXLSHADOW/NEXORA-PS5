#pragma once

#include "cpu/cpu.hpp"
#include "kernel/kernel_error.hpp"
#include "kernel/process.hpp"
#include "kernel/scheduler.hpp"
#include "kernel/sync.hpp"
#include "kernel/thread.hpp"
#include "loader/elf64_loader.hpp"
#include "memory/memory.hpp"
#include <filesystem>
#include <memory>
#include <set>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace nexora::kernel {

class Kernel {
public:
    Kernel();
    ~Kernel();

    Kernel(const Kernel&) = delete;
    Kernel& operator=(const Kernel&) = delete;

    [[nodiscard]] ProcessId allocate_pid() noexcept { return next_pid_++; }
    [[nodiscard]] ThreadId allocate_tid() noexcept;
    void recycle_tid(ThreadId tid) noexcept;

    // Process and thread lifecycle
    std::shared_ptr<Process> create_process(std::string_view name = "", std::size_t memory_size = 64 * 1024 * 1024);
    void terminate_process(ProcessId pid, int exit_code = 0);
    void terminate_thread(ThreadId tid, int exit_code = 0);

    [[nodiscard]] std::shared_ptr<Process> find_process(ProcessId pid) const;
    [[nodiscard]] std::shared_ptr<Thread> find_thread(ThreadId tid) const;
    [[nodiscard]] bool owns_process(ProcessId pid) const noexcept;
    [[nodiscard]] std::size_t process_count() const noexcept { return processes_.size(); }

    // Scheduler & CPU accessors
    [[nodiscard]] Scheduler& scheduler() noexcept { return scheduler_; }
    [[nodiscard]] const Scheduler& scheduler() const noexcept { return scheduler_; }

    [[nodiscard]] Cpu& cpu() noexcept { return cpu_; }
    [[nodiscard]] const Cpu& cpu() const noexcept { return cpu_; }

    // Load an ELF executable binary, establish process and main thread, and enqueue in scheduler
    std::shared_ptr<Process> load_executable(
        const std::filesystem::path& elf_path,
        std::size_t memory_size = 64 * 1024 * 1024);

    // Synchronization operations tied to scheduler
    bool mutex_lock(GuestMutex& mutex, ThreadId tid);
    void mutex_unlock(GuestMutex& mutex, ThreadId tid);

    bool semaphore_wait(GuestSemaphore& sem, ThreadId tid);
    void semaphore_post(GuestSemaphore& sem, std::size_t count = 1);

    void register_mutex(GuestMutex& mutex);
    void unregister_mutex(GuestMutex& mutex);
    void register_semaphore(GuestSemaphore& sem);
    void unregister_semaphore(GuestSemaphore& sem);

    void cleanup_thread_sync(ThreadId tid);

    // Run scheduler steps
    bool step();
    std::uint64_t run(std::uint64_t max_total_steps = 100'000);

    void shutdown();

private:
    void on_thread_exited(ThreadId tid, int exit_code);

    Cpu cpu_;
    Scheduler scheduler_;

    ProcessId next_pid_{1};
    ThreadId next_tid_{1};
    std::set<ThreadId> free_tids_;
    std::unordered_map<ProcessId, std::shared_ptr<Process>> processes_;

    std::vector<GuestMutex*> tracked_mutexes_;
    std::vector<GuestSemaphore*> tracked_semaphores_;
};

} // namespace nexora::kernel
