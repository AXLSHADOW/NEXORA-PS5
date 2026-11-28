#include "cpu/cpu.hpp"
#include "cpu/flags.hpp"
#include "cpu/registers.hpp"
#include "loader/elf64_loader.hpp"
#include "loader/loader_error.hpp"
#include "memory/memory.hpp"
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <string_view>
#include <vector>

namespace {

void print_banner() {
    std::cout << "====================================================================\n";
    std::cout << "  NEXORA — PlayStation 5 Architecture Emulator (Windows x64)\n";
    std::cout << "  Core Engine: nexora_core | Milestone: M0.6 Kernel Hardening & Integration\n";
    std::cout << "====================================================================\n\n";
}

void print_usage(const char* argv0) {
    std::cout << "Usage: " << argv0 << " [options]\n\n";
    std::cout << "Options:\n";
    std::cout << "  --load, -l <path>    Load and execute an ELF64 x86-64 binary\n";
    std::cout << "  --help, -h           Display this help and exit\n\n";
    std::cout << "If invoked without arguments, NEXORA executes its internal architectural self-test.\n";
}

void print_cpu_diagnostics(const nexora::Cpu& cpu) {
    const auto& state = cpu.state();
    std::cout << "--- CPU Register State ---\n";
    for (std::size_t i = 0; i < 16; ++i) {
        std::cout << std::setw(4) << nexora::get_reg64_name(i) << ": 0x"
                  << std::hex << std::setw(16) << std::setfill('0')
                  << state.gpr[i] << std::dec << std::setfill(' ');
        if ((i + 1) % 4 == 0) std::cout << '\n';
        else std::cout << "  ";
    }
    std::cout << "\nRIP: 0x" << std::hex << state.rip
              << " | RFLAGS: 0x" << state.rflags
              << " [CF=" << ((state.rflags & nexora::RFLAGS_CF) ? '1' : '0')
              << " ZF=" << ((state.rflags & nexora::RFLAGS_ZF) ? '1' : '0')
              << " SF=" << ((state.rflags & nexora::RFLAGS_SF) ? '1' : '0')
              << " OF=" << ((state.rflags & nexora::RFLAGS_OF) ? '1' : '0')
              << "]\n" << std::dec;
    std::cout << "Instructions Executed: " << state.instructions_executed << '\n';
    std::cout << "CPU Halted: " << (state.halted ? "true" : "false") << "\n\n";
}

int run_internal_self_test() {
    std::cout << "[NEXORA] Executing architectural verification self-test...\n";

    // Allocate 1 MB guest memory
    nexora::GuestMemory memory(1024 * 1024);

    // Guest program demonstration:
    // Demonstrates:
    // 1. Setup RSP stack pointer to 0x80000
    // 2. REX.W 64-bit MOV to R8 (0x49 0xB8 ...)
    // 3. PUSH R8
    // 4. 32-bit MOV to EAX (0xB8 ...) checking zero-extension into RAX
    // 5. CALL subroutine (rel32)
    // 6. POP to R9 (retrieves argument from stack)
    // 7. Loop decrementing RCX with DEC and JNZ
    // 8. HLT
    std::vector<std::uint8_t> code = {
        // 0x1000 (10 bytes): mov rsp, 0x80000
        0x48, 0xBC, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00,
        // 0x100A (10 bytes): mov r8, 0x1122334455667788
        0x49, 0xB8, 0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11,
        // 0x1014 (2 bytes):  push r8
        0x41, 0x50,
        // 0x1016 (5 bytes):  mov eax, 10 (32-bit zero-extended to RAX)
        0xB8, 0x0A, 0x00, 0x00, 0x00,
        // 0x101B (5 bytes):  call +22 (0x16) -> to subroutine at 0x1036
        0xE8, 0x16, 0x00, 0x00, 0x00,
        // 0x1020 (2 bytes):  pop r9 (retrieves argument from stack)
        0x41, 0x59,
        // 0x1022 (10 bytes): mov rcx, 5
        0x48, 0xB9, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        // 0x102C (4 bytes):  loop_start: add rax, 2
        0x48, 0x83, 0xC0, 0x02,
        // 0x1030 (3 bytes):  dec rcx
        0x48, 0xFF, 0xC9,
        // 0x1033 (2 bytes):  jnz loop_start (-9 bytes: 0x102C - 0x1035 = -9 = 0xF7)
        0x75, 0xF7,
        // 0x1035 (1 byte):   hlt
        0xF4,
        // Subroutine at 0x1036:
        // 0x1036 (4 bytes):  add rax, 32
        0x48, 0x83, 0xC0, 0x20,
        // 0x103A (1 byte):   ret
        0xC3
    };

    memory.load(0x1000, code);

    // Enforce W^X memory segmentation:
    // Protect code page at 0x1000 as ReadExecute (strictly non-writable)
    memory.protect(0x1000, 4096, nexora::PageFlags::ReadExecute);

    nexora::Cpu cpu(memory);
    cpu.state().rip = 0x1000;

    std::cout << "[NEXORA] Starting CPU execution at guest RIP 0x1000...\n";
    const auto exec_res = nexora::Elf64Loader::run_guest_program(cpu, 1000);

    print_cpu_diagnostics(cpu);

    const auto rax = cpu.state().read_gpr64(static_cast<std::size_t>(nexora::Reg64::RAX));
    const auto r9 = cpu.state().read_gpr64(static_cast<std::size_t>(nexora::Reg64::R9));
    const auto rcx = cpu.state().read_gpr64(static_cast<std::size_t>(nexora::Reg64::RCX));

    if (rax == 52 && r9 == 0x1122334455667788ull && rcx == 0 && exec_res.status == nexora::ExecutionStatus::Halted) {
        std::cout << "[NEXORA] Verification PASSED: Guest execution matched expected architectural state.\n";
        return 0;
    } else {
        std::cerr << "[NEXORA] Verification FAILED: Unexpected register state.\n";
        return 1;
    }
}

int load_and_run_elf(const std::filesystem::path& elf_path) {
    std::cout << "[NEXORA] Loading ELF binary: " << elf_path.string() << "\n\n";

    if (!std::filesystem::exists(elf_path)) {
        std::cerr << "[NEXORA] Error: Specified file does not exist: " << elf_path.string() << "\n";
        return 1;
    }

    try {
        // Allocate 64 MB guest memory and reset address space for clean ELF layout
        nexora::GuestMemory memory(64 * 1024 * 1024);
        memory.reset();

        // Load ELF executable
        const auto result = nexora::Elf64Loader::load_file(elf_path, memory);

        // Print ELF diagnostics
        std::cout << "--- ELF64 Loader Diagnostics ---\n";
        std::cout << "File:            " << elf_path.filename().string() << '\n';
        std::cout << "Entry Point:     0x" << std::hex << result.entry_point << std::dec << '\n';
        std::cout << "Total Segments:  " << result.segments.size() << '\n';
        std::cout << "Memory Span:     0x" << std::hex << result.min_vaddr
                  << " - 0x" << result.max_vaddr << std::dec << '\n';
        std::cout << "File Data Size:  " << result.total_file_bytes << " bytes\n";
        std::cout << "BSS Zero Size:   " << result.total_bss_bytes << " bytes\n";
        std::cout << "Segments Table:\n";
        for (std::size_t i = 0; i < result.segments.size(); ++i) {
            const auto& s = result.segments[i];
            std::cout << "  [" << i << "] VAddr: 0x" << std::hex << std::setw(12) << std::setfill('0')
                      << s.virtual_address << " - 0x"
                      << (s.virtual_address + s.memory_size) << std::dec << std::setfill(' ')
                      << " | FileSz: " << std::setw(6) << s.file_size
                      << " | MemSz: " << std::setw(6) << s.memory_size
                      << " | Perms: [" << nexora::to_string(s.page_flags) << "]\n";
        }
        std::cout << "---------------------------------\n\n";

        // Setup collision-free user stack with bottom guard page
        const auto stack = nexora::Elf64Loader::setup_user_stack(memory, result);

        // Initialize CPU
        nexora::Cpu cpu(memory);
        cpu.state().rip = result.entry_point;
        cpu.state().write_gpr64(static_cast<std::size_t>(nexora::Reg64::RSP), stack.initial_rsp);

        std::cout << "[NEXORA] Starting CPU execution at entry point 0x"
                  << std::hex << result.entry_point
                  << " (RSP=0x" << stack.initial_rsp
                  << ", StackBase=0x" << stack.stack_base
                  << ", Guard=0x" << stack.guard_address << ")...\n" << std::dec;

        const auto exec_result = nexora::Elf64Loader::run_guest_program(cpu, 1'000'000);

        print_cpu_diagnostics(cpu);

        if (exec_result.status == nexora::ExecutionStatus::Halted) {
            std::cout << "[NEXORA] Execution completed: " << exec_result.message << "\n";
            return 0;
        } else if (exec_result.status == nexora::ExecutionStatus::InstructionLimitReached) {
            std::cerr << "[NEXORA] Execution halted: " << exec_result.message << "\n";
            return 2;
        } else {
            std::cerr << "[NEXORA] Execution fault: " << exec_result.message << "\n";
            return 1;
        }

    } catch (const nexora::LoaderException& e) {
        std::cerr << "[NEXORA Loader Error] " << e.what() << '\n';
        return 1;
    } catch (const nexora::MemoryFaultException& e) {
        std::cerr << "[NEXORA Memory Fault] " << e.what() << '\n';
        return 1;
    } catch (const std::exception& e) {
        std::cerr << "[NEXORA Fatal Exception] " << e.what() << '\n';
        return 1;
    }
}

} // namespace

int main(int argc, char** argv) {
    print_banner();

    if (argc == 1) {
        return run_internal_self_test();
    }

    std::string_view arg1 = argv[1];
    if (arg1 == "--help" || arg1 == "-h") {
        print_usage(argv[0]);
        return 0;
    }

    if (arg1 == "--load" || arg1 == "-l") {
        if (argc < 3) {
            std::cerr << "[NEXORA] Error: Missing path for --load\n\n";
            print_usage(argv[0]);
            return 1;
        }
        return load_and_run_elf(argv[2]);
    }

    // Default fallback: if argument is a file path directly
    if (std::filesystem::exists(arg1)) {
        return load_and_run_elf(arg1);
    }

    std::cerr << "[NEXORA] Unknown command line argument: " << arg1 << "\n\n";
    print_usage(argv[0]);
    return 1;
}
