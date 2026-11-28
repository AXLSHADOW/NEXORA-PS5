#include "memory/memory.hpp"
#include <cstring>

namespace nexora {

GuestMemory::GuestMemory(std::size_t initial_ram_size)
    : physical_memory_(std::max<std::size_t>(initial_ram_size, PAGE_SIZE)),
      address_space_(physical_memory_) {
    const auto mapped_size = align_up_page(initial_ram_size);
    // Legacy scratch area [0, 0x10000) (64KB) for backwards compatibility
    const auto scratch_size = std::min<std::size_t>(mapped_size, 64 * 1024);
    address_space_.map(GuestVirtualAddress(0), scratch_size, PageFlags::ReadWriteExecute);

    // All memory above 64KB is strictly ReadWrite (data, heap, stack) - W^X enforced!
    if (mapped_size > scratch_size) {
        address_space_.map(GuestVirtualAddress(scratch_size), mapped_size - scratch_size, PageFlags::ReadWrite);
    }
}

void GuestMemory::map(GuestVirtualAddress vaddr, std::size_t size, PageFlags flags) {
    address_space_.map(vaddr, size, flags);
}

void GuestMemory::map(std::uint64_t vaddr, std::size_t size, PageFlags flags) {
    map(GuestVirtualAddress(vaddr), size, flags);
}

void GuestMemory::map_physical(GuestVirtualAddress vaddr, GuestPhysicalAddress paddr, std::size_t size, PageFlags flags) {
    address_space_.map_physical(vaddr, paddr, size, flags);
}

void GuestMemory::map_physical(std::uint64_t vaddr, std::uint64_t paddr, std::size_t size, PageFlags flags) {
    map_physical(GuestVirtualAddress(vaddr), GuestPhysicalAddress(paddr), size, flags);
}

void GuestMemory::unmap(GuestVirtualAddress vaddr, std::size_t size) {
    address_space_.unmap(vaddr, size);
}

void GuestMemory::unmap(std::uint64_t vaddr, std::size_t size) {
    unmap(GuestVirtualAddress(vaddr), size);
}

void GuestMemory::protect(GuestVirtualAddress vaddr, std::size_t size, PageFlags flags) {
    address_space_.protect(vaddr, size, flags);
}

void GuestMemory::protect(std::uint64_t vaddr, std::size_t size, PageFlags flags) {
    protect(GuestVirtualAddress(vaddr), size, flags);
}

template <typename T>
T GuestMemory::read_generic(GuestVirtualAddress vaddr, AccessType access) const {
    constexpr std::size_t N = sizeof(T);
    const auto offset = vaddr.page_offset().value();

    if (offset + N <= PAGE_SIZE) {
        // Single-page fast path
        const auto paddr = address_space_.translate(vaddr, access, N);
        if constexpr (N == 1) {
            return static_cast<T>(physical_memory_.read8(paddr));
        } else if constexpr (N == 2) {
            return static_cast<T>(physical_memory_.read16(paddr));
        } else if constexpr (N == 4) {
            return static_cast<T>(physical_memory_.read32(paddr));
        } else if constexpr (N == 8) {
            return static_cast<T>(physical_memory_.read64(paddr));
        }
    }

    // Cross-page access: spans page boundary
    const std::size_t n1 = PAGE_SIZE - offset;
    const std::size_t n2 = N - n1;
    const auto vaddr1 = vaddr;
    const auto vaddr2 = GuestVirtualAddress((vaddr.value() & PAGE_FRAME_MASK) + PAGE_SIZE);

    // Validate and translate both pages before reading
    const auto paddr1 = address_space_.translate(vaddr1, access, n1);
    const auto paddr2 = address_space_.translate(vaddr2, access, n2);

    std::uint8_t buf[sizeof(T)];
    for (std::size_t i = 0; i < n1; ++i) {
        buf[i] = physical_memory_.read8(paddr1 + i);
    }
    for (std::size_t i = 0; i < n2; ++i) {
        buf[n1 + i] = physical_memory_.read8(paddr2 + i);
    }

    T result = 0;
    for (std::size_t i = 0; i < N; ++i) {
        result |= static_cast<T>(buf[i]) << (i * 8);
    }
    return result;
}

template <typename T>
void GuestMemory::write_generic(GuestVirtualAddress vaddr, T value) {
    constexpr std::size_t N = sizeof(T);
    const auto offset = vaddr.page_offset().value();

    if (offset + N <= PAGE_SIZE) {
        // Single-page fast path
        const auto paddr = address_space_.translate(vaddr, AccessType::Write, N);
        if constexpr (N == 1) {
            physical_memory_.write8(paddr, static_cast<std::uint8_t>(value));
        } else if constexpr (N == 2) {
            physical_memory_.write16(paddr, static_cast<std::uint16_t>(value));
        } else if constexpr (N == 4) {
            physical_memory_.write32(paddr, static_cast<std::uint32_t>(value));
        } else if constexpr (N == 8) {
            physical_memory_.write64(paddr, static_cast<std::uint64_t>(value));
        }
        return;
    }

    // Cross-page access: spans page boundary
    const std::size_t n1 = PAGE_SIZE - offset;
    const std::size_t n2 = N - n1;
    const auto vaddr1 = vaddr;
    const auto vaddr2 = GuestVirtualAddress((vaddr.value() & PAGE_FRAME_MASK) + PAGE_SIZE);

    // CRITICAL REQUIREMENT: All-or-nothing guarantee!
    // Validate and translate BOTH pages for Write permission BEFORE modifying ANY memory!
    const auto paddr1 = address_space_.translate(vaddr1, AccessType::Write, n1);
    const auto paddr2 = address_space_.translate(vaddr2, AccessType::Write, n2);

    // Both translations and permission checks passed, now write safely
    for (std::size_t i = 0; i < n1; ++i) {
        const auto byte_val = static_cast<std::uint8_t>((value >> (i * 8)) & 0xFF);
        physical_memory_.write8(paddr1 + i, byte_val);
    }
    for (std::size_t i = 0; i < n2; ++i) {
        const auto byte_val = static_cast<std::uint8_t>((value >> ((n1 + i) * 8)) & 0xFF);
        physical_memory_.write8(paddr2 + i, byte_val);
    }
}

std::uint8_t GuestMemory::read8(GuestVirtualAddress vaddr) const {
    return read_generic<std::uint8_t>(vaddr, AccessType::Read);
}

std::uint16_t GuestMemory::read16(GuestVirtualAddress vaddr) const {
    return read_generic<std::uint16_t>(vaddr, AccessType::Read);
}

std::uint32_t GuestMemory::read32(GuestVirtualAddress vaddr) const {
    return read_generic<std::uint32_t>(vaddr, AccessType::Read);
}

std::uint64_t GuestMemory::read64(GuestVirtualAddress vaddr) const {
    return read_generic<std::uint64_t>(vaddr, AccessType::Read);
}

void GuestMemory::write8(GuestVirtualAddress vaddr, std::uint8_t value) {
    write_generic<std::uint8_t>(vaddr, value);
}

void GuestMemory::write16(GuestVirtualAddress vaddr, std::uint16_t value) {
    write_generic<std::uint16_t>(vaddr, value);
}

void GuestMemory::write32(GuestVirtualAddress vaddr, std::uint32_t value) {
    write_generic<std::uint32_t>(vaddr, value);
}

void GuestMemory::write64(GuestVirtualAddress vaddr, std::uint64_t value) {
    write_generic<std::uint64_t>(vaddr, value);
}

std::uint8_t GuestMemory::fetch8(GuestVirtualAddress vaddr) const {
    return read_generic<std::uint8_t>(vaddr, AccessType::Execute);
}

std::uint16_t GuestMemory::fetch16(GuestVirtualAddress vaddr) const {
    return read_generic<std::uint16_t>(vaddr, AccessType::Execute);
}

std::uint32_t GuestMemory::fetch32(GuestVirtualAddress vaddr) const {
    return read_generic<std::uint32_t>(vaddr, AccessType::Execute);
}

std::uint64_t GuestMemory::fetch64(GuestVirtualAddress vaddr) const {
    return read_generic<std::uint64_t>(vaddr, AccessType::Execute);
}

void GuestMemory::load(GuestVirtualAddress vaddr, const std::vector<std::uint8_t>& bytes) {
    load(vaddr, bytes.data(), bytes.size());
}

void GuestMemory::load(GuestVirtualAddress vaddr, const std::uint8_t* data, std::size_t length) {
    if (length == 0 || data == nullptr) return;

    // Validate that the entire target range has Write permission before modifying
    for (std::size_t i = 0; i < length; ++i) {
        write8(vaddr + i, data[i]);
    }
}

void GuestMemory::reset() {
    address_space_.clear();
    physical_memory_.reset();
}

} // namespace nexora
