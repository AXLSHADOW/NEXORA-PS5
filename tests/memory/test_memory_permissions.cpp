#include "memory/address_space.hpp"
#include "memory/memory.hpp"
#include "memory/memory_fault.hpp"
#include "memory/physical_memory.hpp"
#include <stdexcept>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
} // namespace

namespace nexora {

void run_memory_permissions_tests() {
    PhysicalMemory phys_mem(16 * 1024 * 1024);
    AddressSpace as(phys_mem);

    // 1. Read-Only Page
    const auto ro_addr = GuestVirtualAddress(0x100000);
    as.map(ro_addr, PAGE_SIZE, PageFlags::ReadOnly);
    // Read should succeed
    (void)as.translate(ro_addr, AccessType::Read);
    // Write should throw WriteViolation
    bool threw_write_ro = false;
    try {
        (void)as.translate(ro_addr, AccessType::Write);
    } catch (const MemoryFaultException& e) {
        threw_write_ro = (e.category() == FaultCategory::WriteViolation);
    }
    require(threw_write_ro, "Writing to ReadOnly page must throw WriteViolation");
    // Execute should throw ExecuteViolation
    bool threw_exec_ro = false;
    try {
        (void)as.translate(ro_addr, AccessType::Execute);
    } catch (const MemoryFaultException& e) {
        threw_exec_ro = (e.category() == FaultCategory::ExecuteViolation);
    }
    require(threw_exec_ro, "Executing ReadOnly page must throw ExecuteViolation");

    // 2. Execute-Only Page
    const auto xo_addr = GuestVirtualAddress(0x200000);
    as.map(xo_addr, PAGE_SIZE, PageFlags::ExecuteOnly);
    // Execute should succeed
    (void)as.translate(xo_addr, AccessType::Execute);
    // Read should throw ReadViolation
    bool threw_read_xo = false;
    try {
        (void)as.translate(xo_addr, AccessType::Read);
    } catch (const MemoryFaultException& e) {
        threw_read_xo = (e.category() == FaultCategory::ReadViolation);
    }
    require(threw_read_xo, "Reading ExecuteOnly page must throw ReadViolation");
    // Write should throw WriteViolation
    bool threw_write_xo = false;
    try {
        (void)as.translate(xo_addr, AccessType::Write);
    } catch (const MemoryFaultException& e) {
        threw_write_xo = (e.category() == FaultCategory::WriteViolation);
    }
    require(threw_write_xo, "Writing to ExecuteOnly page must throw WriteViolation");

    // 3. ReadWrite Page
    const auto rw_addr = GuestVirtualAddress(0x300000);
    as.map(rw_addr, PAGE_SIZE, PageFlags::ReadWrite);
    (void)as.translate(rw_addr, AccessType::Read);
    (void)as.translate(rw_addr, AccessType::Write);
    bool threw_exec_rw = false;
    try {
        (void)as.translate(rw_addr, AccessType::Execute);
    } catch (const MemoryFaultException& e) {
        threw_exec_rw = (e.category() == FaultCategory::ExecuteViolation);
    }
    require(threw_exec_rw, "Executing ReadWrite page must throw ExecuteViolation");

    // 4. ReadWriteExecute Page
    const auto rwx_addr = GuestVirtualAddress(0x400000);
    as.map(rwx_addr, PAGE_SIZE, PageFlags::ReadWriteExecute);
    (void)as.translate(rwx_addr, AccessType::Read);
    (void)as.translate(rwx_addr, AccessType::Write);
    (void)as.translate(rwx_addr, AccessType::Execute);

    // 5. Guard Page
    const auto guard_addr = GuestVirtualAddress(0x500000);
    as.map(guard_addr, PAGE_SIZE, PageFlags::GuardPage | PageFlags::ReadWrite);
    bool threw_guard_read = false;
    try {
        (void)as.translate(guard_addr, AccessType::Read);
    } catch (const MemoryFaultException& e) {
        threw_guard_read = (e.category() == FaultCategory::GuardPageViolation);
    }
    require(threw_guard_read, "Accessing Guard page must throw GuardPageViolation");

    // 6. Verify GuestMemory default W^X segmentation
    GuestMemory default_mem(1024 * 1024);
    // Address 0x10000 is in the ReadWrite data region
    default_mem.write8(0x10000, 0x42);
    require(default_mem.read8(0x10000) == 0x42, "Reading from 0x10000 should succeed");
    bool threw_default_exec = false;
    try {
        (void)default_mem.fetch8(0x10000);
    } catch (const MemoryFaultException& e) {
        threw_default_exec = (e.category() == FaultCategory::ExecuteViolation);
    }
    require(threw_default_exec, "Fetching instruction from default data region (0x10000+) must throw ExecuteViolation (W^X)");
}

} // namespace nexora
