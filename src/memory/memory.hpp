#pragma once

#include "memory/address.hpp"
#include "memory/address_space.hpp"
#include "memory/memory_fault.hpp"
#include "memory/page.hpp"
#include "memory/page_flags.hpp"
#include "memory/physical_memory.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace nexora {

class GuestMemory {
public:
    explicit GuestMemory(std::size_t initial_ram_size = 64 * 1024 * 1024);
    ~GuestMemory() = default;

    GuestMemory(const GuestMemory&) = delete;
    GuestMemory& operator=(const GuestMemory&) = delete;
    GuestMemory(GuestMemory&&) noexcept = default;
    GuestMemory& operator=(GuestMemory&&) noexcept = default;

    // Subsystem accessors
    [[nodiscard]] AddressSpace& address_space() noexcept { return address_space_; }
    [[nodiscard]] const AddressSpace& address_space() const noexcept { return address_space_; }
    [[nodiscard]] PhysicalMemory& physical_memory() noexcept { return physical_memory_; }
    [[nodiscard]] const PhysicalMemory& physical_memory() const noexcept { return physical_memory_; }
    [[nodiscard]] std::size_t size() const noexcept { return physical_memory_.capacity(); }

    // Virtual memory mapping APIs
    void map(GuestVirtualAddress vaddr, std::size_t size, PageFlags flags);
    void map(std::uint64_t vaddr, std::size_t size, PageFlags flags);

    void map_physical(GuestVirtualAddress vaddr, GuestPhysicalAddress paddr, std::size_t size, PageFlags flags);
    void map_physical(std::uint64_t vaddr, std::uint64_t paddr, std::size_t size, PageFlags flags);

    void unmap(GuestVirtualAddress vaddr, std::size_t size);
    void unmap(std::uint64_t vaddr, std::size_t size);

    void protect(GuestVirtualAddress vaddr, std::size_t size, PageFlags flags);
    void protect(std::uint64_t vaddr, std::size_t size, PageFlags flags);

    // Data read operations (requires Read permission)
    [[nodiscard]] std::uint8_t read8(GuestVirtualAddress vaddr) const;
    [[nodiscard]] std::uint16_t read16(GuestVirtualAddress vaddr) const;
    [[nodiscard]] std::uint32_t read32(GuestVirtualAddress vaddr) const;
    [[nodiscard]] std::uint64_t read64(GuestVirtualAddress vaddr) const;

    [[nodiscard]] std::uint8_t read8(std::uint64_t vaddr) const { return read8(GuestVirtualAddress(vaddr)); }
    [[nodiscard]] std::uint16_t read16(std::uint64_t vaddr) const { return read16(GuestVirtualAddress(vaddr)); }
    [[nodiscard]] std::uint32_t read32(std::uint64_t vaddr) const { return read32(GuestVirtualAddress(vaddr)); }
    [[nodiscard]] std::uint64_t read64(std::uint64_t vaddr) const { return read64(GuestVirtualAddress(vaddr)); }

    // Data write operations (requires Write permission, all-or-nothing cross-page guarantee)
    void write8(GuestVirtualAddress vaddr, std::uint8_t value);
    void write16(GuestVirtualAddress vaddr, std::uint16_t value);
    void write32(GuestVirtualAddress vaddr, std::uint32_t value);
    void write64(GuestVirtualAddress vaddr, std::uint64_t value);

    void write8(std::uint64_t vaddr, std::uint8_t value) { write8(GuestVirtualAddress(vaddr), value); }
    void write16(std::uint64_t vaddr, std::uint16_t value) { write16(GuestVirtualAddress(vaddr), value); }
    void write32(std::uint64_t vaddr, std::uint32_t value) { write32(GuestVirtualAddress(vaddr), value); }
    void write64(std::uint64_t vaddr, std::uint64_t value) { write64(GuestVirtualAddress(vaddr), value); }

    // Instruction fetch operations (requires Execute permission)
    [[nodiscard]] std::uint8_t fetch8(GuestVirtualAddress vaddr) const;
    [[nodiscard]] std::uint16_t fetch16(GuestVirtualAddress vaddr) const;
    [[nodiscard]] std::uint32_t fetch32(GuestVirtualAddress vaddr) const;
    [[nodiscard]] std::uint64_t fetch64(GuestVirtualAddress vaddr) const;

    [[nodiscard]] std::uint8_t fetch8(std::uint64_t vaddr) const { return fetch8(GuestVirtualAddress(vaddr)); }
    [[nodiscard]] std::uint16_t fetch16(std::uint64_t vaddr) const { return fetch16(GuestVirtualAddress(vaddr)); }
    [[nodiscard]] std::uint32_t fetch32(std::uint64_t vaddr) const { return fetch32(GuestVirtualAddress(vaddr)); }
    [[nodiscard]] std::uint64_t fetch64(std::uint64_t vaddr) const { return fetch64(GuestVirtualAddress(vaddr)); }

    // Buffer loading
    void load(GuestVirtualAddress vaddr, const std::vector<std::uint8_t>& bytes);
    void load(GuestVirtualAddress vaddr, const std::uint8_t* data, std::size_t length);
    void load(std::uint64_t vaddr, const std::vector<std::uint8_t>& bytes) { load(GuestVirtualAddress(vaddr), bytes); }
    void load(std::uint64_t vaddr, const std::uint8_t* data, std::size_t length) { load(GuestVirtualAddress(vaddr), data, length); }

    void reset();

private:
    template <typename T>
    [[nodiscard]] T read_generic(GuestVirtualAddress vaddr, AccessType access) const;

    template <typename T>
    void write_generic(GuestVirtualAddress vaddr, T value);

    PhysicalMemory physical_memory_;
    AddressSpace address_space_;
};

} // namespace nexora
