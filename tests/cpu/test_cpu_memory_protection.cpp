#include "cpu/cpu.hpp"
#include "memory/memory.hpp"
#include "memory/memory_fault.hpp"
#include <stdexcept>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
} // namespace

namespace nexora {

void run_cpu_memory_protection_tests() {
    GuestMemory memory(16 * 1024 * 1024);
    memory.unmap(0, 16 * 1024 * 1024); // Clear default mapping

    // 1. Instruction fetch from Non-Executable page throws ExecuteViolation
    const auto ro_code_addr = 0x100000ull;
    memory.map(ro_code_addr, PAGE_SIZE, PageFlags::ReadOnly); // ReadOnly, NOT Execute!
    // Write a NOP (using temporary write permission or physical access)
    memory.protect(ro_code_addr, PAGE_SIZE, PageFlags::ReadWrite);
    memory.write8(ro_code_addr, 0x90); // NOP
    memory.protect(ro_code_addr, PAGE_SIZE, PageFlags::ReadOnly); // Restore to ReadOnly

    Cpu cpu(memory);
    cpu.state().rip = ro_code_addr;

    bool threw_exec = false;
    try {
        cpu.step();
    } catch (const MemoryFaultException& e) {
        threw_exec = (e.category() == FaultCategory::ExecuteViolation);
        require(e.access_type() == AccessType::Execute, "AccessType must be Execute");
        require(e.virtual_address().value() == ro_code_addr, "Faulting address must match RIP");
    }
    require(threw_exec, "CPU fetch from non-executable page must throw ExecuteViolation");

    // 2. Data write to Read-Only page throws WriteViolation
    // Map code page as ReadExecute
    const auto code_page = 0x200000ull;
    memory.map(code_page, PAGE_SIZE, PageFlags::ReadExecute);
    // Map data page as ReadOnly
    const auto data_page = 0x300000ull;
    memory.map(data_page, PAGE_SIZE, PageFlags::ReadOnly);

    // Code: MOV [0x300000], RAX (48 89 04 25 00 00 30 00)
    // 48 89 04 25 ... -> MOV [disp32], RAX
    memory.protect(code_page, PAGE_SIZE, PageFlags::ReadWriteExecute);
    memory.load(code_page, {
        0x48, 0x89, 0x04, 0x25, 0x00, 0x00, 0x30, 0x00, // mov [0x300000], rax
        0xF4                                           // hlt
    });
    memory.protect(code_page, PAGE_SIZE, PageFlags::ReadExecute);

    cpu.state().reset();
    cpu.state().rip = code_page;
    cpu.state().write_gpr64(0, 0x12345678ull);

    bool threw_write = false;
    try {
        cpu.step();
    } catch (const MemoryFaultException& e) {
        threw_write = (e.category() == FaultCategory::WriteViolation);
        require(e.access_type() == AccessType::Write, "AccessType must be Write");
        require(e.virtual_address().value() == data_page, "Faulting address must match data page");
    }
    require(threw_write, "CPU write to ReadOnly page must throw WriteViolation");

    // 3. Stack operation onto Guard Page throws GuardPageViolation
    const auto stack_code_page = 0x400000ull;
    memory.map(stack_code_page, PAGE_SIZE, PageFlags::ReadExecute);
    // Map guard page at 0x500000
    const auto guard_stack_page = 0x500000ull;
    memory.map(guard_stack_page, PAGE_SIZE, PageFlags::GuardPage);

    memory.protect(stack_code_page, PAGE_SIZE, PageFlags::ReadWriteExecute);
    memory.load(stack_code_page, {
        0x50, // push rax (decrements RSP then writes [RSP])
        0xF4
    });
    memory.protect(stack_code_page, PAGE_SIZE, PageFlags::ReadExecute);

    cpu.state().reset();
    cpu.state().rip = stack_code_page;
    cpu.state().write_gpr64(4, guard_stack_page + 8); // RSP = guard page + 8, so push writes to guard page!

    bool threw_guard = false;
    try {
        cpu.step();
    } catch (const MemoryFaultException& e) {
        threw_guard = (e.category() == FaultCategory::GuardPageViolation);
    }
    require(threw_guard, "CPU PUSH onto Guard page must throw GuardPageViolation");
}

} // namespace nexora
