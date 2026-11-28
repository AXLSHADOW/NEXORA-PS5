#pragma once

#include "memory/address.hpp"
#include "memory/page_flags.hpp"
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

namespace nexora {

enum class FaultCategory : std::uint8_t {
    UnmappedAddress,
    ReadViolation,
    WriteViolation,
    ExecuteViolation,
    GuardPageViolation,
    MisalignedMapping,
    InvalidMapping,
    AddressOverflow
};

enum class AccessType : std::uint8_t {
    Read,
    Write,
    Execute
};

std::string_view fault_category_name(FaultCategory category) noexcept;
std::string_view access_type_name(AccessType type) noexcept;

class MemoryFaultException : public std::runtime_error {
public:
    MemoryFaultException(FaultCategory category,
                         GuestVirtualAddress vaddr,
                         std::size_t size,
                         AccessType access,
                         PageFlags flags,
                         std::string_view detail);

    [[nodiscard]] FaultCategory category() const noexcept { return category_; }
    [[nodiscard]] GuestVirtualAddress virtual_address() const noexcept { return vaddr_; }
    [[nodiscard]] std::size_t access_size() const noexcept { return size_; }
    [[nodiscard]] AccessType access_type() const noexcept { return access_; }
    [[nodiscard]] PageFlags page_flags() const noexcept { return flags_; }

    // Legacy address accessor for backward compatibility
    [[nodiscard]] std::uint64_t address() const noexcept { return vaddr_.value(); }
    [[nodiscard]] std::size_t size() const noexcept { return size_; }

private:
    FaultCategory category_;
    GuestVirtualAddress vaddr_;
    std::size_t size_;
    AccessType access_;
    PageFlags flags_;
};

} // namespace nexora
