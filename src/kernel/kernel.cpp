#include "kernel/kernel.hpp"
#include <algorithm>
#include <sstream>

namespace nexora::kernel {

Kernel::Kernel()
    : cpu_(), scheduler_(cpu_) {
    scheduler_.set_thread_lookup([this](ThreadId id) { return find_thread(id); });
}

Kernel::~Kernel() {
    shutdown();
}

ThreadId Kernel::allocate_tid() noexcept {
    while (!free_tids_.empty()) {
        auto it = free_tids_.begin();
        const auto tid = *it;
        free_tids_.erase(it);
        if (find_thread(tid) == nullptr) {
            return tid;
        }
    }
    const auto tid = next_tid_++;
    if (next_tid_ == 0) {
        next_tid_ = 1;
    }
    return tid;
}

void Kernel::recycle_tid(ThreadId tid) noexcept {
    if (tid == 0 || find_thread(tid) != nullptr) {
        return;
    }

    for (const auto* m : tracked_mutexes_) {
        if (m && (m->owner() == tid || m->has_waiter(tid))) {
            return;
        }
    }

    for (const auto* s : tracked_semaphores_) {
        if (s && s->has_waiter(tid)) {
            return;
        }
    }

    free_tids_.insert(tid);
}

bool Kernel::owns_process(ProcessId pid) const noexcept {
    return processes_.find(pid) != processes_.end();
}

void Kernel::on_thread_exited(ThreadId tid, int exit_code) {
    cleanup_thread_sync(tid);
    auto thread = find_thread(tid);
    if (!thread) {
        return;
    }
    auto proc = find_process(thread->pid());
    if (!proc) {
        return;
    }

    if (proc->main_thread_id() == tid) {
        terminate_process(proc->pid(), exit_code);
    } else {
        proc->terminate_thread(tid, exit_code);
    }
}

std::shared_ptr<Process> Kernel::create_process(std::string_view name, std::size_t memory_size) {
    const auto pid = allocate_pid();
    auto proc = std::make_shared<Process>(pid, name, memory_size);
    processes_[pid] = proc;
    return proc;
}

void Kernel::terminate_process(ProcessId pid, int exit_code) {
    auto it = processes_.find(pid);
    if (it != processes_.end()) {
        auto proc = it->second;
        std::vector<ThreadId> thread_ids;
        thread_ids.reserve(proc->threads().size());
        for (const auto& t : proc->threads()) {
            thread_ids.push_back(t->tid());
        }
        for (const auto tid : thread_ids) {
            scheduler_.terminate(tid, exit_code);
            cleanup_thread_sync(tid);
        }
        if (cpu_.bound_memory() == &proc->memory()) {
            cpu_.unbind_memory();
        }
        proc->terminate(exit_code);
        processes_.erase(it);
    }
}

void Kernel::terminate_thread(ThreadId tid, int exit_code) {
    auto thread = find_thread(tid);
    if (!thread) {
        return;
    }
    auto proc = find_process(thread->pid());
    if (proc && proc->main_thread_id() == tid) {
        terminate_process(proc->pid(), exit_code);
        return;
    }
    scheduler_.terminate(tid, exit_code);
    if (proc) {
        proc->terminate_thread(tid, exit_code);
    }
    cleanup_thread_sync(tid);
}

std::shared_ptr<Process> Kernel::find_process(ProcessId pid) const {
    auto it = processes_.find(pid);
    if (it != processes_.end()) {
        return it->second;
    }
    return nullptr;
}

std::shared_ptr<Thread> Kernel::find_thread(ThreadId tid) const {
    for (const auto& [pid, proc] : processes_) {
        if (auto t = proc->find_thread(tid)) {
            return t;
        }
    }
    return nullptr;
}

std::shared_ptr<Process> Kernel::load_executable(
    const std::filesystem::path& elf_path,
    std::size_t memory_size) {

    auto proc = create_process(elf_path.filename().string(), memory_size);
    ThreadId tid = 0;
    try {
        proc->memory().reset();

        // 1. Load ELF binary into process memory
        const auto load_res = Elf64Loader::load_file(elf_path, proc->memory());

        // 2. Setup user stack
        const auto stack = Elf64Loader::setup_user_stack(proc->memory(), load_res);

        // 3. Create main thread
        tid = allocate_tid();
        auto main_th = proc->create_main_thread(
            tid,
            load_res.entry_point,
            stack.initial_rsp,
            stack.stack_base,
            stack.stack_size,
            stack.guard_address,
            "main");

        // 4. Enqueue in scheduler
        scheduler_.add_thread(main_th);

        return proc;
    } catch (...) {
        if (tid != 0) {
            recycle_tid(tid);
        }
        terminate_process(proc->pid());
        throw;
    }
}

bool Kernel::mutex_lock(GuestMutex& mutex, ThreadId tid) {
    auto thread = find_thread(tid);
    if (!thread) {
        throw KernelException(KernelErrorCategory::ThreadNotFound, "Cannot lock mutex: Thread not found");
    }
    if (thread->is_terminated()) {
        throw KernelException(KernelErrorCategory::InvalidStateTransition, "Terminated thread cannot acquire mutex");
    }
    if (!thread->is_runnable()) {
        throw KernelException(KernelErrorCategory::InvalidStateTransition, "Non-runnable thread cannot acquire mutex");
    }

    register_mutex(mutex);

    if (mutex.lock(tid)) {
        return true;
    }

    // Mutex contention: block the thread
    try {
        scheduler_.block(tid, [this](ThreadId id) { return find_thread(id); });
    } catch (...) {
        mutex.remove_waiter(tid);
        throw;
    }
    return false;
}

void Kernel::mutex_unlock(GuestMutex& mutex, ThreadId tid) {
    auto is_alive = [this](ThreadId id) -> bool {
        auto t = find_thread(id);
        return t && !t->is_terminated();
    };

    const auto next_owner_opt = mutex.unlock(tid, is_alive);
    if (next_owner_opt.has_value()) {
        const auto next_tid = next_owner_opt.value();
        if (auto next_th = find_thread(next_tid)) {
            scheduler_.wake(next_th);
        }
    }
}

bool Kernel::semaphore_wait(GuestSemaphore& sem, ThreadId tid) {
    auto thread = find_thread(tid);
    if (!thread) {
        throw KernelException(KernelErrorCategory::ThreadNotFound, "Cannot wait on semaphore: Thread not found");
    }
    if (thread->is_terminated()) {
        throw KernelException(KernelErrorCategory::InvalidStateTransition, "Terminated thread cannot wait on semaphore");
    }
    if (!thread->is_runnable()) {
        throw KernelException(KernelErrorCategory::InvalidStateTransition, "Non-runnable thread cannot wait on semaphore");
    }

    register_semaphore(sem);

    if (sem.wait(tid)) {
        return true;
    }

    // Token exhausted: block the thread
    try {
        scheduler_.block(tid, [this](ThreadId id) { return find_thread(id); });
    } catch (...) {
        sem.remove_waiter(tid);
        throw;
    }
    return false;
}

void Kernel::semaphore_post(GuestSemaphore& sem, std::size_t count) {
    auto is_alive = [this](ThreadId id) -> bool {
        auto t = find_thread(id);
        return t && !t->is_terminated();
    };

    const auto woken_tids = sem.post(count, is_alive);
    for (const auto tid : woken_tids) {
        if (auto thread = find_thread(tid)) {
            scheduler_.wake(thread);
        }
    }
}

void Kernel::register_mutex(GuestMutex& mutex) {
    if (std::find(tracked_mutexes_.begin(), tracked_mutexes_.end(), &mutex) == tracked_mutexes_.end()) {
        tracked_mutexes_.push_back(&mutex);
        mutex.set_destroy_callback([this, &mutex]() {
            unregister_mutex(mutex);
        });
    }
}

void Kernel::unregister_mutex(GuestMutex& mutex) {
    auto it = std::remove(tracked_mutexes_.begin(), tracked_mutexes_.end(), &mutex);
    tracked_mutexes_.erase(it, tracked_mutexes_.end());
}

void Kernel::register_semaphore(GuestSemaphore& sem) {
    if (std::find(tracked_semaphores_.begin(), tracked_semaphores_.end(), &sem) == tracked_semaphores_.end()) {
        tracked_semaphores_.push_back(&sem);
        sem.set_destroy_callback([this, &sem]() {
            unregister_semaphore(sem);
        });
    }
}

void Kernel::unregister_semaphore(GuestSemaphore& sem) {
    auto it = std::remove(tracked_semaphores_.begin(), tracked_semaphores_.end(), &sem);
    tracked_semaphores_.erase(it, tracked_semaphores_.end());
}

void Kernel::cleanup_thread_sync(ThreadId tid) {
    auto is_alive = [this](ThreadId id) -> bool {
        auto t = find_thread(id);
        return t && !t->is_terminated();
    };

    // Clean up mutexes
    for (auto* m : tracked_mutexes_) {
        if (!m) continue;
        m->remove_waiter(tid);
        if (m->owner() == tid) {
            const auto next_owner = m->handle_owner_terminated(tid, is_alive);
            if (next_owner.has_value()) {
                if (auto next_th = find_thread(next_owner.value())) {
                    scheduler_.wake(next_th);
                }
            }
        }
    }

    // Clean up semaphores
    for (auto* s : tracked_semaphores_) {
        if (!s) continue;
        s->remove_waiter(tid);
    }
}

bool Kernel::step() {
    auto mem_lookup = [this](ProcessId pid) -> GuestMemory* {
        auto p = find_process(pid);
        return p ? &p->memory() : nullptr;
    };
    return scheduler_.step(mem_lookup);
}

std::uint64_t Kernel::run(std::uint64_t max_total_steps) {
    auto mem_lookup = [this](ProcessId pid) -> GuestMemory* {
        auto p = find_process(pid);
        return p ? &p->memory() : nullptr;
    };
    return scheduler_.run(mem_lookup, max_total_steps);
}

void Kernel::shutdown() {
    scheduler_.shutdown();
    cpu_.unbind_memory();
    processes_.clear();
    tracked_mutexes_.clear();
    tracked_semaphores_.clear();
}

} // namespace nexora::kernel
