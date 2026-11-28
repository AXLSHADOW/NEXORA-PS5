#include "memory/page_table.hpp"
#include "memory/memory_fault.hpp"
#include <stdexcept>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
} // namespace

namespace nexora {

void run_page_table_tests() {
    PageTable pt;
    require(pt.mapped_page_count() == 0, "Initial page table must have 0 mapped pages");

    // 1. Map single 4KB page
    const auto vaddr1 = GuestVirtualAddress(0x400000);
    const auto paddr1 = GuestPhysicalAddress(0x10000);
    pt.map_page(vaddr1, paddr1, PageFlags::ReadWrite);
    require(pt.mapped_page_count() == 1, "Mapped page count should be 1");
    require(pt.is_mapped(vaddr1), "Page 0x400000 must be mapped");

    // 2. Lookup translated page
    auto entry_opt = pt.lookup(vaddr1);
    require(entry_opt.has_value(), "Lookup must succeed for mapped page");
    require(entry_opt->physical_address == paddr1, "Physical address must match");
    require(has_flag(entry_opt->flags, PageFlags::Read), "Read flag must be present");
    require(has_flag(entry_opt->flags, PageFlags::Write), "Write flag must be present");

    // 3. Unmapped lookup returns nullopt
    require(!pt.lookup(GuestVirtualAddress(0x500000)).has_value(), "Unmapped page lookup must return nullopt");

    // 4. Misaligned virtual mapping throws MisalignedMapping
    bool threw_misaligned_v = false;
    try {
        pt.map_page(GuestVirtualAddress(0x400100), paddr1, PageFlags::Read);
    } catch (const MemoryFaultException& e) {
        threw_misaligned_v = (e.category() == FaultCategory::MisalignedMapping);
    }
    require(threw_misaligned_v, "Misaligned virtual address must throw MisalignedMapping");

    // 5. Misaligned physical mapping throws MisalignedMapping
    bool threw_misaligned_p = false;
    try {
        pt.map_page(GuestVirtualAddress(0x600000), GuestPhysicalAddress(0x10008), PageFlags::Read);
    } catch (const MemoryFaultException& e) {
        threw_misaligned_p = (e.category() == FaultCategory::MisalignedMapping);
    }
    require(threw_misaligned_p, "Misaligned physical address must throw MisalignedMapping");

    // 6. Overwrite mapping without unmapping throws InvalidMapping
    bool threw_conflict = false;
    try {
        pt.map_page(vaddr1, GuestPhysicalAddress(0x20000), PageFlags::Read);
    } catch (const MemoryFaultException& e) {
        threw_conflict = (e.category() == FaultCategory::InvalidMapping);
    }
    require(threw_conflict, "Overwriting existing mapping without unmapping must throw InvalidMapping");

    // 7. Protect page updates flags
    pt.protect_page(vaddr1, PageFlags::ReadOnly);
    auto updated = pt.lookup(vaddr1);
    require(updated.has_value(), "Page must remain mapped after protection change");
    require(has_flag(updated->flags, PageFlags::Read), "Read flag should be set");
    require(!has_flag(updated->flags, PageFlags::Write), "Write flag should be cleared");

    // 8. Protect unmapped page throws UnmappedAddress
    bool threw_protect_unmapped = false;
    try {
        pt.protect_page(GuestVirtualAddress(0x800000), PageFlags::ReadOnly);
    } catch (const MemoryFaultException& e) {
        threw_protect_unmapped = (e.category() == FaultCategory::UnmappedAddress);
    }
    require(threw_protect_unmapped, "Protecting unmapped page must throw UnmappedAddress");

    // 9. Unmap page
    pt.unmap_page(vaddr1);
    require(pt.mapped_page_count() == 0, "Mapped page count should be 0 after unmap");
    require(!pt.is_mapped(vaddr1), "Page must no longer be mapped");

    // 10. Unmapping unmapped page throws UnmappedAddress
    bool threw_unmap_unmapped = false;
    try {
        pt.unmap_page(vaddr1);
    } catch (const MemoryFaultException& e) {
        threw_unmap_unmapped = (e.category() == FaultCategory::UnmappedAddress);
    }
    require(threw_unmap_unmapped, "Unmapping unmapped page must throw UnmappedAddress");

    // 11. Multi-level hierarchy: Map pages in distant PML4 / PDPT slots
    const auto high_vaddr = GuestVirtualAddress(0x0000700000000000ull);
    pt.map_page(high_vaddr, GuestPhysicalAddress(0x30000), PageFlags::ReadWrite);
    require(pt.is_mapped(high_vaddr), "High canonical page must be mapped");
    require(pt.lookup(high_vaddr)->physical_address == GuestPhysicalAddress(0x30000), "Physical address must match");
    pt.unmap_page(high_vaddr);
    require(!pt.is_mapped(high_vaddr), "High canonical page unmapped successfully");
}

} // namespace nexora
