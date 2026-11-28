#pragma once

#include "memory/address.hpp"
#include "memory/memory_fault.hpp"
#include "memory/page.hpp"
#include "memory/page_flags.hpp"
#include "memory/page_table.hpp"
#include "memory/physical_memory.hpp"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace nexora {

class AddressSpace {
public:
    explicit AddressSpace(PhysicalMemory& phys_mem);
    ~AddressSpace() = default;

    AddressSpace(const AddressSpace&) = delete;
    AddressSpace& operator=(const AddressSpace&) = delete;
    AddressSpace(AddressSpace&&) noexcept = default;
    AddressSpace& operator=(AddressSpace&&) noexcept = default;

    // Map a range of virtual memory backed by newly allocated physical memory frames
    void map(GuestVirtualAddress vaddr, std::size_t size, PageFlags flags);

    // Map a range of virtual memory directly to specific physical memory addresses
    void map_physical(GuestVirtualAddress vaddr, GuestPhysicalAddress paddr, std::size_t size, PageFlags flags);

    // Unmap a virtual range
    void unmap(GuestVirtualAddress vaddr, std::size_t size);

    // Change protection flags for a virtual range
    void protect(GuestVirtualAddress vaddr, std::size_t size, PageFlags flags);

    // Translates a virtual address to physical address, validating access permissions
    [[nodiscard]] GuestPhysicalAddress translate(GuestVirtualAddress vaddr,
                                                 AccessType access,
                                                 std::size_t access_size = 1) const;

    // Check if an entire virtual range is mapped and accessible for the given access type
    [[nodiscard]] bool check_range_accessible(GuestVirtualAddress vaddr,
                                              std::size_t size,
                                              AccessType access) const noexcept;

    [[nodiscard]] const PageTable& page_table() const noexcept { return page_table_; }
    [[nodiscard]] PageTable& page_table() noexcept { return page_table_; }

    [[nodiscard]] const PhysicalMemory& physical_memory() const noexcept { return phys_mem_; }
    [[nodiscard]] PhysicalMemory& physical_memory() noexcept { return phys_mem_; }

    void clear();

private:
    void validate_range(GuestVirtualAddress vaddr, std::size_t size) const;

    PhysicalMemory& phys_mem_;
    PageTable page_table_;
};

} // namespace nexora
