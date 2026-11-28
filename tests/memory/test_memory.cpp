#include "memory/memory.hpp"
#include "memory/memory_fault.hpp"
#include <stdexcept>
#include <vector>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
} // namespace

namespace nexora {

void run_memory_tests() {
    GuestMemory memory(1024 * 1024); // 1 MB RAM
    require(memory.size() >= 1024 * 1024, "Memory size check");

    // 1. Test 8-bit read/write
    memory.write8(0x10, 0xEF);
    require(memory.read8(0x10) == 0xEF, "read8 mismatch");

    // 2. Test 16-bit read/write (little endian)
    memory.write16(0x20, 0xABCD);
    require(memory.read16(0x20) == 0xABCD, "read16 mismatch");
    require(memory.read8(0x20) == 0xCD, "little-endian low byte mismatch");
    require(memory.read8(0x21) == 0xAB, "little-endian high byte mismatch");

    // 3. Test 32-bit read/write
    memory.write32(0x30, 0x12345678);
    require(memory.read32(0x30) == 0x12345678, "read32 mismatch");

    // 4. Test 64-bit read/write
    memory.write64(0x40, 0xFEDCBA9876543210ull);
    require(memory.read64(0x40) == 0xFEDCBA9876543210ull, "read64 mismatch");

    // 5. Test load buffer
    const std::vector<std::uint8_t> payload = {1, 2, 3, 4, 5, 6, 7, 8};
    memory.load(0x100, payload);
    for (std::size_t i = 0; i < payload.size(); ++i) {
        require(memory.read8(0x100 + i) == payload[i], "load byte mismatch");
    }

    // 6. Test out-of-bounds boundary validation throwing MemoryFaultException
    const auto unmapped_addr = 0x80000000ull; // Well beyond initial 1MB mapping
    bool threw_read = false;
    try {
        (void)memory.read8(unmapped_addr);
    } catch (const MemoryFaultException& e) {
        threw_read = true;
        require(e.category() == FaultCategory::UnmappedAddress, "Unmapped category expected");
    }
    require(threw_read, "Unmapped read must throw MemoryFaultException");

    bool threw_write64 = false;
    try {
        memory.write64(unmapped_addr, 0x123);
    } catch (const MemoryFaultException& e) {
        threw_write64 = true;
        require(e.category() == FaultCategory::UnmappedAddress, "Unmapped category expected");
    }
    require(threw_write64, "Unmapped write64 must throw MemoryFaultException");
}

} // namespace nexora
