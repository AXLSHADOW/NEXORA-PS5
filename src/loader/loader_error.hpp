#pragma once

#include <stdexcept>
#include <string>
#include <string_view>

namespace nexora {

enum class LoaderErrorCategory : std::uint8_t {
    InvalidMagic,
    UnsupportedClass,
    UnsupportedEndianness,
    UnsupportedVersion,
    UnsupportedArchitecture,
    UnsupportedType,
    TruncatedFile,
    InvalidHeaderSize,
    InvalidProgramHeader,
    InvalidSegmentSize,
    InvalidAlignment,
    AddressOverflow,
    OverlappingSegments,
    InvalidEntryPoint,
    NonExecutableEntryPoint,
    IoError,
    MemoryMappingFailed,
    InvalidSegmentPermissions,
    StackAllocationFailed
};

[[nodiscard]] inline std::string_view loader_error_category_name(LoaderErrorCategory category) noexcept {
    switch (category) {
        case LoaderErrorCategory::InvalidMagic:              return "InvalidMagic";
        case LoaderErrorCategory::UnsupportedClass:          return "UnsupportedClass";
        case LoaderErrorCategory::UnsupportedEndianness:     return "UnsupportedEndianness";
        case LoaderErrorCategory::UnsupportedVersion:        return "UnsupportedVersion";
        case LoaderErrorCategory::UnsupportedArchitecture:   return "UnsupportedArchitecture";
        case LoaderErrorCategory::UnsupportedType:           return "UnsupportedType";
        case LoaderErrorCategory::TruncatedFile:             return "TruncatedFile";
        case LoaderErrorCategory::InvalidHeaderSize:         return "InvalidHeaderSize";
        case LoaderErrorCategory::InvalidProgramHeader:      return "InvalidProgramHeader";
        case LoaderErrorCategory::InvalidSegmentSize:        return "InvalidSegmentSize";
        case LoaderErrorCategory::InvalidAlignment:          return "InvalidAlignment";
        case LoaderErrorCategory::AddressOverflow:           return "AddressOverflow";
        case LoaderErrorCategory::OverlappingSegments:       return "OverlappingSegments";
        case LoaderErrorCategory::InvalidEntryPoint:         return "InvalidEntryPoint";
        case LoaderErrorCategory::NonExecutableEntryPoint:    return "NonExecutableEntryPoint";
        case LoaderErrorCategory::IoError:                   return "IoError";
        case LoaderErrorCategory::MemoryMappingFailed:       return "MemoryMappingFailed";
        case LoaderErrorCategory::InvalidSegmentPermissions: return "InvalidSegmentPermissions";
        case LoaderErrorCategory::StackAllocationFailed:     return "StackAllocationFailed";
    }
    return "UnknownLoaderError";
}

class LoaderException : public std::runtime_error {
public:
    LoaderException(LoaderErrorCategory category, std::string_view detail)
        : std::runtime_error("[NEXORA ELF LOADER ERROR]\nCategory: " +
                             std::string(loader_error_category_name(category)) +
                             "\nDetail: " + std::string(detail)),
          category_(category),
          detail_(detail) {}

    [[nodiscard]] LoaderErrorCategory category() const noexcept { return category_; }
    [[nodiscard]] std::string_view detail() const noexcept { return detail_; }

private:
    LoaderErrorCategory category_;
    std::string detail_;
};

} // namespace nexora
