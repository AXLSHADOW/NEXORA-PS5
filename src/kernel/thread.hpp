#pragma once

#include "cpu/registers.hpp"
#include "kernel/kernel_error.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace nexora::kernel {

using ThreadId = std::uint64_t;
using ProcessId = std::uint64_t;

enum class ThreadState : std::uint8_t {
    Created,
    Ready,
    Running,
    Blocked,
    Suspended,
    Terminated
};

[[nodiscard]] inline std::string_view thread_state_name(ThreadState state) noexcept {
    switch (state) {
        case ThreadState::Created:    return "Created";
        case ThreadState::Ready:      return "Ready";
        case ThreadState::Running:    return "Running";
        case ThreadState::Blocked:    return "Blocked";
        case ThreadState::Suspended:  return "Suspended";
        case ThreadState::Terminated: return "Terminated";
    }
    return "Unknown";
}

class Thread {
public:
    Thread(ThreadId tid, ProcessId pid, std::string_view name = "");

    [[nodiscard]] ThreadId tid() const noexcept { return tid_; }
    [[nodiscard]] ProcessId pid() const noexcept { return pid_; }
    [[nodiscard]] std::string_view name() const noexcept { return name_; }

    [[nodiscard]] ThreadState state() const noexcept { return state_; }
    void transition_to(ThreadState new_state);

    [[nodiscard]] CpuState& context() noexcept { return context_; }
    [[nodiscard]] const CpuState& context() const noexcept { return context_; }
    void set_context(const CpuState& ctx) noexcept { context_ = ctx; }

    [[nodiscard]] std::uint64_t fs_base() const noexcept { return context_.fs_base; }
    void set_fs_base(std::uint64_t val) noexcept { context_.fs_base = val; }

    [[nodiscard]] std::uint64_t gs_base() const noexcept { return context_.gs_base; }
    void set_gs_base(std::uint64_t val) noexcept { context_.gs_base = val; }

    [[nodiscard]] std::uint64_t stack_base() const noexcept { return stack_base_; }
    [[nodiscard]] std::size_t stack_size() const noexcept { return stack_size_; }
    [[nodiscard]] std::uint64_t guard_address() const noexcept { return guard_address_; }
    [[nodiscard]] std::uint64_t initial_rsp() const noexcept { return initial_rsp_; }

    void set_stack_info(std::uint64_t base, std::size_t size, std::uint64_t guard, std::uint64_t rsp) noexcept {
        stack_base_ = base;
        stack_size_ = size;
        guard_address_ = guard;
        initial_rsp_ = rsp;
        context_.write_gpr64(4 /* RSP */, rsp);
    }

    [[nodiscard]] std::uint64_t instructions_executed() const noexcept { return instructions_executed_; }
    void add_instructions(std::uint64_t count) noexcept { instructions_executed_ += count; }

    [[nodiscard]] int exit_code() const noexcept { return exit_code_; }
    void set_exit_code(int code) noexcept { exit_code_ = code; }

    [[nodiscard]] int priority() const noexcept { return priority_; }
    void set_priority(int prio) noexcept { priority_ = prio; }

    [[nodiscard]] bool is_runnable() const noexcept {
        return state_ == ThreadState::Ready || state_ == ThreadState::Running;
    }
    [[nodiscard]] bool is_terminated() const noexcept { return state_ == ThreadState::Terminated; }
    [[nodiscard]] bool is_blocked() const noexcept { return state_ == ThreadState::Blocked; }
    [[nodiscard]] bool is_suspended() const noexcept { return state_ == ThreadState::Suspended; }

    [[nodiscard]] const std::string& last_error() const noexcept { return last_error_; }
    void set_last_error(std::string_view err) { last_error_ = err; }

private:
    ThreadId tid_{0};
    ProcessId pid_{0};
    std::string name_;
    ThreadState state_{ThreadState::Created};
    CpuState context_{};
    std::string last_error_;

    std::uint64_t stack_base_{0};
    std::size_t stack_size_{0};
    std::uint64_t guard_address_{0};
    std::uint64_t initial_rsp_{0};

    std::uint64_t instructions_executed_{0};
    int exit_code_{0};
    int priority_{0};
};

} // namespace nexora::kernel
