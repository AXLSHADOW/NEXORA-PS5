#include "memory/memory_fault.hpp"
#include <cstdio>

namespace nexora {

namespace {
std::string format_hex(std::uint64_t val) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "0x%016llX", static_cast<unsigned long long>(val));
    return buf;
}

std::string build_fault_message(FaultCategory category,
                                GuestVirtualAddress vaddr,
                                std::size_t size,
                                AccessType access,
                                PageFlags flags,
                                std::string_view detail) {
    std::string msg;
    msg.reserve(256);
    msg += "[NEXORA MEMORY FAULT]\nType: ";
    msg += fault_category_name(category);
    msg += "\nVirtual Address: ";
    msg += format_hex(vaddr.value());
    msg += "\nAccess: ";
    msg += access_type_name(access);
    msg += " (size: " + std::to_string(size) + ")\nFlags: ";
    msg += to_string(flags);
    msg += "\nReason: ";
    msg += detail;
    return msg;
}
} // namespace

std::string_view fault_category_name(FaultCategory category) noexcept {
    switch (category) {
        case FaultCategory::UnmappedAddress:     return "UnmappedAddress";
        case FaultCategory::ReadViolation:       return "ReadViolation";
        case FaultCategory::WriteViolation:      return "WriteViolation";
        case FaultCategory::ExecuteViolation:    return "ExecuteViolation";
        case FaultCategory::GuardPageViolation:  return "GuardPageViolation";
        case FaultCategory::MisalignedMapping:   return "MisalignedMapping";
        case FaultCategory::InvalidMapping:      return "InvalidMapping";
        case FaultCategory::AddressOverflow:     return "AddressOverflow";
    }
    return "UnknownFault";
}

std::string_view access_type_name(AccessType type) noexcept {
    switch (type) {
        case AccessType::Read:    return "Read";
        case AccessType::Write:   return "Write";
        case AccessType::Execute: return "Execute";
    }
    return "UnknownAccess";
}

MemoryFaultException::MemoryFaultException(FaultCategory category,
                                           GuestVirtualAddress vaddr,
                                           std::size_t size,
                                           AccessType access,
                                           PageFlags flags,
                                           std::string_view detail)
    : std::runtime_error(build_fault_message(category, vaddr, size, access, flags, detail)),
      category_(category),
      vaddr_(vaddr),
      size_(size),
      access_(access),
      flags_(flags) {}

} // namespace nexora
