# NEXORA ELF64 Executable Loader Specification

## Overview

Milestone M0.4 implements an independent, clean-room ELF64 executable loader designed for generic AMD64/x86-64 binaries produced by standard toolchains.

The loader subsystem is decoupled into two primary components:
1. **ELF64 Parser (`Elf64Parser`, `ParsedElf64`)**: Pure structural parsing and validation of ELF headers and program headers with defense against malicious or malformed files.
2. **ELF64 Loader (`Elf64Loader`, `Elf64LoadResult`)**: Virtual memory allocation, segment data population, BSS zero-filling, architectural W^X permission enforcement, and entry point verification.

---

## 1. ELF64 Data Structures (`src/loader/elf64.hpp`)

NEXORA independently defines the standard 64-bit ELF structures adhering to System V AMD64 ABI:
- `Elf64_Ehdr`: 64-byte ELF file header.
- `Elf64_Phdr`: 56-byte program header table entry.
- `Elf64_Shdr`: 64-byte section header table entry.

Supported constants include:
- `ELFMAG0..3`: `0x7F`, `'E'`, `'L'`, `'F'`
- `ELFCLASS64`: 2 (64-bit architecture)
- `ELFDATA2LSB`: 1 (little-endian)
- `EM_X86_64`: 62 (AMD x86-64)
- `ET_EXEC` (2), `ET_DYN` (3)
- `PT_LOAD` (1)
- `PF_X` (1), `PF_W` (2), `PF_R` (4)

---

## 2. Security and Integrity Validation (`src/loader/elf64_parser.cpp`)

Every ELF binary loaded into NEXORA must pass a comprehensive suite of security checks:
1. **Minimum Size Check**: Rejects files smaller than 64 bytes (`LoaderErrorCategory::TruncatedFile`).
2. **Magic Bytes**: Verifies standard ELF header magic (`LoaderErrorCategory::InvalidMagic`).
3. **Architecture & Endianness**: Strictly requires `ELFCLASS64` and `ELFDATA2LSB`. Rejects 32-bit (`ELFCLASS32`) or big-endian binaries.
4. **Target Machine**: Requires `EM_X86_64` (machine ID 62). Rejects `EM_386` or other architectures.
5. **Executable Type**: Accepts `ET_EXEC` and `ET_DYN`. Rejects relocatable objects (`ET_REL`).
6. **Integer Overflow Guards**: Checks multiplication of `e_phnum * sizeof(Elf64_Phdr)` and `e_shnum * sizeof(Elf64_Shdr)` against size limits.
7. **Table Boundaries**: Validates that program and section header tables do not extend past the raw file length.
8. **Segment File Bounds**: Verifies `p_offset + p_filesz <= file_size`.
9. **Segment Size Consistency**: Verifies `p_filesz <= p_memsz`.
10. **Canonical Address Check**: Enforces that segment `p_vaddr` and entry point `e_entry` reside in the 48-bit canonical address range (`[0x0000000000000000, 0x00007FFFFFFFFFFF]` or `[0xFFFF800000000000, 0xFFFFFFFFFFFFFFFF]`).
11. **64-Bit Address Overflow**: Checks that `p_vaddr + p_memsz` does not overflow 64-bit integer limits.
12. **Alignment Checks**: Enforces that `p_align` is a power of two and that `p_vaddr` is congruent to `p_offset` modulo `p_align`.
13. **Segment Overlap Detection**: Detects and rejects conflicting or overlapping `PT_LOAD` segment virtual address spans.

---

## 3. Segment Loading and Memory Protection (`src/loader/elf64_loader.cpp`)

When loading an ELF binary into `GuestMemory`:
1. **Virtual Address Alignment**: Computes page-aligned span `[align_down_page(p_vaddr), align_up_page(p_vaddr + p_memsz))`.
2. **Page Mapping**: Allocates physical memory frames and maps virtual pages with `PageFlags::ReadWrite` temporarily.
3. **Data Population**: Reads `p_filesz` bytes from file offset `p_offset` into guest virtual memory.
4. **BSS Zero-Initialization**: Zero-fills the remaining `p_memsz - p_filesz` bytes.
5. **W^X Enforcement**: Applies final permissions using `memory.protect()`:
   - `PF_R | PF_X` -> `PageFlags::ReadExecute` (strictly non-writable).
   - `PF_R | PF_W` -> `PageFlags::ReadWrite` (strictly non-executable).
   - `PF_R` -> `PageFlags::ReadOnly`.
6. **Entry Point Verification**:
   - Ensures `e_entry` resides within a mapped `PT_LOAD` segment.
   - Ensures the segment possessing `e_entry` has execute permission (`PF_X`).
   - Verifies accessibility with `check_range_accessible(entry, 1, AccessType::Execute)`.

---

## 4. Command-Line Interface (`NEXORA.exe`)

```
Usage: NEXORA.exe [options]

Options:
  --load, -l <path>    Load and execute an ELF64 x86-64 binary
  --help, -h           Display this help and exit

If invoked without arguments, NEXORA executes its internal architectural self-test.
```

Diagnostics output includes:
- ELF binary file name
- Entry point virtual address
- Total segment count
- Virtual address spans, file sizes, memory sizes, and permission flags for each segment
- Total file bytes loaded and BSS bytes allocated
- Execution CPU register diagnostics and halt status.
