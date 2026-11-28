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

void run_address_space_tests() {
    PhysicalMemory phys_mem(16 * 1024 * 1024); // 16 MB physical RAM
    AddressSpace as(phys_mem);

    const auto vaddr = GuestVirtualAddress(0x100000);
    const std::size_t size = 4 * PAGE_SIZE; // 16 KB (4 pages)

    // 1. Map contiguous virtual range
    as.map(vaddr, size, PageFlags::ReadWrite);

    // 2. Check each page translated and accessible
    for (std::size_t i = 0; i < 4; ++i) {
        const auto page_v = vaddr + (i * PAGE_SIZE);
        const auto paddr = as.translate(page_v, AccessType::Read);
        require(paddr.is_page_aligned(), "Translated physical address must be page aligned");
    }

    require(as.check_range_accessible(vaddr, size, AccessType::Read), "Range should be readable");
    require(as.check_range_accessible(vaddr, size, AccessType::Write), "Range should be writable");
    require(!as.check_range_accessible(vaddr, size, AccessType::Execute), "Range should not be executable");

    // 3. Mapping conflicting virtual range throws InvalidMapping
    bool threw_conflict = false;
    try {
        as.map(vaddr + PAGE_SIZE, 2 * PAGE_SIZE, PageFlags::Read);
    } catch (const MemoryFaultException& e) {
        threw_conflict = (e.category() == FaultCategory::InvalidMapping);
    }
    require(threw_conflict, "Conflicting virtual range mapping must throw InvalidMapping");

    // 4. Change protection on range
    as.protect(vaddr, size, PageFlags::ReadOnly);
    require(as.check_range_accessible(vaddr, size, AccessType::Read), "Range should still be readable");
    require(!as.check_range_accessible(vaddr, size, AccessType::Write), "Range should no longer be writable");

    // 5. Unmap range
    const auto free_before = phys_mem.free_pages();
    as.unmap(vaddr, size);
    const auto free_after = phys_mem.free_pages();
    require(free_after == free_before + 4, "Physical frames must be freed upon unmap");
    require(!as.check_range_accessible(vaddr, size, AccessType::Read), "Unmapped range must not be accessible");

    // 6. Direct physical mapping (map_physical)
    const auto paddr_direct = phys_mem.allocate_frames(2);
    const auto vaddr_direct = GuestVirtualAddress(0x500000);
    as.map_physical(vaddr_direct, paddr_direct, 2 * PAGE_SIZE, PageFlags::ReadExecute);
    require(as.translate(vaddr_direct, AccessType::Execute) == paddr_direct, "Direct physical translation mismatch");
    require(as.translate(vaddr_direct + PAGE_SIZE, AccessType::Execute) == paddr_direct + PAGE_SIZE, "Page 2 translation mismatch");
    as.unmap(vaddr_direct, 2 * PAGE_SIZE);
    phys_mem.free_frames(paddr_direct, 2);
}

} // namespace nexora
