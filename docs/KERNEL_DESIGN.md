# NEXORA Kernel and Environment Design

## High-Level Emulation (HLE) Kernel

The NEXORA kernel acts as an abstraction layer between guest code and Windows host services.

### Core Components:
- **Thread Management**: Fiber-based or OS-thread-based guest threads with distinct CPU contexts.
- **Synchronization**: Mutexes, semaphores, and condition variables modeled with native primitives.
- **System Call Gateway**: Intercepts guest syscall instructions and dispatches to registered HLE handlers.
- **Virtual File System**: Mounts guest directories to sandboxed host folders.
