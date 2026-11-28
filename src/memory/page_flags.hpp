#pragma once

#include <cstdint>
#include <string>
#include <type_traits>

namespace nexora {

enum class PageFlags : std::uint32_t {
    None    = 0,
    Read    = 1u << 0,
    Write   = 1u << 1,
    Execute = 1u << 2,
    User    = 1u << 3,
    Present = 1u << 4,
    Guard   = 1u << 5,

    // Internal management flag: frame was dynamically allocated by AddressSpace::map
    AllocatedFrame = 1u << 16,

    // Common combinations
    ReadOnly          = Read | Present,
    ReadWrite         = Read | Write | Present,
    ExecuteOnly       = Execute | Present,
    ReadExecute       = Read | Execute | Present,
    ReadWriteExecute  = Read | Write | Execute | Present,
    GuardPage         = Guard | Present
};

[[nodiscard]] constexpr PageFlags operator|(PageFlags lhs, PageFlags rhs) noexcept {
    return static_cast<PageFlags>(
        static_cast<std::underlying_type_t<PageFlags>>(lhs) |
        static_cast<std::underlying_type_t<PageFlags>>(rhs)
    );
}

[[nodiscard]] constexpr PageFlags operator&(PageFlags lhs, PageFlags rhs) noexcept {
    return static_cast<PageFlags>(
        static_cast<std::underlying_type_t<PageFlags>>(lhs) &
        static_cast<std::underlying_type_t<PageFlags>>(rhs)
    );
}

[[nodiscard]] constexpr PageFlags operator^(PageFlags lhs, PageFlags rhs) noexcept {
    return static_cast<PageFlags>(
        static_cast<std::underlying_type_t<PageFlags>>(lhs) ^
        static_cast<std::underlying_type_t<PageFlags>>(rhs)
    );
}

[[nodiscard]] constexpr PageFlags operator~(PageFlags flags) noexcept {
    return static_cast<PageFlags>(~static_cast<std::underlying_type_t<PageFlags>>(flags));
}

constexpr PageFlags& operator|=(PageFlags& lhs, PageFlags rhs) noexcept {
    lhs = lhs | rhs;
    return lhs;
}

constexpr PageFlags& operator&=(PageFlags& lhs, PageFlags rhs) noexcept {
    lhs = lhs & rhs;
    return lhs;
}

constexpr PageFlags& operator^=(PageFlags& lhs, PageFlags rhs) noexcept {
    lhs = lhs ^ rhs;
    return lhs;
}

[[nodiscard]] constexpr bool has_flag(PageFlags flags, PageFlags test) noexcept {
    return (flags & test) == test;
}

[[nodiscard]] inline std::string to_string(PageFlags flags) {
    std::string result;
    if (has_flag(flags, PageFlags::Read))    result += 'R'; else result += '-';
    if (has_flag(flags, PageFlags::Write))   result += 'W'; else result += '-';
    if (has_flag(flags, PageFlags::Execute)) result += 'X'; else result += '-';
    if (has_flag(flags, PageFlags::User))    result += 'U'; else result += '-';
    if (has_flag(flags, PageFlags::Present)) result += 'P'; else result += '-';
    if (has_flag(flags, PageFlags::Guard))   result += 'G'; else result += '-';
    return result;
}

} // namespace nexora
