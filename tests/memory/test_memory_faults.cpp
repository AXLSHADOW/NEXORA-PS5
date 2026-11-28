#include "memory/address_space.hpp"
#include "memory/memory_fault.hpp"
#include "memory/physical_memory.hpp"
#include <stdexcept>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
} // namespace

namespace nexora {

void run_memory_faults_tests() {
    PhysicalMemory phys_mem(16 * 1024 * 1024);
    AddressSpace as(phys_mem);

    // 1. UnmappedAddress fault and diagnostic validation
    const auto unmapped_addr = GuestVirtualAddress(0xDEADBEEF000ull);
    bool threw_unmapped = false;
    try {
        (void)as.translate(unmapped_addr, AccessType::Read, 4);
    } catch (const MemoryFaultException& e) {
        threw_unmapped = true;
        require(e.category() == FaultCategory::UnmappedAddress, "Fault category must be UnmappedAddress");
        require(e.virtual_address() == unmapped_addr, "Virtual address must match faulting address");
        require(e.access_size() == 4, "Access size must match requested size");
        require(e.access_type() == AccessType::Read, "Access type must be Read");
        require(std::string_view(e.what()).find("[NEXORA MEMORY FAULT]") != std::string_view::npos, "Diagnostic header present");
    }
    require(threw_unmapped, "Translating unmapped address must throw MemoryFaultException");

    // 2. Misaligned mapping fault
    bool threw_misaligned = false;
    try {
        as.map(GuestVirtualAddress(0x100001), PAGE_SIZE, PageFlags::Read);
    } catch (const MemoryFaultException& e) {
        threw_misaligned = (e.category() == FaultCategory::MisalignedMapping);
    }
    require(threw_misaligned, "Misaligned map must throw MisalignedMapping");

    // 3. Address overflow fault
    bool threw_overflow = false;
    try {
        as.map(GuestVirtualAddress(0xFFFFFFFFFFFFF000ull), 2 * PAGE_SIZE, PageFlags::Read);
    } catch (const MemoryFaultException& e) {
        threw_overflow = (e.category() == FaultCategory::AddressOverflow);
    }
    require(threw_overflow, "Address range wrapping around 64-bit integer must throw AddressOverflow");
}

} // namespace nexora
