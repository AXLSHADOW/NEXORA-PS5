#include "memory/page_table.hpp"
#include "memory/memory_fault.hpp"

namespace nexora {

namespace {
constexpr std::size_t pml4_index(std::uint64_t addr) noexcept {
    return static_cast<std::size_t>((addr >> 39) & 0x1FF);
}

constexpr std::size_t pdpt_index(std::uint64_t addr) noexcept {
    return static_cast<std::size_t>((addr >> 30) & 0x1FF);
}

constexpr std::size_t pd_index(std::uint64_t addr) noexcept {
    return static_cast<std::size_t>((addr >> 21) & 0x1FF);
}

constexpr std::size_t pt_index(std::uint64_t addr) noexcept {
    return static_cast<std::size_t>((addr >> 12) & 0x1FF);
}
} // namespace

PageTable::PageTable() : root_(std::make_unique<Level4_PML4>()) {}
PageTable::~PageTable() = default;

PageTable::PageTable(PageTable&&) noexcept = default;
PageTable& PageTable::operator=(PageTable&&) noexcept = default;

void PageTable::map_page(GuestVirtualAddress vaddr, GuestPhysicalAddress paddr, PageFlags flags) {
    if (!vaddr.is_page_aligned()) {
        throw MemoryFaultException(FaultCategory::MisalignedMapping,
                                   vaddr,
                                   PAGE_SIZE,
                                   AccessType::Write,
                                   flags,
                                   "Virtual address for map_page must be 4KB page aligned");
    }
    if (!paddr.is_page_aligned()) {
        throw MemoryFaultException(FaultCategory::MisalignedMapping,
                                   vaddr,
                                   PAGE_SIZE,
                                   AccessType::Write,
                                   flags,
                                   "Physical address for map_page must be 4KB page aligned");
    }

    const auto raw_addr = vaddr.value();
    const auto l4_idx = pml4_index(raw_addr);
    const auto l3_idx = pdpt_index(raw_addr);
    const auto l2_idx = pd_index(raw_addr);
    const auto l1_idx = pt_index(raw_addr);

    if (!root_) root_ = std::make_unique<Level4_PML4>();

    if (!root_->pdpts[l4_idx]) {
        root_->pdpts[l4_idx] = std::make_unique<Level3_PDPT>();
        ++root_->active_count;
    }
    auto& pdpt = root_->pdpts[l4_idx];

    if (!pdpt->directories[l3_idx]) {
        pdpt->directories[l3_idx] = std::make_unique<Level2_PD>();
        ++pdpt->active_count;
    }
    auto& pd = pdpt->directories[l3_idx];

    if (!pd->tables[l2_idx]) {
        pd->tables[l2_idx] = std::make_unique<Level1_PT>();
        ++pd->active_count;
    }
    auto& pt = pd->tables[l2_idx];

    auto& entry = pt->entries[l1_idx];
    if (entry.present) {
        throw MemoryFaultException(FaultCategory::InvalidMapping,
                                   vaddr,
                                   PAGE_SIZE,
                                   AccessType::Write,
                                   flags,
                                   "Virtual page is already mapped; cannot overwrite mapping without unmapping first");
    }

    entry.physical_address = paddr;
    entry.flags = flags | PageFlags::Present;
    entry.present = true;
    ++pt->active_count;
    ++mapped_pages_;
}

void PageTable::unmap_page(GuestVirtualAddress vaddr) {
    if (!vaddr.is_page_aligned()) {
        throw MemoryFaultException(FaultCategory::MisalignedMapping,
                                   vaddr,
                                   PAGE_SIZE,
                                   AccessType::Write,
                                   PageFlags::None,
                                   "Virtual address for unmap_page must be 4KB page aligned");
    }

    const auto raw_addr = vaddr.value();
    const auto l4_idx = pml4_index(raw_addr);
    const auto l3_idx = pdpt_index(raw_addr);
    const auto l2_idx = pd_index(raw_addr);
    const auto l1_idx = pt_index(raw_addr);

    if (!root_ || !root_->pdpts[l4_idx]) {
        throw MemoryFaultException(FaultCategory::UnmappedAddress,
                                   vaddr,
                                   PAGE_SIZE,
                                   AccessType::Write,
                                   PageFlags::None,
                                   "Attempted to unmap unmapped address");
    }
    auto& pdpt = root_->pdpts[l4_idx];

    if (!pdpt->directories[l3_idx]) {
        throw MemoryFaultException(FaultCategory::UnmappedAddress,
                                   vaddr,
                                   PAGE_SIZE,
                                   AccessType::Write,
                                   PageFlags::None,
                                   "Attempted to unmap unmapped address");
    }
    auto& pd = pdpt->directories[l3_idx];

    if (!pd->tables[l2_idx]) {
        throw MemoryFaultException(FaultCategory::UnmappedAddress,
                                   vaddr,
                                   PAGE_SIZE,
                                   AccessType::Write,
                                   PageFlags::None,
                                   "Attempted to unmap unmapped address");
    }
    auto& pt = pd->tables[l2_idx];

    auto& entry = pt->entries[l1_idx];
    if (!entry.present) {
        throw MemoryFaultException(FaultCategory::UnmappedAddress,
                                   vaddr,
                                   PAGE_SIZE,
                                   AccessType::Write,
                                   PageFlags::None,
                                   "Attempted to unmap unmapped address");
    }

    entry.physical_address = GuestPhysicalAddress(0);
    entry.flags = PageFlags::None;
    entry.present = false;
    --pt->active_count;
    --mapped_pages_;

    // Prune empty table structures
    if (pt->active_count == 0) {
        pd->tables[l2_idx].reset();
        --pd->active_count;
        if (pd->active_count == 0) {
            pdpt->directories[l3_idx].reset();
            --pdpt->active_count;
            if (pdpt->active_count == 0) {
                root_->pdpts[l4_idx].reset();
                --root_->active_count;
            }
        }
    }
}

void PageTable::protect_page(GuestVirtualAddress vaddr, PageFlags flags) {
    if (!vaddr.is_page_aligned()) {
        throw MemoryFaultException(FaultCategory::MisalignedMapping,
                                   vaddr,
                                   PAGE_SIZE,
                                   AccessType::Write,
                                   flags,
                                   "Virtual address for protect_page must be 4KB page aligned");
    }

    const auto raw_addr = vaddr.value();
    const auto l4_idx = pml4_index(raw_addr);
    const auto l3_idx = pdpt_index(raw_addr);
    const auto l2_idx = pd_index(raw_addr);
    const auto l1_idx = pt_index(raw_addr);

    if (!root_ || !root_->pdpts[l4_idx]) {
        throw MemoryFaultException(FaultCategory::UnmappedAddress,
                                   vaddr,
                                   PAGE_SIZE,
                                   AccessType::Write,
                                   flags,
                                   "Cannot change protection on unmapped page");
    }
    const auto& pdpt = root_->pdpts[l4_idx];
    if (!pdpt->directories[l3_idx]) {
        throw MemoryFaultException(FaultCategory::UnmappedAddress,
                                   vaddr,
                                   PAGE_SIZE,
                                   AccessType::Write,
                                   flags,
                                   "Cannot change protection on unmapped page");
    }
    const auto& pd = pdpt->directories[l3_idx];
    if (!pd->tables[l2_idx]) {
        throw MemoryFaultException(FaultCategory::UnmappedAddress,
                                   vaddr,
                                   PAGE_SIZE,
                                   AccessType::Write,
                                   flags,
                                   "Cannot change protection on unmapped page");
    }
    auto& pt = pd->tables[l2_idx];

    auto& entry = pt->entries[l1_idx];
    if (!entry.present) {
        throw MemoryFaultException(FaultCategory::UnmappedAddress,
                                   vaddr,
                                   PAGE_SIZE,
                                   AccessType::Write,
                                   flags,
                                   "Cannot change protection on unmapped page");
    }

    entry.flags = flags | PageFlags::Present;
}

std::optional<PageTableEntry> PageTable::lookup(GuestVirtualAddress vaddr) const noexcept {
    const auto raw_addr = vaddr.value();
    const auto l4_idx = pml4_index(raw_addr);
    const auto l3_idx = pdpt_index(raw_addr);
    const auto l2_idx = pd_index(raw_addr);
    const auto l1_idx = pt_index(raw_addr);

    if (!root_) return std::nullopt;
    const auto& pdpt = root_->pdpts[l4_idx];
    if (!pdpt) return std::nullopt;
    const auto& pd = pdpt->directories[l3_idx];
    if (!pd) return std::nullopt;
    const auto& pt = pd->tables[l2_idx];
    if (!pt) return std::nullopt;

    const auto& entry = pt->entries[l1_idx];
    if (!entry.present) return std::nullopt;

    return entry;
}

bool PageTable::is_mapped(GuestVirtualAddress vaddr) const noexcept {
    return lookup(vaddr).has_value();
}

void PageTable::clear() noexcept {
    root_ = std::make_unique<Level4_PML4>();
    mapped_pages_ = 0;
}

} // namespace nexora
