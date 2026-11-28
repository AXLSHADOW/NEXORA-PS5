# NEXORA Development Roadmap

- **M0.1 — Foundation**: Initial CMake build, basic memory, minimal opcode interpreter. [Completed]
- **M0.2 — CPU Expansion**: 16-register architecture, REX/ModRM/SIB decoding, subregisters, arithmetic flags, logical ops, stack operations, CALL/RET, conditional jumps, unit tests. [Completed]
- **M0.3 — Memory Architecture**: Multi-level page tables (4-level x86-64 paging), page protection flags (R/W/X/Guard), physical frame allocation, cross-page operations with all-or-nothing write guarantee, structured memory fault diagnostics, CPU permission integration. [Completed]
- **M0.4 — ELF64 Loader**: Standalone ELF64 parser, segment loading (PT_LOAD), virtual memory mapping, W^X permission enforcement, BSS zero-fill, entry point validation, CLI execution. [Completed]
- **M0.5 — Process and Thread Environment**: Guest thread state, fiber scheduler, synchronization primitives.
- **M0.6 — Guest ABI**: System call framework, virtual filesystem, application lifecycle.
- **M0.7 — Graphics**: Vulkan backend, command buffer processing, resource allocation.
- **M0.8 — Audio and Input**: Audio output backend, DualSense and gamepad input mapping.
- **M0.9 — Homebrew Environment**: Homebrew SDK integration and verification test suite.
- **M1.0 — Integrated Release**: End-to-end execution of homebrew applications.
