cmake_minimum_required(VERSION 3.20)
project(NEXORA VERSION 0.4.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(NEXORA_BUILD_TESTS "Build NEXORA test suite" ON)

# Core emulation library
set(NEXORA_CORE_SOURCES
    src/cpu/cpu.cpp
    src/cpu/decoder.cpp
    src/cpu/flags.cpp
    src/cpu/registers.cpp
    src/kernel/kernel.cpp
    src/kernel/process.cpp
    src/kernel/scheduler.cpp
    src/kernel/sync.cpp
    src/kernel/thread.cpp
    src/loader/elf64_loader.cpp
    src/loader/elf64_parser.cpp
    src/memory/address_space.cpp
    src/memory/memory.cpp
    src/memory/memory_fault.cpp
    src/memory/page_table.cpp
    src/memory/physical_memory.cpp
)

set(NEXORA_CORE_HEADERS
    src/cpu/cpu.hpp
    src/cpu/decoder.hpp
    src/cpu/flags.hpp
    src/cpu/instruction.hpp
    src/cpu/registers.hpp
    src/kernel/kernel.hpp
    src/kernel/kernel_error.hpp
    src/kernel/process.hpp
    src/kernel/scheduler.hpp
    src/kernel/sync.hpp
    src/kernel/thread.hpp
    src/loader/elf64.hpp
    src/loader/elf64_loader.hpp
    src/loader/elf64_parser.hpp
    src/loader/loader_error.hpp
    src/memory/address.hpp
    src/memory/address_space.hpp
    src/memory/memory.hpp
    src/memory/memory_fault.hpp
    src/memory/page.hpp
    src/memory/page_flags.hpp
    src/memory/page_table.hpp
    src/memory/physical_memory.hpp
)

add_library(nexora_core STATIC ${NEXORA_CORE_SOURCES} ${NEXORA_CORE_HEADERS})
target_include_directories(nexora_core PUBLIC src)

if(MSVC)
    target_compile_options(nexora_core PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(nexora_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Main executable: NEXORA.exe
add_executable(NEXORA src/app/main.cpp)
set_target_properties(NEXORA PROPERTIES OUTPUT_NAME "NEXORA")
target_link_libraries(NEXORA PRIVATE nexora_core)

if(NEXORA_BUILD_TESTS)
    enable_testing()
    set(TEST_SOURCES
        tests/test_main.cpp
        tests/cpu/test_cpu_registers.cpp
        tests/cpu/test_cpu_decoder.cpp
        tests/cpu/test_cpu_alu.cpp
        tests/cpu/test_cpu_stack.cpp
        tests/cpu/test_cpu_branch.cpp
        tests/cpu/test_cpu_memory_protection.cpp
        tests/loader/test_elf64_parser.cpp
        tests/loader/test_elf64_loader.cpp
        tests/kernel/test_kernel_thread.cpp
        tests/kernel/test_kernel_process.cpp
        tests/kernel/test_kernel_sync.cpp
        tests/kernel/test_kernel_scheduler.cpp
        tests/kernel/test_kernel_integration.cpp
        tests/kernel/test_kernel_audit_regressions.cpp
        tests/memory/test_memory.cpp
        tests/memory/test_page_table.cpp
        tests/memory/test_address_space.cpp
        tests/memory/test_memory_permissions.cpp
        tests/memory/test_memory_faults.cpp
        tests/memory/test_memory_mapping.cpp
        tests/memory/test_memory_cross_page.cpp
    )
    add_executable(nexora_tests ${TEST_SOURCES})
    target_link_libraries(nexora_tests PRIVATE nexora_core)
    add_test(NAME nexora_tests COMMAND nexora_tests)
endif()
