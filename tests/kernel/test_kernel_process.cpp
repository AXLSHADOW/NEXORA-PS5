#include "kernel/kernel.hpp"
#include "kernel/process.hpp"
#include "../test_framework.hpp"
#include <iostream>
#include <vector>

namespace nexora {

namespace {

void test_process_id_uniqueness() {
    kernel::Kernel kernel;
    auto p1 = kernel.create_process("proc1");
    auto p2 = kernel.create_process("proc2");
    auto p3 = kernel.create_process("proc3");

    TEST_ASSERT(p1->pid() != p2->pid());
    TEST_ASSERT(p2->pid() != p3->pid());
    TEST_ASSERT(p1->pid() != p3->pid());
}

void test_process_thread_ownership() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("owner_proc");
    const auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "worker-1");
    const auto t2 = proc->create_thread(kernel.allocate_tid(), 0x401000, 64 * 1024, "worker-2");

    TEST_ASSERT(proc->threads().size() == 2);
    TEST_ASSERT(proc->find_thread(t1->tid()) == t1);
    TEST_ASSERT(proc->find_thread(t2->tid()) == t2);
    TEST_ASSERT(proc->find_thread(9999) == nullptr);
}

void test_process_shared_address_space() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("shared_proc");

    // Map a shared data page in the process
    proc->memory().map(0x0000700000000000ull, 4096, PageFlags::ReadWrite);

    // Thread 1 writes to the page
    proc->memory().write64(0x0000700000000000ull, 0xABCDEF0123456789ull);

    // Thread 2 reads from the page and sees the exact data
    TEST_ASSERT(proc->memory().read64(0x0000700000000000ull) == 0xABCDEF0123456789ull);
}

void test_process_address_space_isolation() {
    kernel::Kernel kernel;
    auto p1 = kernel.create_process("p1");
    auto p2 = kernel.create_process("p2");

    // Map the identical virtual address in both processes
    const std::uint64_t target_vaddr = 0x0000700012340000ull;
    p1->memory().map(target_vaddr, 4096, PageFlags::ReadWrite);
    p2->memory().map(target_vaddr, 4096, PageFlags::ReadWrite);

    // Write different values
    p1->memory().write64(target_vaddr, 0x1111111111111111ull);
    p2->memory().write64(target_vaddr, 0x2222222222222222ull);

    // Verify isolation: neither process sees or corrupts the other's value
    TEST_ASSERT(p1->memory().read64(target_vaddr) == 0x1111111111111111ull);
    TEST_ASSERT(p2->memory().read64(target_vaddr) == 0x2222222222222222ull);
}

void test_process_termination() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("kill_proc");
    const auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t1");
    const auto t2 = proc->create_thread(kernel.allocate_tid(), 0x401000, 64 * 1024, "t2");

    proc->terminate(42);

    TEST_ASSERT(proc->state() == kernel::ProcessState::Terminated);
    TEST_ASSERT(proc->exit_code() == 42);
    TEST_ASSERT(t1->is_terminated());
    TEST_ASSERT(t1->exit_code() == 42);
    TEST_ASSERT(t2->is_terminated());
    TEST_ASSERT(t2->exit_code() == 42);
}

void test_process_resource_cleanup() {
    kernel::Kernel kernel;
    {
        auto proc = kernel.create_process("scoped_proc");
        const auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t1");
        TEST_ASSERT(proc->memory().address_space().page_table().is_mapped(GuestVirtualAddress(t1->stack_base())));

        // Explicit thread termination unmaps thread stack
        proc->terminate_thread(t1->tid(), 0);
        TEST_ASSERT(!proc->memory().address_space().page_table().is_mapped(GuestVirtualAddress(t1->stack_base())));
    }
}

