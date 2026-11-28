#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>

namespace nexora {

inline constexpr std::size_t PAGE_SIZE = 4096;
inline constexpr std::size_t PAGE_SHIFT = 12;
inline constexpr std::uint64_t PAGE_MASK = PAGE_SIZE - 1;
inline constexpr std::uint64_t PAGE_FRAME_MASK = ~PAGE_MASK;

[[nodiscard]] constexpr bool is_page_aligned(std::uint64_t address) noexcept {
    return (address & PAGE_MASK) == 0;
}

[[nodiscard]] constexpr std::uint64_t align_down_page(std::uint64_t address) noexcept {
    return address & PAGE_FRAME_MASK;
}

[[nodiscard]] constexpr std::uint64_t align_up_page(std::uint64_t address) noexcept {
    if (address > (std::numeric_limits<std::uint64_t>::max() - PAGE_MASK)) {
        return address & PAGE_FRAME_MASK;
    }
    return (address + PAGE_MASK) & PAGE_FRAME_MASK;
}

[[nodiscard]] constexpr std::uint64_t page_count_for_bytes(std::uint64_t size) noexcept {
    if (size > (std::numeric_limits<std::uint64_t>::max() - PAGE_MASK)) {
        return (std::numeric_limits<std::uint64_t>::max() >> PAGE_SHIFT) + 1;
    }
    return (size + PAGE_MASK) >> PAGE_SHIFT;
}

} // namespace nexora
