#include "kernel/process.hpp"
#include "memory/page.hpp"
#include <algorithm>
#include <sstream>

namespace nexora::kernel {

Process::Process(ProcessId pid, std::string_view name, std::size_t memory_size)
    : pid_(pid), name_(name), memory_(std::make_unique<GuestMemory>(memory_size)) {
    if (pid == 0) {
        throw KernelException(KernelErrorCategory::InvalidArgument, "ProcessId cannot be 0");
    }
    memory_->reset();
}

Process::~Process() {
    terminate(0);
}

std::shared_ptr<Thread> Process::main_thread() const {
    if (main_thread_id_ == 0) return nullptr;
    return find_thread(main_thread_id_);
}

std::shared_ptr<Thread> Process::find_thread(ThreadId tid) const {
    for (const auto& t : threads_) {
        if (t->tid() == tid) return t;
    }
    return nullptr;
}

bool Process::owns_thread(ThreadId tid) const noexcept {
    return find_thread(tid) != nullptr;
}

bool Process::reap_thread(ThreadId tid) {
    auto it = std::find_if(threads_.begin(), threads_.end(),
                           [tid](const auto& t) { return t->tid() == tid; });
    if (it != threads_.end()) {
        if (!(*it)->is_terminated()) {
            return false;
        }
        free_thread_stack(tid);
        threads_.erase(it);
        return true;
    }
    return false;
}

std::shared_ptr<Thread> Process::create_main_thread(
    ThreadId tid,
    std::uint64_t entry_point,
    std::uint64_t initial_rsp,
    std::uint64_t stack_base,
    std::size_t stack_size,
    std::uint64_t guard_address,
    std::string_view name) {

    if (tid == 0) {
        throw KernelException(KernelErrorCategory::InvalidArgument, "ThreadId cannot be 0");
    }
    if (state_ == ProcessState::Terminated) {
        throw KernelException(KernelErrorCategory::InvalidStateTransition, "Cannot create thread in Terminated process");
    }
    if (main_thread_id_ != 0) {
        throw KernelException(KernelErrorCategory::InvalidStateTransition, "Process already has a main thread");
    }
    if (find_thread(tid) != nullptr) {
        throw KernelException(KernelErrorCategory::InvalidArgument, "Thread ID collision: TID=" + std::to_string(tid) + " already exists");
    }
    if (!GuestVirtualAddress(entry_point).is_canonical()) {
        throw KernelException(KernelErrorCategory::InvalidArgument, "Entry point is non-canonical");
    }
    if (initial_rsp == 0 || !GuestVirtualAddress(initial_rsp - 1).is_canonical()) {
        throw KernelException(KernelErrorCategory::InvalidArgument, "Initial RSP is non-canonical");
    }
    if (!GuestVirtualAddress(stack_base).is_canonical()) {
        throw KernelException(KernelErrorCategory::InvalidArgument, "Stack base is non-canonical");
    }
    if (!GuestVirtualAddress(guard_address).is_canonical()) {
        throw KernelException(KernelErrorCategory::InvalidArgument, "Guard address is non-canonical");
    }
    if (!is_page_aligned(stack_size) || stack_size == 0) {
        throw KernelException(KernelErrorCategory::InvalidArgument, "Stack size must be non-zero and page-aligned");
    }

    auto thread = std::make_shared<Thread>(tid, pid_, name);
    thread->context().rip = entry_point;
    thread->set_stack_info(stack_base, stack_size, guard_address, initial_rsp);

    threads_.push_back(thread);
    main_thread_id_ = tid;
    state_ = ProcessState::Running;
    return thread;
}

std::shared_ptr<Thread> Process::create_thread(
    ThreadId tid,
    std::uint64_t entry_point,
    std::size_t stack_size,
    std::string_view name) {

    if (tid == 0) {
        throw KernelException(KernelErrorCategory::InvalidArgument, "ThreadId cannot be 0");
    }
    if (state_ == ProcessState::Terminated) {
        throw KernelException(KernelErrorCategory::InvalidStateTransition, "Cannot create thread in Terminated process");
    }
    if (find_thread(tid) != nullptr) {
        throw KernelException(KernelErrorCategory::InvalidArgument, "Thread ID collision: TID=" + std::to_string(tid) + " already exists");
    }
    if (!GuestVirtualAddress(entry_point).is_canonical()) {
        throw KernelException(KernelErrorCategory::InvalidArgument, "Entry point is non-canonical");
    }
    if (!is_page_aligned(stack_size) || stack_size == 0) {
        throw KernelException(KernelErrorCategory::InvalidArgument, "Stack size must be non-zero and page-aligned");
    }

    constexpr std::size_t guard_size = PAGE_SIZE;

    // Scan for a free canonical virtual memory slot for the new thread stack
    std::uint64_t candidate_base = 0x0000700000000000ull;
    const std::uint64_t offset = (tid % 0x1000ull) * 0x0000000100000000ull;
    if (candidate_base > offset + 0x10000000ull) {
        candidate_base -= offset;
    }
    if (!GuestVirtualAddress(candidate_base).is_canonical()) {
        candidate_base = 0x0000700000000000ull;
    }
    bool slot_found = false;

    auto check_collision = [&](std::uint64_t start, std::uint64_t end) -> bool {
        for (const auto& r : dynamically_allocated_stacks_) {
            const auto r_start = r.guard_address;
            const auto r_end = r.stack_base + r.stack_size;
            if (std::max(start, r_start) < std::min(end, r_end)) return true;
        }
        for (std::uint64_t p = start; p < end; p += PAGE_SIZE) {
            if (memory_->address_space().page_table().is_mapped(GuestVirtualAddress(p))) {
                return true;
            }
        }
        return false;
    };

    while (candidate_base >= 0x10000000ull) {
        const auto candidate_guard = candidate_base - guard_size;
        const auto candidate_top = candidate_base + stack_size;
        if (GuestVirtualAddress(candidate_guard).is_canonical() &&
            GuestVirtualAddress(candidate_top - 1).is_canonical() &&
            !check_collision(candidate_guard, candidate_top)) {
            slot_found = true;
            break;
        }
        if (candidate_base < 0x10000000ull + 0x100000ull) break;
        candidate_base -= 0x100000ull;
    }

    if (!slot_found) {
        throw KernelException(KernelErrorCategory::StackAllocationFailed,
                              "Failed to find collision-free region for thread stack");
    }

    const auto guard_addr = candidate_base - guard_size;
    const auto stack_top = candidate_base + stack_size;

    // 1. Map Guard Page (no read, write, or execute)
    try {
        memory_->map(guard_addr, guard_size, PageFlags::GuardPage);
    } catch (const std::exception& e) {
        throw KernelException(KernelErrorCategory::StackAllocationFailed,
                              "Failed to map thread stack guard page: " + std::string(e.what()));
    }

    // 2. Map Usable Stack (read, write, non-executable) with transactional rollback
    bool stack_mapped = false;
    try {
        memory_->map(candidate_base, stack_size, PageFlags::ReadWrite);
        stack_mapped = true;

        // 3. 16-byte alignment of RSP
        const auto initial_rsp = stack_top & ~0xFull;

        auto thread = std::make_shared<Thread>(tid, pid_, name.empty() ? ("thread-" + std::to_string(tid)) : name);
        thread->context().rip = entry_point;
        thread->set_stack_info(candidate_base, stack_size, guard_addr, initial_rsp);

        dynamically_allocated_stacks_.push_back({tid, guard_addr, guard_size, candidate_base, stack_size});
        threads_.push_back(thread);

        if (state_ == ProcessState::Created) {
            state_ = ProcessState::Running;
        }
        return thread;
    } catch (const KernelException&) {
        if (stack_mapped) {
            try { memory_->unmap(candidate_base, stack_size); } catch (...) {}
        }
        try { memory_->unmap(guard_addr, guard_size); } catch (...) {}
        throw;
    } catch (const std::exception& e) {
        if (stack_mapped) {
            try { memory_->unmap(candidate_base, stack_size); } catch (...) {}
        }
        try { memory_->unmap(guard_addr, guard_size); } catch (...) {}
        throw KernelException(KernelErrorCategory::StackAllocationFailed,
                              "Failed to initialize thread stack: " + std::string(e.what()));
    }
}

void Process::free_thread_stack(ThreadId tid) {
    auto it = std::find_if(dynamically_allocated_stacks_.begin(),
                           dynamically_allocated_stacks_.end(),
                           [tid](const auto& s) { return s.tid == tid; });
    if (it != dynamically_allocated_stacks_.end()) {
        try {
            if (memory_->address_space().page_table().is_mapped(GuestVirtualAddress(it->stack_base))) {
                memory_->unmap(it->stack_base, it->stack_size);
            }
            if (memory_->address_space().page_table().is_mapped(GuestVirtualAddress(it->guard_address))) {
                memory_->unmap(it->guard_address, it->guard_size);
            }
        } catch (...) {
            // Ignore during cleanup
        }
        dynamically_allocated_stacks_.erase(it);
    }
}

void Process::terminate_thread(ThreadId tid, int exit_code) {
    auto thread = find_thread(tid);
    if (!thread) {
        throw KernelException(KernelErrorCategory::ThreadNotFound, "Cannot terminate unknown thread TID=" + std::to_string(tid));
    }

    if (!thread->is_terminated()) {
        thread->set_exit_code(exit_code);
        thread->transition_to(ThreadState::Terminated);
    }
    free_thread_stack(tid);

    // If main thread terminates, entire process terminates
    if (tid == main_thread_id_ && state_ != ProcessState::Terminated) {
        terminate(exit_code);
    }
}

void Process::terminate(int exit_code) {
    if (state_ == ProcessState::Terminated) {
        return;
    }

    exit_code_ = exit_code;
    state_ = ProcessState::Terminated;

    for (auto& t : threads_) {
        if (!t->is_terminated()) {
            t->set_exit_code(exit_code);
            try {
                t->transition_to(ThreadState::Terminated);
            } catch (...) {}
        }
        free_thread_stack(t->tid());
    }
}

} // namespace nexora::kernel
