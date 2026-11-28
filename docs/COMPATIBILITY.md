# NEXORA Compatibility Policy

Compatibility status is tracked strictly through automated test suites and reproducible test executions.

## Current Compatibility (Milestone M0.4):
- **Independent Guest Test Programs**: Supported.
- **ELF64 Executable Loading**: Fully supported for standard AMD64/x86-64 ELF64 binaries (`ET_EXEC` and `ET_DYN`).
- **x86-64 Instruction Coverage**: 16 GPRs, REX, ModRM, SIB, arithmetic, logic, stack, branches.
- **Virtual Memory Subsystem**: 4-level paging, page permissions (R/W/X/Guard), physical frame allocation, cross-page access with all-or-nothing write integrity, W^X enforcement.
- **Commercial Games**: Not supported (planned for future research).
- **Firmware**: Not supported.