// Section 5 tests: CPU memory binding, rebinding, and destruction safety
void test_cpu_memory_binding_and_rebinding() {
    GuestMemory mem_a(1024 * 1024);
    GuestMemory mem_b(1024 * 1024);

    // Program in Memory A: mov eax, 111 (0xB8 0x6F 0x00 0x00 0x00); hlt (0xF4)
    mem_a.load(0x1000, {0xB8, 0x6F, 0x00, 0x00, 0x00, 0xF4});
    // Program in Memory B: mov eax, 222 (0xB8 0xDE 0x00 0x00 0x00); hlt (0xF4)
    mem_b.load(0x1000, {0xB8, 0xDE, 0x00, 0x00, 0x00, 0xF4});

    Cpu cpu;
    TEST_ASSERT(!cpu.is_memory_bound());

    // 1. Binding memory A
    cpu.bind_memory(mem_a);
    TEST_ASSERT(cpu.is_memory_bound());
    TEST_ASSERT(cpu.bound_memory() == &mem_a);

    // 2. Executing an instruction in memory A
    cpu.state().rip = 0x1000;
    cpu.state().halted = false;
    TEST_ASSERT(cpu.step());
    TEST_ASSERT(cpu.state().read_gpr64(0 /* RAX */) == 111);

    // 3. Rebinding memory B
    cpu.bind_memory(mem_b);
    TEST_ASSERT(cpu.is_memory_bound());
    TEST_ASSERT(cpu.bound_memory() == &mem_b);

    // 4. Executing an instruction in memory B
    cpu.state().rip = 0x1000;
    cpu.state().halted = false;
    TEST_ASSERT(cpu.step());
    TEST_ASSERT(cpu.state().read_gpr64(0 /* RAX */) == 222);

    // 5. Unbinding memory and verifying execution rejection
    cpu.unbind_memory();
    TEST_ASSERT(!cpu.is_memory_bound());

    bool threw_step = false;
    try {
        cpu.step();
    } catch (const CpuExecutionException&) {
        threw_step = true;
    }
    TEST_ASSERT(threw_step);

    bool threw_push = false;
    try {
        cpu.push64(0x1234);
    } catch (const CpuExecutionException&) {
        threw_push = true;
    }
    TEST_ASSERT(threw_push);

    bool threw_pop = false;
    try {
        (void)cpu.pop64();
    } catch (const CpuExecutionException&) {
        threw_pop = true;
    }
    TEST_ASSERT(threw_pop);
}

void test_process_termination_unbinds_active_cpu() {
    kernel::Kernel kernel;
    auto proc = kernel.create_process("active_proc");

    std::vector<std::uint8_t> hlt_code = { 0xF4 };
    proc->memory().map(0x400000, 4096, PageFlags::ReadWrite);
    proc->memory().load(0x400000, hlt_code);
    proc->memory().protect(0x400000, 4096, PageFlags::ReadExecute);

    auto t1 = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t1");
    kernel.scheduler().add_thread(t1);

    // Run 1 step: binds proc->memory() to kernel.cpu()
    kernel.step();
    TEST_ASSERT(kernel.cpu().is_memory_bound());
    TEST_ASSERT(kernel.cpu().bound_memory() == &proc->memory());

    // Terminating the process unbinds CPU explicitly
    kernel.terminate_process(proc->pid(), 0);
    TEST_ASSERT(!kernel.cpu().is_memory_bound());

    // Subsequent execution attempts throw rather than corrupting memory
    bool threw = false;
    try {
        kernel.cpu().step();
    } catch (const CpuExecutionException&) {
        threw = true;
    }
    TEST_ASSERT(threw);
}

void test_destroyed_process_memory_safety() {
    kernel::Kernel kernel;
    kernel::ProcessId dead_pid = 0;
    {
        auto proc = kernel.create_process("doomed_proc");
        dead_pid = proc->pid();
        auto t = proc->create_thread(kernel.allocate_tid(), 0x400000, 64 * 1024, "t");
        kernel.scheduler().add_thread(t);

        // Explicit termination while reference exists
        kernel.terminate_process(dead_pid, 0);
    }

    // Process is destroyed and gone from kernel
    TEST_ASSERT(kernel.find_process(dead_pid) == nullptr);
    TEST_ASSERT(!kernel.cpu().is_memory_bound());
}

