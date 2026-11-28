#pragma once

#include "memory/address.hpp"
#include "memory/page.hpp"
#include "memory/page_flags.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

namespace nexora {

struct PageTableEntry {
    GuestPhysicalAddress physical_address{0};
    PageFlags flags{PageFlags::None};
    bool present{false};
};

class PageTable {
public:
    PageTable();
    ~PageTable();

    PageTable(const PageTable&) = delete;
    PageTable& operator=(const PageTable&) = delete;
    PageTable(PageTable&&) noexcept;
    PageTable& operator=(PageTable&&) noexcept;

    // Map a single 4KB page
    void map_page(GuestVirtualAddress vaddr, GuestPhysicalAddress paddr, PageFlags flags);

    // Unmap a single 4KB page
    void unmap_page(GuestVirtualAddress vaddr);

    // Update protection flags of a mapped page
    void protect_page(GuestVirtualAddress vaddr, PageFlags flags);

    // Look up translation for a virtual address
    [[nodiscard]] std::optional<PageTableEntry> lookup(GuestVirtualAddress vaddr) const noexcept;

    // Check if virtual page is mapped
    [[nodiscard]] bool is_mapped(GuestVirtualAddress vaddr) const noexcept;

    // Total count of mapped 4KB pages
    [[nodiscard]] std::size_t mapped_page_count() const noexcept { return mapped_pages_; }

    template <typename F>
    void for_each_entry(F&& func) const {
        if (!root_) return;
        for (std::size_t i4 = 0; i4 < 512; ++i4) {
            const auto& pdpt = root_->pdpts[i4];
            if (!pdpt) continue;
            for (std::size_t i3 = 0; i3 < 512; ++i3) {
                const auto& pd = pdpt->directories[i3];
                if (!pd) continue;
                for (std::size_t i2 = 0; i2 < 512; ++i2) {
                    const auto& pt = pd->tables[i2];
                    if (!pt) continue;
                    for (std::size_t i1 = 0; i1 < 512; ++i1) {
                        const auto& entry = pt->entries[i1];
                        if (entry.present) {
                            func(entry);
                        }
                    }
                }
            }
        }
    }

    void clear() noexcept;

private:
    struct Level1_PT {
        std::array<PageTableEntry, 512> entries{};
        std::size_t active_count{0};
    };

    struct Level2_PD {
        std::array<std::unique_ptr<Level1_PT>, 512> tables{};
        std::size_t active_count{0};
    };

    struct Level3_PDPT {
        std::array<std::unique_ptr<Level2_PD>, 512> directories{};
        std::size_t active_count{0};
    };

    struct Level4_PML4 {
        std::array<std::unique_ptr<Level3_PDPT>, 512> pdpts{};
        std::size_t active_count{0};
    };

    std::unique_ptr<Level4_PML4> root_;
    std::size_t mapped_pages_{0};
};

} // namespace nexora
