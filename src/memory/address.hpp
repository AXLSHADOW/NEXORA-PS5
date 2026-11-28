#pragma once

#include "memory/page.hpp"
#include <compare>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>

namespace nexora {

class PageNumber {
public:
    explicit constexpr PageNumber(std::uint64_t number = 0) noexcept : number_(number) {}

    [[nodiscard]] constexpr std::uint64_t value() const noexcept { return number_; }

    constexpr auto operator<=>(const PageNumber&) const noexcept = default;

    constexpr PageNumber& operator++() noexcept {
        ++number_;
        return *this;
    }

    constexpr PageNumber operator++(int) noexcept {
        PageNumber tmp = *this;
        ++number_;
        return tmp;
    }

    constexpr PageNumber operator+(std::uint64_t offset) const noexcept {
        return PageNumber(number_ + offset);
    }

private:
    std::uint64_t number_{0};
};

class PageOffset {
public:
    explicit constexpr PageOffset(std::uint32_t offset = 0) noexcept : offset_(offset & static_cast<std::uint32_t>(PAGE_MASK)) {}

    [[nodiscard]] constexpr std::uint32_t value() const noexcept { return offset_; }

    constexpr auto operator<=>(const PageOffset&) const noexcept = default;

private:
    std::uint32_t offset_{0};
};

class GuestPhysicalAddress;

class GuestVirtualAddress {
public:
    explicit constexpr GuestVirtualAddress(std::uint64_t addr = 0) noexcept : address_(addr) {}

    [[nodiscard]] constexpr std::uint64_t value() const noexcept { return address_; }

    [[nodiscard]] constexpr PageNumber page_number() const noexcept {
        return PageNumber(address_ >> PAGE_SHIFT);
    }

    [[nodiscard]] constexpr PageOffset page_offset() const noexcept {
        return PageOffset(static_cast<std::uint32_t>(address_ & PAGE_MASK));
    }

    [[nodiscard]] constexpr bool is_page_aligned() const noexcept {
        return nexora::is_page_aligned(address_);
    }

    [[nodiscard]] constexpr bool is_canonical() const noexcept {
        // In 48-bit canonical addressing, bits [63:47] must be all 0 or all 1
        const auto upper = address_ >> 47;
        return upper == 0 || upper == 0x1FFFF;
    }

    constexpr auto operator<=>(const GuestVirtualAddress&) const noexcept = default;

    constexpr GuestVirtualAddress operator+(std::uint64_t offset) const noexcept {
        return GuestVirtualAddress(address_ + offset);
    }

    constexpr GuestVirtualAddress operator-(std::uint64_t offset) const noexcept {
        return GuestVirtualAddress(address_ - offset);
    }

    constexpr std::uint64_t operator-(const GuestVirtualAddress& other) const noexcept {
        return address_ - other.address_;
    }

    constexpr GuestVirtualAddress& operator+=(std::uint64_t offset) noexcept {
        address_ += offset;
        return *this;
    }

    constexpr GuestVirtualAddress& operator-=(std::uint64_t offset) noexcept {
        address_ -= offset;
        return *this;
    }

private:
    std::uint64_t address_{0};
};

class GuestPhysicalAddress {
public:
    explicit constexpr GuestPhysicalAddress(std::uint64_t addr = 0) noexcept : address_(addr) {}

    [[nodiscard]] constexpr std::uint64_t value() const noexcept { return address_; }

    [[nodiscard]] constexpr PageNumber page_number() const noexcept {
        return PageNumber(address_ >> PAGE_SHIFT);
    }

    [[nodiscard]] constexpr PageOffset page_offset() const noexcept {
        return PageOffset(static_cast<std::uint32_t>(address_ & PAGE_MASK));
    }

    [[nodiscard]] constexpr bool is_page_aligned() const noexcept {
        return nexora::is_page_aligned(address_);
    }

    constexpr auto operator<=>(const GuestPhysicalAddress&) const noexcept = default;

    constexpr GuestPhysicalAddress operator+(std::uint64_t offset) const noexcept {
        return GuestPhysicalAddress(address_ + offset);
    }

    constexpr GuestPhysicalAddress operator-(std::uint64_t offset) const noexcept {
        return GuestPhysicalAddress(address_ - offset);
    }

    constexpr std::uint64_t operator-(const GuestPhysicalAddress& other) const noexcept {
        return address_ - other.address_;
    }

    constexpr GuestPhysicalAddress& operator+=(std::uint64_t offset) noexcept {
        address_ += offset;
        return *this;
    }

    constexpr GuestPhysicalAddress& operator-=(std::uint64_t offset) noexcept {
        address_ -= offset;
        return *this;
    }

private:
    std::uint64_t address_{0};
};

} // namespace nexora
