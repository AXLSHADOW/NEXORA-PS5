#include "memory/physical_memory.hpp"
#include "memory/memory_fault.hpp"
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace nexora {

PhysicalMemory::PhysicalMemory(std::size_t capacity_bytes)
    : bytes_(align_up_page(std::max<std::size_t>(capacity_bytes, PAGE_SIZE)), 0),
      frame_bitmap_(bytes_.size() >> PAGE_SHIFT, false) {}

std::size_t PhysicalMemory::free_pages() const noexcept {
    return static_cast<std::size_t>(std::count(frame_bitmap_.begin(), frame_bitmap_.end(), false));
}

void PhysicalMemory::check_bounds(GuestPhysicalAddress paddr, std::size_t size) const {
    const auto addr = paddr.value();
    if (addr > bytes_.size() || size > (bytes_.size() - addr)) {
        throw MemoryFaultException(FaultCategory::InvalidMapping,
                                   GuestVirtualAddress(addr),
                                   size,
                                   AccessType::Read,
                                   PageFlags::None,
                                   "Physical address exceeds physical memory capacity");
    }
}

GuestPhysicalAddress PhysicalMemory::allocate_frames(std::size_t count) {
    if (count == 0) {
        throw MemoryFaultException(FaultCategory::InvalidMapping,
                                   GuestVirtualAddress(0),
                                   0,
                                   AccessType::Read,
                                   PageFlags::None,
                                   "Cannot allocate 0 physical frames");
    }

    const auto total = frame_bitmap_.size();
    if (count > total) {
        throw MemoryFaultException(FaultCategory::InvalidMapping,
                                   GuestVirtualAddress(0),
                                   count << PAGE_SHIFT,
                                   AccessType::Read,
                                   PageFlags::None,
                                   "Requested frame count exceeds total physical capacity");
    }

    std::size_t consecutive = 0;
    std::size_t start_idx = 0;

    // Linear search for consecutive free frames
    for (std::size_t i = 0; i < total; ++i) {
        if (!frame_bitmap_[i]) {
            if (consecutive == 0) start_idx = i;
            ++consecutive;
            if (consecutive == count) {
                // Found! Mark as allocated
                for (std::size_t k = 0; k < count; ++k) {
                    frame_bitmap_[start_idx + k] = true;
                }
                const auto paddr = start_idx << PAGE_SHIFT;
                // Zero out the newly allocated frames
                std::memset(&bytes_[paddr], 0, count << PAGE_SHIFT);
                return GuestPhysicalAddress(paddr);
            }
        } else {
            consecutive = 0;
        }
    }

    throw MemoryFaultException(FaultCategory::InvalidMapping,
                               GuestVirtualAddress(0),
                               count << PAGE_SHIFT,
                               AccessType::Read,
                               PageFlags::None,
                               "Physical memory exhausted; cannot allocate requested frames");
}

void PhysicalMemory::free_frames(GuestPhysicalAddress paddr, std::size_t count) {
    if (count == 0) return;
    const auto start_page = paddr.page_number().value();
    if (start_page + count > frame_bitmap_.size()) {
        throw MemoryFaultException(FaultCategory::InvalidMapping,
                                   GuestVirtualAddress(paddr.value()),
                                   count << PAGE_SHIFT,
                                   AccessType::Read,
                                   PageFlags::None,
                                   "Attempted to free physical frames out of range");
    }
    for (std::size_t i = 0; i < count; ++i) {
        frame_bitmap_[start_page + i] = false;
    }
}

std::uint8_t PhysicalMemory::read8(GuestPhysicalAddress paddr) const {
    check_bounds(paddr, 1);
    return bytes_[static_cast<std::size_t>(paddr.value())];
}

std::uint16_t PhysicalMemory::read16(GuestPhysicalAddress paddr) const {
    check_bounds(paddr, 2);
    const auto offset = static_cast<std::size_t>(paddr.value());
    return static_cast<std::uint16_t>(bytes_[offset]) |
          (static_cast<std::uint16_t>(bytes_[offset + 1]) << 8);
}

std::uint32_t PhysicalMemory::read32(GuestPhysicalAddress paddr) const {
    check_bounds(paddr, 4);
    const auto offset = static_cast<std::size_t>(paddr.value());
    std::uint32_t val = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        val |= static_cast<std::uint32_t>(bytes_[offset + i]) << (i * 8);
    }
    return val;
}

std::uint64_t PhysicalMemory::read64(GuestPhysicalAddress paddr) const {
    check_bounds(paddr, 8);
    const auto offset = static_cast<std::size_t>(paddr.value());
    std::uint64_t val = 0;
    for (std::size_t i = 0; i < 8; ++i) {
        val |= static_cast<std::uint64_t>(bytes_[offset + i]) << (i * 8);
    }
    return val;
}

void PhysicalMemory::write8(GuestPhysicalAddress paddr, std::uint8_t value) {
    check_bounds(paddr, 1);
    bytes_[static_cast<std::size_t>(paddr.value())] = value;
}

void PhysicalMemory::write16(GuestPhysicalAddress paddr, std::uint16_t value) {
    check_bounds(paddr, 2);
    const auto offset = static_cast<std::size_t>(paddr.value());
    bytes_[offset] = static_cast<std::uint8_t>(value & 0xFF);
    bytes_[offset + 1] = static_cast<std::uint8_t>((value >> 8) & 0xFF);
}

void PhysicalMemory::write32(GuestPhysicalAddress paddr, std::uint32_t value) {
    check_bounds(paddr, 4);
    const auto offset = static_cast<std::size_t>(paddr.value());
    for (std::size_t i = 0; i < 4; ++i) {
        bytes_[offset + i] = static_cast<std::uint8_t>((value >> (i * 8)) & 0xFF);
    }
}

void PhysicalMemory::write64(GuestPhysicalAddress paddr, std::uint64_t value) {
    check_bounds(paddr, 8);
    const auto offset = static_cast<std::size_t>(paddr.value());
    for (std::size_t i = 0; i < 8; ++i) {
        bytes_[offset + i] = static_cast<std::uint8_t>((value >> (i * 8)) & 0xFF);
    }
}

std::span<const std::uint8_t> PhysicalMemory::get_span(GuestPhysicalAddress paddr, std::size_t size) const {
    check_bounds(paddr, size);
    return {&bytes_[static_cast<std::size_t>(paddr.value())], size};
}

std::span<std::uint8_t> PhysicalMemory::get_span(GuestPhysicalAddress paddr, std::size_t size) {
    check_bounds(paddr, size);
    return {&bytes_[static_cast<std::size_t>(paddr.value())], size};
}

void PhysicalMemory::reset() {
    std::fill(bytes_.begin(), bytes_.end(), static_cast<std::uint8_t>(0));
    std::fill(frame_bitmap_.begin(), frame_bitmap_.end(), false);
    next_frame_search_index_ = 0;
}

} // namespace nexora
