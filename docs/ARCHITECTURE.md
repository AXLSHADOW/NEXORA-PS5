# NEXORA System Architecture

## Architectural Layers

1. **Frontend (`src/frontend/`)**
   - Main emulator window and event loop.
   - Game and application library management.
   - Settings, input mapping, and diagnostic dashboards.

2. **Compatibility Layer (`src/kernel/`)**
   - Guest process and thread management.
   - Synchronization primitives (mutexes, semaphores, event flags).
   - System call dispatcher and guest ABI emulation.
   - Virtual filesystem translation.

3. **Emulation Core (`src/cpu/`, `src/memory/`, `src/loader/`, `src/gpu/`)**
   - **CPU (`src/cpu/`)**: x86-64 interpreter with 16 GPRs, REX/ModRM/SIB decoding, full RFLAGS arithmetic, stack frames, subroutines, and branches.
   - **Memory (`src/memory/`)**: Page-based virtual memory with 4-level x86-64 page tables (PML4 -> PDPT -> PD -> PT), page protection flags (R/W/X/Guard), physical frame allocation, cross-page access guarantees, and structured memory fault exceptions.
   - **Loader (`src/loader/`)**: Standalone ELF64 parser (`Elf64Parser`) and segment loader (`Elf64Loader`) with strict bounds checking, canonical address validation, W^X page protection enforcement, and execution dispatch.
   - **GPU (`src/gpu/`)**: Graphics command processing and translation to Vulkan.

4. **Host Platform (`src/platform/`)**
   - Windows OS abstractions.
   - Vulkan device management and swapchains.
   - Audio output and low-latency input collection.