void test_process_creation_argument_validation() {
    kernel::Process proc(1, "valid_proc");

    // TID=0 rejected for main thread
    bool threw_main_tid0 = false;
    try {
        proc.create_main_thread(0, 0x400000, 0x7ffffff10000, 0x7ffffff00000, 64 * 1024, 0x7fffffeff000);
    } catch (const kernel::KernelException& e) {
        threw_main_tid0 = (e.category() == kernel::KernelErrorCategory::InvalidArgument);
    }
    TEST_ASSERT(threw_main_tid0);

    // Non-canonical entry point rejected for main thread
    bool threw_main_noncanon = false;
    try {
        proc.create_main_thread(1, 0x0000800000000000ull, 0x7ffffff10000, 0x7ffffff00000, 64 * 1024, 0x7fffffeff000);
    } catch (const kernel::KernelException& e) {
        threw_main_noncanon = (e.category() == kernel::KernelErrorCategory::InvalidArgument);
    }
    TEST_ASSERT(threw_main_noncanon);

    // Valid main thread creation
    auto main_th = proc.create_main_thread(1, 0x400000, 0x7ffffff10000, 0x7ffffff00000, 64 * 1024, 0x7fffffeff000);
    TEST_ASSERT(main_th != nullptr);
    TEST_ASSERT(proc.main_thread() == main_th);

    // Duplicate main thread creation rejected
    bool threw_dup_main = false;
    try {
        proc.create_main_thread(2, 0x401000, 0x7ffffff10000, 0x7ffffff00000, 64 * 1024, 0x7fffffeff000);
    } catch (const kernel::KernelException& e) {
        threw_dup_main = (e.category() == kernel::KernelErrorCategory::InvalidStateTransition);
    }
    TEST_ASSERT(threw_dup_main);

    // TID=0 rejected for worker thread
    bool threw_worker_tid0 = false;
    try {
        proc.create_thread(0, 0x400000, 64 * 1024);
    } catch (const kernel::KernelException& e) {
        threw_worker_tid0 = (e.category() == kernel::KernelErrorCategory::InvalidArgument);
    }
    TEST_ASSERT(threw_worker_tid0);

    // Non-canonical entry point rejected for worker thread
    bool threw_worker_noncanon = false;
    try {
        proc.create_thread(3, 0x0000800000000000ull, 64 * 1024);
    } catch (const kernel::KernelException& e) {
        threw_worker_noncanon = (e.category() == kernel::KernelErrorCategory::InvalidArgument);
    }
    TEST_ASSERT(threw_worker_noncanon);
}

void test_process_reap_thread() {
    kernel::Process proc(1, "reap_proc");
    auto t1 = proc.create_thread(1, 0x400000, 64 * 1024, "t1");
    auto t2 = proc.create_thread(2, 0x400000, 64 * 1024, "t2");

    TEST_ASSERT(proc.owns_thread(1));
    TEST_ASSERT(proc.owns_thread(2));
    TEST_ASSERT(!proc.owns_thread(999));

    // Cannot reap live thread
    TEST_ASSERT(!proc.reap_thread(1));
    TEST_ASSERT(proc.threads().size() == 2);

    // Terminate t1 then reap
    proc.terminate_thread(1, 0);
    TEST_ASSERT(t1->is_terminated());
    TEST_ASSERT(proc.reap_thread(1));
    TEST_ASSERT(proc.threads().size() == 1);
    TEST_ASSERT(!proc.owns_thread(1));

    // Duplicate reap returns false
    TEST_ASSERT(!proc.reap_thread(1));
}

} // namespace

void run_kernel_process_tests() {
    test_process_id_uniqueness();
    test_process_thread_ownership();
    test_process_shared_address_space();
    test_process_address_space_isolation();
    test_process_termination();
    test_process_resource_cleanup();

    // CPU memory rebinding and process lifetime safety
    test_cpu_memory_binding_and_rebinding();
    test_process_termination_unbinds_active_cpu();
    test_destroyed_process_memory_safety();

    // M0.6 Hardening tests
    test_process_creation_argument_validation();
    test_process_reap_thread();
}

} // namespace nexora
