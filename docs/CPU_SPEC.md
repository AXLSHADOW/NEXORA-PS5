# NEXORA CPU Architecture Specification

## Execution Model

The core CPU interpreter implements AMD64 / x86-64 execution semantics.

### Registers
- 16 General Purpose Registers: RAX, RCX, RDX, RBX, RSP, RBP, RSI, RDI, R8-R15.
- Instruction Pointer: RIP (64-bit).
- Flags Register: RFLAGS with CF, PF, AF, ZF, SF, OF, IF, and reserved bits.

### Sub-register Access Rules
- Writing to 32-bit registers (e.g. EAX, R8D) clears bits 32-63 of the corresponding 64-bit register to zero.
- Writing to 16-bit registers (e.g. AX, R8W) preserves the upper 48 bits.
- Writing to 8-bit low registers (e.g. AL, SPL, R8B) preserves the upper 56 bits.
- Accessing AH, CH, DH, BH is only valid without a REX prefix.

### Addressing Modes
- ModRM byte parsing supporting modes 00b, 01b, 10b, and 11b.
- SIB byte parsing supporting base, scaled index (1x, 2x, 4x, 8x), and displacement.
- RIP-relative addressing relative to the start of the next instruction.
