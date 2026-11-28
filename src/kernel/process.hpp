#pragma once

#include "kernel/kernel_error.hpp"
#include "kernel/thread.hpp"
#include "memory/memory.hpp"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace nexora::kernel {

enum class ProcessState : std::uint8_t {
    Created,
    Running,
    Terminated
};

[[nodiscard]] inline std::string_view process_state_name(ProcessState state) noexcept {
    switch (state) {
        case ProcessState::Created:    return "Created";
        case ProcessState::Running:    return "Running";
        case ProcessState::Terminated: return "Terminated";
    }
    return "Unknown";
}

class Process {
public:
    Process(ProcessId pid, std::string_view name = "", std::size_t memory_size = 64 * 1024 * 1024);
    ~Process();

    Process(const Process&) = delete;
    Process& operator=(const Process&) = delete;
    Process(Process&&) noexcept = default;
    Process& operator=(Process&&) noexcept = default;

    [[nodiscard]] ProcessId pid() const noexcept { return pid_; }
    [[nodiscard]] std::string_view name() const noexcept { return name_; }
    [[nodiscard]] ProcessState state() const noexcept { return state_; }
    [[nodiscard]] int exit_code() const noexcept { return exit_code_; }

    [[nodiscard]] GuestMemory& memory() noexcept { return *memory_; }
    [[nodiscard]] const GuestMemory& memory() const noexcept { return *memory_; }

    [[nodiscard]] ThreadId main_thread_id() const noexcept { return main_thread_id_; }
    [[nodiscard]] std::shared_ptr<Thread> main_thread() const;

    [[nodiscard]] const std::vector<std::shared_ptr<Thread>>& threads() const noexcept { return threads_; }
    [[nodiscard]] std::shared_ptr<Thread> find_thread(ThreadId tid) const;
    [[nodiscard]] bool owns_thread(ThreadId tid) const noexcept;

    // Reap terminated thread from process tracking
    bool reap_thread(ThreadId tid);

    // Attach existing stack (e.g. from ELF loader) to create the main process thread
    std::shared_ptr<Thread> create_main_thread(
        ThreadId tid,
        std::uint64_t entry_point,
        std::uint64_t initial_rsp,
        std::uint64_t stack_base,
        std::size_t stack_size,
        std::uint64_t guard_address,
        std::string_view name = "main");

    // Dynamically allocate stack and create an additional thread in this process
    std::shared_ptr<Thread> create_thread(
        ThreadId tid,
        std::uint64_t entry_point,
        std::size_t stack_size = 64 * 1024,
        std::string_view name = "");

    // Terminate a thread within this process
    void terminate_thread(ThreadId tid, int exit_code = 0);

    // Terminate entire process and all of its threads
    void terminate(int exit_code = 0);

private:
    struct ThreadStackRegion {
        ThreadId tid;
        std::uint64_t guard_address;
        std::size_t guard_size;
        std::uint64_t stack_base;
        std::size_t stack_size;
    };

    void free_thread_stack(ThreadId tid);

    ProcessId pid_{0};
    std::string name_;
    ProcessState state_{ProcessState::Created};
    int exit_code_{0};
    ThreadId main_thread_id_{0};

    std::unique_ptr<GuestMemory> memory_;
    std::vector<std::shared_ptr<Thread>> threads_;
    std::vector<ThreadStackRegion> dynamically_allocated_stacks_;
};

} // namespace nexora::kernel
