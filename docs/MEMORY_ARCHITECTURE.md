# NEXORA Guest Virtual Memory Architecture (Milestone M0.3)

## 1. Overview
Milestone M0.3 replaces the initial flat memory buffer with a modular, page-based virtual memory subsystem featuring multi-level page tables, strong permission enforcement, cross-page access guarantees, and structured diagnostic memory faults.

## 2. Address Representation
NEXORA distinguishes between virtual addresses, physical addresses, and page offsets using distinct types:
- `GuestVirtualAddress`: 64-bit guest virtual address (validates 48-bit canonical form).
- `GuestPhysicalAddress`: 64-bit guest physical address referencing host-allocated RAM frames.
- `PageNumber`: Page frame index (`address >> 12`).
- `PageOffset`: Intra-page offset (`address & 0xFFF`).

## 3. Paging Layout & Page Size
- **Base Page Size**: 4096 bytes (`PAGE_SIZE = 4096`, `PAGE_SHIFT = 12`, `PAGE_MASK = 0xFFF`).
- **Translation Scheme**: 4-Level x86-64 Paging Hierarchy:
  - Level 4: PML4 (Page Map Level 4) - bits [47:39]
  - Level 3: PDPT (Page Directory Pointer Table) - bits [38:30]
  - Level 2: PD (Page Directory) - bits [29:21]
  - Level 1: PT (Page Table) - bits [20:12]
  - Page Offset: bits [11:0]
- Intermediate table levels are allocated lazily on demand and automatically pruned when emptied during unmapping.

## 4. Page Permissions
Flags represented by `PageFlags`:
- `Read`: Allows data read operations.
- `Write`: Allows data write operations.
- `Execute`: Allows instruction fetch operations.
- `Present`: Marks page as mapped and active.
- `User`: Privilege level marker for future user/supervisor separation.
- `Guard`: Access triggers an immediate `GuardPageViolation`.

## 5. Structured Memory Faults
Violations throw `MemoryFaultException` containing diagnostic metadata:
- **Categories**:
  - `UnmappedAddress`: Page is not mapped in the page table.
  - `ReadViolation`: Attempted to read from a page lacking `Read` permission.
  - `WriteViolation`: Attempted to write to a page lacking `Write` permission.
  - `ExecuteViolation`: CPU instruction fetch attempted from a non-executable page.
  - `GuardPageViolation`: Access to a page with `Guard` flag set.
  - `MisalignedMapping`: Virtual address or size is not a multiple of 4096 bytes.
  - `InvalidMapping`: Attempted to map an already-mapped page without unmapping, or size 0.
  - `AddressOverflow`: Virtual address range wraps around 64-bit boundaries.

## 6. Cross-Page Access & All-or-Nothing Guarantee
When a 16-bit, 32-bit, or 64-bit access spans across a 4KB page boundary:
1. Both pages are identified and translated.
2. Permissions on **both** pages are validated before any data is accessed or mutated.
3. For writes: If the second page is unmapped, read-only, or a guard page, a fault is raised immediately **before** modifying the first page. No partial write occurs.
4. For reads: Data bytes are read from both physical pages and reconstructed in little-endian order.

## 7. CPU Subsystem Integration
- **Instruction Fetch**: The CPU instruction decoder uses `fetch8`, `fetch16`, `fetch32`, `fetch64`, validating `AccessType::Execute`.
- **Data Access**: Register-memory instructions (MOV, ALU, LEA, etc.) use `read*` and `write*`, validating `AccessType::Read` and `AccessType::Write`.
- **Stack Access**: `PUSH`, `POP`, `CALL`, and `RET` use checked memory operations on `[RSP]`.

## 8. Test Coverage
- `test_page_table.cpp`: Page table creation, lookup, alignment, protection, unmapping, and pruning.
- `test_address_space.cpp`: Range mapping, translation, conflict detection, frame reclamation.
- `test_memory_permissions.cpp`: Strict enforcement of Read, Write, Execute, and Guard combinations.
- `test_memory_faults.cpp`: Diagnostic metadata and category verification.
- `test_memory_mapping.cpp`: Allocation lifecycle and canonical address checks.
- `test_memory_cross_page.cpp`: 16/32/64-bit cross-page reads/writes and all-or-nothing write integrity.
- `test_cpu_memory_protection.cpp`: CPU execute violations, write violations, and stack guard faults.

## 9. Current Limitations & Roadmap
- Initial implementation is single-threaded; page tables do not use spinlocks.
- Translation Lookaside Buffer (TLB) caching is deferred to later performance optimization milestones.
- Large pages (2MB, 1GB) will be integrated in future memory enhancements.
