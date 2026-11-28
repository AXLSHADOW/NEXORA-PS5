#include "memory/address_space.hpp"
#include <algorithm>

namespace nexora {

AddressSpace::AddressSpace(PhysicalMemory& phys_mem)
    : phys_mem_(phys_mem) {}

void AddressSpace::validate_range(GuestVirtualAddress vaddr, std::size_t size) const {
    if (size == 0) {
        throw MemoryFaultException(FaultCategory::InvalidMapping,
                                   vaddr,
                                   size,
                                   AccessType::Read,
                                   PageFlags::None,
                                   "Mapping size cannot be 0");
    }
    if (!vaddr.is_canonical()) {
        throw MemoryFaultException(FaultCategory::InvalidMapping,
                                   vaddr,
                                   size,
                                   AccessType::Read,
                                   PageFlags::None,
                                   "Virtual address is not in 48-bit canonical form");
    }
    if (!vaddr.is_page_aligned()) {
        throw MemoryFaultException(FaultCategory::MisalignedMapping,
                                   vaddr,
                                   size,
                                   AccessType::Read,
                                   PageFlags::None,
                                   "Virtual address must be page aligned");
    }
    if (!is_page_aligned(size)) {
        throw MemoryFaultException(FaultCategory::MisalignedMapping,
                                   vaddr,
                                   size,
                                   AccessType::Read,
                                   PageFlags::None,
                                   "Mapping size must be page aligned");
    }
    // Check for overflow
    if (vaddr.value() > (std::numeric_limits<std::uint64_t>::max() - (size - 1))) {
        throw MemoryFaultException(FaultCategory::AddressOverflow,
                                   vaddr,
                                   size,
                                   AccessType::Read,
                                   PageFlags::None,
                                   "Virtual address range overflows 64-bit integer limit");
    }
    const auto end_addr = vaddr + (size - 1);
    if (!end_addr.is_canonical()) {
        throw MemoryFaultException(FaultCategory::InvalidMapping,
                                   end_addr,
                                   size,
                                   AccessType::Read,
                                   PageFlags::None,
                                   "Virtual address range extends into non-canonical space");
    }
}

void AddressSpace::map(GuestVirtualAddress vaddr, std::size_t size, PageFlags flags) {
    validate_range(vaddr, size);
    const auto num_pages = size >> PAGE_SHIFT;

    // 1. Verify no pages are already mapped in the requested range
    for (std::size_t i = 0; i < num_pages; ++i) {
        const auto page_vaddr = vaddr + (i << PAGE_SHIFT);
        if (page_table_.is_mapped(page_vaddr)) {
            throw MemoryFaultException(FaultCategory::InvalidMapping,
                                       page_vaddr,
                                       PAGE_SIZE,
                                       AccessType::Write,
                                       flags,
                                       "Virtual address page already mapped");
        }
    }

    // 2. Allocate physical frames
    const auto paddr = phys_mem_.allocate_frames(num_pages);

    // 3. Map each page in the page table with AllocatedFrame marker
    for (std::size_t i = 0; i < num_pages; ++i) {
        const auto page_vaddr = vaddr + (i << PAGE_SHIFT);
        const auto page_paddr = paddr + (i << PAGE_SHIFT);
        page_table_.map_page(page_vaddr, page_paddr, flags | PageFlags::AllocatedFrame);
    }
}

void AddressSpace::map_physical(GuestVirtualAddress vaddr, GuestPhysicalAddress paddr, std::size_t size, PageFlags flags) {
    validate_range(vaddr, size);
    if (!paddr.is_page_aligned()) {
        throw MemoryFaultException(FaultCategory::MisalignedMapping,
                                   vaddr,
                                   size,
                                   AccessType::Write,
                                   flags,
                                   "Physical address must be page aligned");
    }

    const auto num_pages = size >> PAGE_SHIFT;

    for (std::size_t i = 0; i < num_pages; ++i) {
        const auto page_vaddr = vaddr + (i << PAGE_SHIFT);
        if (page_table_.is_mapped(page_vaddr)) {
            throw MemoryFaultException(FaultCategory::InvalidMapping,
                                       page_vaddr,
                                       PAGE_SIZE,
                                       AccessType::Write,
                                       flags,
                                       "Virtual address page already mapped");
        }
    }

    for (std::size_t i = 0; i < num_pages; ++i) {
        const auto page_vaddr = vaddr + (i << PAGE_SHIFT);
        const auto page_paddr = paddr + (i << PAGE_SHIFT);
        page_table_.map_page(page_vaddr, page_paddr, flags);
    }
}

void AddressSpace::unmap(GuestVirtualAddress vaddr, std::size_t size) {
    validate_range(vaddr, size);
    const auto num_pages = size >> PAGE_SHIFT;

    for (std::size_t i = 0; i < num_pages; ++i) {
        const auto page_vaddr = vaddr + (i << PAGE_SHIFT);
        const auto entry = page_table_.lookup(page_vaddr);
        if (!entry.has_value()) {
            throw MemoryFaultException(FaultCategory::UnmappedAddress,
                                       page_vaddr,
                                       PAGE_SIZE,
                                       AccessType::Write,
                                       PageFlags::None,
                                       "Attempted to unmap unmapped address");
        }

        if (has_flag(entry->flags, PageFlags::AllocatedFrame)) {
            phys_mem_.free_frames(entry->physical_address, 1);
        }
        page_table_.unmap_page(page_vaddr);
    }
}

void AddressSpace::protect(GuestVirtualAddress vaddr, std::size_t size, PageFlags flags) {
    validate_range(vaddr, size);
    const auto num_pages = size >> PAGE_SHIFT;

    for (std::size_t i = 0; i < num_pages; ++i) {
        const auto page_vaddr = vaddr + (i << PAGE_SHIFT);
        // Preserve AllocatedFrame flag if present
        const auto existing = page_table_.lookup(page_vaddr);
        PageFlags combined = flags;
        if (existing.has_value() && has_flag(existing->flags, PageFlags::AllocatedFrame)) {
            combined |= PageFlags::AllocatedFrame;
        }
        page_table_.protect_page(page_vaddr, combined);
    }
}

GuestPhysicalAddress AddressSpace::translate(GuestVirtualAddress vaddr, AccessType access, std::size_t access_size) const {
    if (!vaddr.is_canonical()) {
        throw MemoryFaultException(FaultCategory::UnmappedAddress,
                                   vaddr,
                                   access_size,
                                   access,
                                   PageFlags::None,
                                   "Guest virtual address is non-canonical");
    }

    const auto entry_opt = page_table_.lookup(vaddr);
    if (!entry_opt.has_value()) {
        throw MemoryFaultException(FaultCategory::UnmappedAddress,
                                   vaddr,
                                   access_size,
                                   access,
                                   PageFlags::None,
                                   "Guest virtual address is unmapped");
    }

    const auto& entry = *entry_opt;

    // Check guard page
    if (has_flag(entry.flags, PageFlags::Guard)) {
        throw MemoryFaultException(FaultCategory::GuardPageViolation,
                                   vaddr,
                                   access_size,
                                   access,
                                   entry.flags,
                                   "Access to guard page detected");
    }

    // Check access permission
    switch (access) {
        case AccessType::Read:
            if (!has_flag(entry.flags, PageFlags::Read)) {
                throw MemoryFaultException(FaultCategory::ReadViolation,
                                           vaddr,
                                           access_size,
                                           access,
                                           entry.flags,
                                           "Page lacks Read permission");
            }
            break;

        case AccessType::Write:
            if (!has_flag(entry.flags, PageFlags::Write)) {
                throw MemoryFaultException(FaultCategory::WriteViolation,
                                           vaddr,
                                           access_size,
                                           access,
                                           entry.flags,
                                           "Page lacks Write permission");
            }
            break;

        case AccessType::Execute:
            if (!has_flag(entry.flags, PageFlags::Execute)) {
                throw MemoryFaultException(FaultCategory::ExecuteViolation,
                                           vaddr,
                                           access_size,
                                           access,
                                           entry.flags,
                                           "Page lacks Execute permission");
            }
            break;
    }

    return entry.physical_address + vaddr.page_offset().value();
}

bool AddressSpace::check_range_accessible(GuestVirtualAddress vaddr, std::size_t size, AccessType access) const noexcept {
    if (size == 0) return true;
    const auto start_page = vaddr.page_number().value();
    const auto end_page = (vaddr + (size - 1)).page_number().value();

    for (std::uint64_t p = start_page; p <= end_page; ++p) {
        const auto entry = page_table_.lookup(GuestVirtualAddress(p << PAGE_SHIFT));
        if (!entry.has_value()) return false;
        if (has_flag(entry->flags, PageFlags::Guard)) return false;

        switch (access) {
            case AccessType::Read:
                if (!has_flag(entry->flags, PageFlags::Read)) return false;
                break;
            case AccessType::Write:
                if (!has_flag(entry->flags, PageFlags::Write)) return false;
                break;
            case AccessType::Execute:
                if (!has_flag(entry->flags, PageFlags::Execute)) return false;
                break;
        }
    }
    return true;
}

void AddressSpace::clear() {
    page_table_.for_each_entry([&](const PageTableEntry& entry) {
        if (has_flag(entry.flags, PageFlags::AllocatedFrame)) {
            phys_mem_.free_frames(entry.physical_address, 1);
        }
    });
    page_table_.clear();
}

} // namespace nexora
