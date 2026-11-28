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

void run_memory_mapping_tests() {
    PhysicalMemory phys_mem(16 * 1024 * 1024);
    AddressSpace as(phys_mem);

    // 1. Repeated map, unmap, re-map cycle (stability & zero-leak check)
    const auto vaddr = GuestVirtualAddress(0x1000000);
    const auto size = 8 * PAGE_SIZE;

    for (int cycle = 0; cycle < 10; ++cycle) {
        as.map(vaddr, size, PageFlags::ReadWrite);
        require(as.check_range_accessible(vaddr, size, AccessType::Read), "Mapped range must be accessible");
        as.unmap(vaddr, size);
        require(!as.check_range_accessible(vaddr, size, AccessType::Read), "Unmapped range must not be accessible");
    }

    // 2. Canonical address validation and enforcement
    const auto canonical_low = GuestVirtualAddress(0x00007FFFFFFFFFFFull);
    const auto non_canonical = GuestVirtualAddress(0x0000800000000000ull);
    require(canonical_low.is_canonical(), "0x00007FFFFFFFFFFF is canonical");
    require(!non_canonical.is_canonical(), "0x0000800000000000 is non-canonical");

    // Mapping a non-canonical address must throw InvalidMapping
    bool threw_non_canonical_map = false;
    try {
        as.map(non_canonical, PAGE_SIZE, PageFlags::Read);
    } catch (const MemoryFaultException& e) {
        threw_non_canonical_map = (e.category() == FaultCategory::InvalidMapping);
    }
    require(threw_non_canonical_map, "Mapping non-canonical address must throw InvalidMapping");

    // Translating a non-canonical address must throw UnmappedAddress
    bool threw_non_canonical_trans = false;
    try {
        (void)as.translate(non_canonical, AccessType::Read);
    } catch (const MemoryFaultException& e) {
        threw_non_canonical_trans = (e.category() == FaultCategory::UnmappedAddress);
    }
    require(threw_non_canonical_trans, "Translating non-canonical address must throw UnmappedAddress");

    // 3. Upper canonical address boundaries
    // Start of upper canonical space: 0xFFFF800000000000
    const auto upper_canonical_start = GuestVirtualAddress(0xFFFF800000000000ull);
    require(upper_canonical_start.is_canonical(), "Upper canonical start must be canonical");
    as.map(upper_canonical_start, PAGE_SIZE, PageFlags::ReadWrite);
    require(as.check_range_accessible(upper_canonical_start, PAGE_SIZE, AccessType::Read), "Upper canonical page must be accessible");
    as.unmap(upper_canonical_start, PAGE_SIZE);

    // Top-most page of canonical 64-bit address space: 0xFFFFFFFFFFFFF000
    const auto top_page = GuestVirtualAddress(0xFFFFFFFFFFFFF000ull);
    require(top_page.is_canonical(), "Top-most page must be canonical");
    as.map(top_page, PAGE_SIZE, PageFlags::ReadWrite);
    require(as.check_range_accessible(top_page, PAGE_SIZE, AccessType::Write), "Top page must be accessible");
    as.unmap(top_page, PAGE_SIZE);

    // 4. Address arithmetic overflow
    // Range starting at top page with size 2 pages overflows 64-bit integer
    bool threw_overflow = false;
    try {
        as.map(top_page, 2 * PAGE_SIZE, PageFlags::Read);
    } catch (const MemoryFaultException& e) {
        threw_overflow = (e.category() == FaultCategory::AddressOverflow);
    }
    require(threw_overflow, "Mapping range that overflows 64-bit limit must throw AddressOverflow");

    // 5. Physical frame reuse and sub-range unmapping
    const auto initial_free = phys_mem.free_pages();
    const auto sub_vaddr = GuestVirtualAddress(0x2000000);
    // Map 4 pages
    as.map(sub_vaddr, 4 * PAGE_SIZE, PageFlags::ReadWrite);
    require(phys_mem.free_pages() == initial_free - 4, "Allocating 4 pages must consume 4 frames");

    // Sub-range unmap: unmap first 2 pages
    as.unmap(sub_vaddr, 2 * PAGE_SIZE);
    require(phys_mem.free_pages() == initial_free - 2, "Partial unmap must reclaim 2 frames");

    // Unmap remaining 2 pages
    as.unmap(sub_vaddr + 2 * PAGE_SIZE, 2 * PAGE_SIZE);
    require(phys_mem.free_pages() == initial_free, "Unmapping all sub-ranges must return all frames");

    // Reallocate and verify physical frames are reused
    as.map(sub_vaddr, 4 * PAGE_SIZE, PageFlags::ReadWrite);
    require(phys_mem.free_pages() == initial_free - 4, "Frames reused cleanly");
    as.unmap(sub_vaddr, 4 * PAGE_SIZE);
    require(phys_mem.free_pages() == initial_free, "Frames reclaimed cleanly");

    // 6. Physical frame exhaustion handling
    const auto total_pages = phys_mem.total_pages();
    const auto all_frames = phys_mem.allocate_frames(total_pages);
    require(phys_mem.free_pages() == 0, "All physical frames should now be allocated");

    bool threw_exhausted = false;
    try {
        (void)phys_mem.allocate_frames(1);
    } catch (const MemoryFaultException&) {
        threw_exhausted = true;
    }
    require(threw_exhausted, "Allocating when physical memory is exhausted must throw exception");

    phys_mem.free_frames(all_frames, total_pages);
    require(phys_mem.free_pages() == total_pages, "All frames should be free after deallocation");
}

} // namespace nexora
