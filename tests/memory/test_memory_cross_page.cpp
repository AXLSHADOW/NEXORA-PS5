#include "memory/memory.hpp"
#include "memory/memory_fault.hpp"
#include <stdexcept>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
} // namespace

namespace nexora {

void run_memory_cross_page_tests() {
    GuestMemory memory(16 * 1024 * 1024);

    // Map Page 0 at 0x1000 and Page 1 at 0x2000
    memory.unmap(0, 16 * 1024 * 1024); // Start with clean slate
    memory.map(0x1000, PAGE_SIZE, PageFlags::ReadWrite);
    memory.map(0x2000, PAGE_SIZE, PageFlags::ReadWrite);

    // 1. 16-bit cross-page read
    memory.write8(0x1FFF, 0x34);
    memory.write8(0x2000, 0x12);
    require(memory.read16(0x1FFF) == 0x1234, "16-bit cross-page read should yield 0x1234");

    // 2. 32-bit cross-page read
    memory.write8(0x1FFE, 0x78);
    memory.write8(0x1FFF, 0x56);
    memory.write8(0x2000, 0x34);
    memory.write8(0x2001, 0x12);
    require(memory.read32(0x1FFE) == 0x12345678, "32-bit cross-page read should yield 0x12345678");

    // 3. 64-bit cross-page write & read
    const std::uint64_t val64 = 0x0123456789ABCDEFull;
    memory.write64(0x1FFC, val64); // 4 bytes in Page 0 (0x1FFC..0x1FFF), 4 bytes in Page 1 (0x2000..0x2003)
    require(memory.read64(0x1FFC) == val64, "64-bit cross-page read must match written value");

    // Verify individual bytes split across page boundary
    require(memory.read8(0x1FFC) == 0xEF, "Byte 0 in Page 0");
    require(memory.read8(0x1FFD) == 0xCD, "Byte 1 in Page 0");
    require(memory.read8(0x1FFE) == 0xAB, "Byte 2 in Page 0");
    require(memory.read8(0x1FFF) == 0x89, "Byte 3 in Page 0");
    require(memory.read8(0x2000) == 0x67, "Byte 4 in Page 1");
    require(memory.read8(0x2001) == 0x45, "Byte 5 in Page 1");
    require(memory.read8(0x2002) == 0x23, "Byte 6 in Page 1");
    require(memory.read8(0x2003) == 0x01, "Byte 7 in Page 1");

    // 4. ALL-OR-NOTHING GUARANTEE: Second page unmapped
    // Map Page 0 at 0x10000, leave 0x11000 unmapped
    memory.map(0x10000, PAGE_SIZE, PageFlags::ReadWrite);
    memory.write32(0x10FFC, 0xA5A5A5A5); // Fill sentinel pattern

    bool threw_unmapped_cross = false;
    try {
        memory.write64(0x10FFC, 0x1122334455667788ull);
    } catch (const MemoryFaultException& e) {
        threw_unmapped_cross = (e.category() == FaultCategory::UnmappedAddress);
    }
    require(threw_unmapped_cross, "Cross-page write with unmapped second page must throw UnmappedAddress");
    // Verify Page 0 sentinel is UNMODIFIED (all-or-nothing write guarantee!)
    require(memory.read32(0x10FFC) == 0xA5A5A5A5,
            "All-or-nothing guarantee failed: Page 0 was partially modified!");

    // 5. ALL-OR-NOTHING GUARANTEE: Second page is ReadOnly
    memory.map(0x20000, PAGE_SIZE, PageFlags::ReadWrite);
    memory.map(0x21000, PAGE_SIZE, PageFlags::ReadOnly);
    memory.write32(0x20FFC, 0x5A5A5A5A); // Sentinel

    bool threw_ro_cross = false;
    try {
        memory.write64(0x20FFC, 0x9988776655443322ull);
    } catch (const MemoryFaultException& e) {
        threw_ro_cross = (e.category() == FaultCategory::WriteViolation);
    }
    require(threw_ro_cross, "Cross-page write to ReadOnly second page must throw WriteViolation");
    require(memory.read32(0x20FFC) == 0x5A5A5A5A,
            "All-or-nothing guarantee failed: Page 0 was partially modified on WriteViolation!");

    // 6. ALL-OR-NOTHING GUARANTEE: Second page is GuardPage
    memory.map(0x30000, PAGE_SIZE, PageFlags::ReadWrite);
    memory.map(0x31000, PAGE_SIZE, PageFlags::GuardPage);
    memory.write32(0x30FFC, 0x12344321); // Sentinel

    bool threw_guard_cross = false;
    try {
        memory.write64(0x30FFC, 0x9999999999999999ull);
    } catch (const MemoryFaultException& e) {
        threw_guard_cross = (e.category() == FaultCategory::GuardPageViolation);
    }
    require(threw_guard_cross, "Cross-page write to Guard second page must throw GuardPageViolation");
    require(memory.read32(0x30FFC) == 0x12344321,
            "All-or-nothing guarantee failed: Page 0 was partially modified on GuardPageViolation!");
}

} // namespace nexora
