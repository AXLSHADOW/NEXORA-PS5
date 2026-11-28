# NEXORA Memory Model

## Virtual Memory Architecture (M0.3)

NEXORA implements a genuine guest virtual memory architecture backed by a 4-level page table hierarchy and physical frame allocator.

### Subsystem Components:
1. **Strongly Typed Addresses**:
   - `GuestVirtualAddress`: Represents 48-bit canonical virtual addresses.
   - `GuestPhysicalAddress`: Represents addresses in physical memory frames.
   - `PageNumber` & `PageOffset`: Type-safe page frame indexing.

2. **Multi-Level Page Tables**:
   - 4-level paging structure: PML4 -> PDPT -> PD -> PT.
   - Lazy dynamic table allocation.
   - Deterministic pruning upon page unmapping.

3. **Protection & Permissions**:
   - Bitmask `PageFlags`: `Read`, `Write`, `Execute`, `User`, `Present`, `Guard`.
   - Access validation occurs during address translation.
   - Attempting instruction fetch from non-executable memory throws `ExecuteViolation`.
   - Attempting write to read-only memory throws `WriteViolation`.

4. **Cross-Page Operations**:
   - Multi-byte reads and writes spanning page boundaries are supported transparently.
   - **All-or-Nothing Guarantee**: Cross-page writes validate both target pages before modifying either page.

For architectural details, see [MEMORY_ARCHITECTURE.md](MEMORY_ARCHITECTURE.md).
