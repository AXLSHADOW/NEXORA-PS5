#pragma once

#include "memory/address.hpp"
#include "memory/page.hpp"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace nexora {

class PhysicalMemory {
public:
    explicit PhysicalMemory(std::size_t capacity_bytes = 64 * 1024 * 1024); // Default 64 MB
    ~PhysicalMemory() = default;

    PhysicalMemory(const PhysicalMemory&) = delete;
    PhysicalMemory& operator=(const PhysicalMemory&) = delete;
    PhysicalMemory(PhysicalMemory&&) noexcept = default;
    PhysicalMemory& operator=(PhysicalMemory&&) noexcept = default;

    [[nodiscard]] std::size_t capacity() const noexcept { return bytes_.size(); }
    [[nodiscard]] std::size_t total_pages() const noexcept { return bytes_.size() >> PAGE_SHIFT; }
    [[nodiscard]] std::size_t free_pages() const noexcept;

    // Allocate contiguous physical frames, returns starting GuestPhysicalAddress
    [[nodiscard]] GuestPhysicalAddress allocate_frames(std::size_t count);
    void free_frames(GuestPhysicalAddress paddr, std::size_t count);

    // Direct byte access with physical bounds checking
    [[nodiscard]] std::uint8_t read8(GuestPhysicalAddress paddr) const;
    [[nodiscard]] std::uint16_t read16(GuestPhysicalAddress paddr) const;
    [[nodiscard]] std::uint32_t read32(GuestPhysicalAddress paddr) const;
    [[nodiscard]] std::uint64_t read64(GuestPhysicalAddress paddr) const;

    void write8(GuestPhysicalAddress paddr, std::uint8_t value);
    void write16(GuestPhysicalAddress paddr, std::uint16_t value);
    void write32(GuestPhysicalAddress paddr, std::uint32_t value);
    void write64(GuestPhysicalAddress paddr, std::uint64_t value);

    [[nodiscard]] std::span<const std::uint8_t> get_span(GuestPhysicalAddress paddr, std::size_t size) const;
    [[nodiscard]] std::span<std::uint8_t> get_span(GuestPhysicalAddress paddr, std::size_t size);

    void reset();

private:
    void check_bounds(GuestPhysicalAddress paddr, std::size_t size) const;

    std::vector<std::uint8_t> bytes_;
    std::vector<bool> frame_bitmap_; // true = allocated, false = free
    std::size_t next_frame_search_index_{0};
};

} // namespace nexora
