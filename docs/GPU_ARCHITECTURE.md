# NEXORA GPU Subsystem Architecture

## Graphics Translation Pipeline

The graphics subsystem maps console draw calls and compute packets to a native Vulkan backend.

### Architecture Stages:
1. Command buffer parsing: Ring buffers and packet decoding.
2. Resource management: Textures, vertex buffers, and index buffers backed by host Vulkan allocations.
3. Shader compilation: Translating guest shader code to SPIR-V for Vulkan execution.
4. Presentation: Synchronization and swapchain blitting to the desktop window.
