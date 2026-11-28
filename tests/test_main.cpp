#include <iostream>
#include <string_view>

namespace nexora {
void run_memory_tests();
void run_page_table_tests();
void run_address_space_tests();
void run_memory_permissions_tests();
void run_memory_faults_tests();
void run_memory_mapping_tests();
void run_memory_cross_page_tests();

void run_cpu_registers_tests();
void run_cpu_decoder_tests();
void run_cpu_alu_tests();
void run_cpu_stack_tests();
void run_cpu_branch_tests();
void run_cpu_memory_protection_tests();

void run_elf64_parser_tests();
void run_elf64_loader_tests();

void run_kernel_thread_tests();
void run_kernel_process_tests();
void run_kernel_sync_tests();
void run_kernel_scheduler_tests();
void run_kernel_integration_tests();
void run_kernel_audit_regression_tests();
}

int main() {
    std::cout << "============================================================\n";
    std::cout << "  NEXORA Unit Test Suite (M0.6 Kernel Hardening & Integration)\n";
    std::cout << "============================================================\n\n";

    int failed = 0;

    auto run_suite = [&](std::string_view name, auto test_func) {
        std::cout << "[TEST] Running " << name << "... " << std::flush;
        try {
            test_func();
            std::cout << "PASSED\n" << std::flush;
        } catch (const std::exception& e) {
            std::cout << "FAILED: " << e.what() << '\n' << std::flush;
            ++failed;
        }
    };

    // Virtual Memory Test Suite
    run_suite("GuestMemory Basic Access & Endianness", nexora::run_memory_tests);
    run_suite("Multi-Level Page Table (4-Level Paging)", nexora::run_page_table_tests);
    run_suite("AddressSpace Translation & Mapping Ranges", nexora::run_address_space_tests);
    run_suite("Page Permissions (Read, Write, Execute, Guard)", nexora::run_memory_permissions_tests);
    run_suite("Structured Memory Faults & Diagnostics", nexora::run_memory_faults_tests);
    run_suite("Memory Mapping Lifecycle & Frame Allocation", nexora::run_memory_mapping_tests);
    run_suite("Cross-Page Access & All-or-Nothing Guarantee", nexora::run_memory_cross_page_tests);

    // CPU Emulation Regression Suite
    run_suite("CPU Register Subfields & Zero Extension", nexora::run_cpu_registers_tests);
    run_suite("CPU Instruction Decoder (REX, ModRM, SIB)", nexora::run_cpu_decoder_tests);
    run_suite("CPU ALU Operations & RFLAGS", nexora::run_cpu_alu_tests);
    run_suite("CPU Stack Operations (PUSH/POP)", nexora::run_cpu_stack_tests);
    run_suite("CPU Control Flow (JMP, Jcc, CALL/RET)", nexora::run_cpu_branch_tests);
    run_suite("CPU Memory Protection Enforcement", nexora::run_cpu_memory_protection_tests);

    // ELF64 Executable Loader Suite (M0.4)
    run_suite("ELF64 Parser Validation & Bounds Enforcement", nexora::run_elf64_parser_tests);
    run_suite("ELF64 Loader Virtual Memory & Execution Fixture", nexora::run_elf64_loader_tests);

    // Process & Thread Environment Suite (M0.5 & M0.6)
    run_suite("Kernel Thread Lifecycle & Context Isolation", nexora::run_kernel_thread_tests);
    run_suite("Kernel Process Model & Address Space Isolation", nexora::run_kernel_process_tests);
    run_suite("Kernel Guest Synchronization Primitives", nexora::run_kernel_sync_tests);
    run_suite("Kernel Cooperative Scheduler & Dispatch", nexora::run_kernel_scheduler_tests);
    run_suite("Kernel Hardening & Subsystem Integration", nexora::run_kernel_integration_tests);
    run_suite("Kernel Audit Lifecycle Regression Suite", nexora::run_kernel_audit_regression_tests);

    std::cout << "\n============================================================\n";
    if (failed == 0) {
        std::cout << "  ALL NEXORA M0.6 TESTS PASSED SUCCESSFULLY!\n";
        std::cout << "============================================================\n";
        return 0;
    } else {
        std::cerr << "  " << failed << " TEST SUITE(S) FAILED!\n";
        std::cout << "============================================================\n";
        return 1;
    }
}
