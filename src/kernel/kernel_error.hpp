#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

namespace nexora::kernel {

enum class KernelErrorCategory : std::uint8_t {
    InvalidStateTransition,
    ThreadNotFound,
    ProcessNotFound,
    StackAllocationFailed,
    InvalidOwnership,
    ResourceExhaustion,
    InvalidArgument,
    KernelFailure
};

[[nodiscard]] inline std::string_view kernel_error_category_name(KernelErrorCategory category) noexcept {
    switch (category) {
        case KernelErrorCategory::InvalidStateTransition: return "InvalidStateTransition";
        case KernelErrorCategory::ThreadNotFound:         return "ThreadNotFound";
        case KernelErrorCategory::ProcessNotFound:        return "ProcessNotFound";
        case KernelErrorCategory::StackAllocationFailed:  return "StackAllocationFailed";
        case KernelErrorCategory::InvalidOwnership:       return "InvalidOwnership";
        case KernelErrorCategory::ResourceExhaustion:     return "ResourceExhaustion";
        case KernelErrorCategory::InvalidArgument:        return "InvalidArgument";
        case KernelErrorCategory::KernelFailure:          return "KernelFailure";
    }
    return "UnknownKernelError";
}

class KernelException : public std::runtime_error {
public:
    KernelException(KernelErrorCategory category, std::string_view detail)
        : std::runtime_error("[NEXORA KERNEL ERROR]\nCategory: " +
                             std::string(kernel_error_category_name(category)) +
                             "\nDetail: " + std::string(detail)),
          category_(category),
          detail_(detail) {}

    [[nodiscard]] KernelErrorCategory category() const noexcept { return category_; }
    [[nodiscard]] std::string_view detail() const noexcept { return detail_; }

private:
    KernelErrorCategory category_;
    std::string detail_;
};

} // namespace nexora::kernel
