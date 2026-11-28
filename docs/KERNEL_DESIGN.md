# NEXORA Kernel and Environment Design

## High-Level Emulation (HLE) Kernel

The NEXORA kernel acts as an abstraction layer between guest code and Windows host services.

### Core Components:
- **Thread Management**: Fiber-based or OS-thread-based guest threads with distinct CPU contexts.
- **Synchronization**: Mutexes, semaphores, and condition variables modeled with native primitives.
- **System Call Gateway**: Intercepts guest syscall instructions and dispatches to registered HLE handlers.
- **Virtual File System**: Mounts guest directories to sandboxed host folders.

## M0.5.1 Process, Thread, and Scheduler Invariants

### 1. Scheduler State and Queue Invariants
- **Queue Membership**: A `Ready` thread resides in `ready_queue_` exactly once. A `Running` thread is held in `current_thread_` and is never in `ready_queue_`. `Blocked` and `Terminated` threads are never in `ready_queue_`.
- **Yield**:
  - Running current thread: transitions `Running -> Ready`, placed at back of `ready_queue_`, unsets `current_thread_`.
  - Non-current `Ready` thread: rotated to the back of `ready_queue_` (cooperatively relinquishing turn without dropping queue membership).
  - `Blocked`, `Terminated`, or unknown TID: documented no-op.
- **Block**:
  - Running current thread: transitions `Running -> Blocked`, unsets `current_thread_`.
  - Non-current `Ready` thread: removed from `ready_queue_`, transitions `Ready -> Blocked`.
  - Already `Blocked`: no-op.
  - `Terminated`: rejects with `KernelException(InvalidStateTransition)`.
- **Wake**:
  - Only `Blocked` threads can be awakened. Transitions `Blocked -> Ready` and enqueues into `ready_queue_` exactly once.
  - `Terminated` threads reject wake attempts with `KernelException(InvalidStateTransition)`.

### 2. CPU Memory Binding Lifetime Safety
- CPU and decoder reference the same valid `GuestMemory` instance when bound.
- Executing instructions, stepping, fetching, pushing, or popping while unbound immediately throws `CpuExecutionException`.
- Process termination explicitly unbinds the CPU if it was bound to that process's memory before destruction, preventing dangling pointer dereferences.

### 3. Synchronization Primitives and Lifecycle Integration
- **GuestMutex**: Enforces strict single-thread ownership. Waiting threads are queued in FIFO order. Terminated waiters are pruned or skipped during unlock. Owner termination explicitly transfers ownership to the next live waiter or clears the lock.
- **GuestSemaphore**: Enforces transactional capacity validation on `post()` prior to queue or count mutations. Terminated waiters do not consume posted tokens.
- **Kernel Lifecycle Integration**: `Kernel::terminate_thread(tid)` and `Scheduler` thread exit paths automatically invoke synchronization cleanup across tracked mutexes and semaphores:
  - If a terminated thread owns a mutex, ownership transfers to the first living waiter in FIFO order (which is awakened in the scheduler), or the mutex is unlocked if no live waiters remain.
  - If a terminated thread was waiting on a mutex or semaphore, it is removed from the wait queue.
  - No terminated thread retains mutex ownership, and cleanup requires no manual helper calls from callers.

### 4. CPU Context Scope and Unsupported State
- **Supported State**: General-purpose registers (RAX, RBX, RCX, RDX, RSP, RBP, RSI, RDI, R8-R15), RIP, RFLAGS (CF, PF, ZF, SF, OF), FS base, and GS base.
- **Unsupported State**: SIMD/AVX registers (XMM0-XMM15, YMM, ZMM), MXCSR control/status register, and legacy x87 FPU stack (ST0-ST7). These are not part of `CpuState` in M0.5.1 and will be introduced in subsequent milestone releases.

### 5. Instruction Decoder Prefix Support Boundaries
- **Supported Prefixes**:
  - `0x66`: Operand-size override prefix (selects 16-bit operand size in 64-bit mode).
  - `0x64`: FS segment override prefix.
  - `0x65`: GS segment override prefix.
  - `0x40` .. `0x4F`: REX prefixes (REX.W, REX.R, REX.X, REX.B).
- **Unsupported Prefixes (Deterministic Failure)**:
  - Group 1: `0xF0` (LOCK), `0xF2` (REPNE/REPNZ), `0xF3` (REP/REPE/REPZ).
  - Group 2 (unsupported segment overrides / branch hints): `0x2E` (CS), `0x36` (SS), `0x3E` (DS), `0x26` (ES).
  - Group 4: `0x67` (Address-size override).
  - Any occurrence of an unsupported prefix throws `DecodeException` immediately rather than silently treating prefix bytes as opcodes or executing them.
- **Memory Binding Authority**: `InstructionDecoder::bind_memory()` and `unbind_memory()` are strictly private, accessible solely by `friend class Cpu`. External code cannot independently mutate decoder memory binding.

## M0.6 Kernel Hardening and Integration Invariants

### 1. Thread Lifecycle Hardening and ID Recycling
- **TID 0 Prohibition**: Thread ID `0` is strictly reserved and rejected with `KernelException(InvalidArgument)` across thread construction, process thread creation, mutex, and semaphore operations.
- **TID Recycling**: `Kernel::allocate_tid()` prioritizes recycled IDs from `free_tids_` when threads are reaped via `Process::reap_thread(tid)` or when processes terminate, ensuring zero collisions with active threads.
- **Suspension Support**: Threads support `ThreadState::Suspended` transitions (`Ready -> Suspended -> Ready`, `Blocked -> Suspended -> Blocked`). Direct transitions from `Suspended -> Running` or `Created -> Suspended` are rejected.
- **Pre-dispatch State Validation**: Threads in `Created` state cannot be blocked prior to being scheduled.

### 2. Process Integrity and Transactional Allocation
- **Single Main Thread Invariant**: A process permits exactly one main thread. Repeated invocations of `Process::create_main_thread()` are rejected with `KernelException(InvalidStateTransition)`.
- **Canonical Address Enforcement**: Thread entry points, stack bases, guard addresses, and initial RSP pointers must pass `GuestVirtualAddress::is_canonical()` checks.
- **Stack Allocation Transactional Rollback**: If memory mapping or thread creation encounters an error during `Process::create_thread()`, all partially mapped guard and stack pages are rolled back and unmapped immediately.
- **Executable Load Transactional Rollback**: If `Kernel::load_executable()` fails during binary parsing, loading, or stack setup, the partially created process is terminated and erased from `processes_`, leaving zero leaked state or zombie processes.

### 3. Synchronization Safety and Overflow Prevention
- **Semaphore Capacity & Overflow Safety**: Semaphore construction rejects `max_count == 0`. `GuestSemaphore::post(release_count)` checks capacity using `tokens_to_add > max_count_ - count_`, preventing unsigned arithmetic overflow.
- **Liveness Enforcement on Acquisition**: Terminated threads and already-blocked threads are rejected with `KernelException(InvalidStateTransition)` when attempting to acquire or wait on a mutex or semaphore.
- **Thread Reaping**: `Process::reap_thread(tid)` safely detaches terminated threads and unmaps their dynamically allocated stacks. Live threads cannot be reaped.


