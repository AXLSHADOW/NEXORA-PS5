#include "loader/elf64_loader.hpp"
#include "memory/page.hpp"
#include <algorithm>
#include <iomanip>
#include <limits>
#include <sstream>

namespace nexora {

namespace {

struct TrackedPage {
    std::uint64_t vaddr;
    bool was_newly_mapped;
    PageFlags original_flags;
};

class LoadTransaction {
public:
    explicit LoadTransaction(GuestMemory& memory) : memory_(memory) {}
    ~LoadTransaction() {
        if (!committed_) {
            rollback();
        }
    }

    LoadTransaction(const LoadTransaction&) = delete;
    LoadTransaction& operator=(const LoadTransaction&) = delete;

    void record_new_mapping(std::uint64_t page_vaddr) {
        tracked_pages_.push_back({page_vaddr, true, PageFlags::None});
    }

    void record_modified_mapping(std::uint64_t page_vaddr, PageFlags original_flags) {
        for (const auto& tp : tracked_pages_) {
            if (tp.vaddr == page_vaddr) return;
        }
        tracked_pages_.push_back({page_vaddr, false, original_flags});
    }

    void rollback() noexcept {
        for (auto it = tracked_pages_.rbegin(); it != tracked_pages_.rend(); ++it) {
            try {
                if (it->was_newly_mapped) {
                    if (memory_.address_space().page_table().is_mapped(GuestVirtualAddress(it->vaddr))) {
                        memory_.unmap(it->vaddr, PAGE_SIZE);
                    }
                } else {
                    if (memory_.address_space().page_table().is_mapped(GuestVirtualAddress(it->vaddr))) {
                        memory_.protect(it->vaddr, PAGE_SIZE, it->original_flags);
                    }
                }
            } catch (...) {
                // Rollback must never throw
            }
        }
        tracked_pages_.clear();
    }

    void commit() noexcept {
        committed_ = true;
        tracked_pages_.clear();
    }

private:
    GuestMemory& memory_;
    std::vector<TrackedPage> tracked_pages_;
    bool committed_{false};
};

} // namespace

PageFlags Elf64Loader::translate_flags(std::uint32_t elf_flags) {
    if ((elf_flags & PF_W) && (elf_flags & PF_X)) {
        throw LoaderException(LoaderErrorCategory::InvalidSegmentPermissions,
                              "Segment requests simultaneous Write and Execute permissions (W^X violation)");
    }
    PageFlags flags = PageFlags::Present;
    if (elf_flags & PF_R) {
        flags |= PageFlags::Read;
    }
    if (elf_flags & PF_W) {
        flags |= PageFlags::Write;
    }
    if (elf_flags & PF_X) {
        flags |= PageFlags::Execute;
    }
    return flags;
}

Elf64LoadResult Elf64Loader::load(const ParsedElf64& parsed_elf, GuestMemory& memory) {
    if (!parsed_elf.is_valid()) {
        throw LoaderException(LoaderErrorCategory::TruncatedFile,
                              "Cannot load invalid or empty ELF data");
    }

    const auto load_segments = parsed_elf.load_segments();
    if (load_segments.empty()) {
        throw LoaderException(LoaderErrorCategory::InvalidProgramHeader,
                              "ELF binary contains no PT_LOAD segments");
    }

    // Check for page-level collisions between PT_LOAD segments
    for (std::size_t i = 0; i < load_segments.size(); ++i) {
        for (std::size_t j = i + 1; j < load_segments.size(); ++j) {
            const auto& s1 = load_segments[i];
            const auto& s2 = load_segments[j];
            if (s1.p_memsz == 0 || s2.p_memsz == 0) continue;

            const auto s1_pstart = align_down_page(s1.p_vaddr);
            const auto s1_pend   = align_up_page(s1.p_vaddr + s1.p_memsz);
            const auto s2_pstart = align_down_page(s2.p_vaddr);
            const auto s2_pend   = align_up_page(s2.p_vaddr + s2.p_memsz);

            if (std::max(s1_pstart, s2_pstart) < std::min(s1_pend, s2_pend)) {
                if (s1.p_flags != s2.p_flags) {
                    throw LoaderException(LoaderErrorCategory::OverlappingSegments,
                                          "PT_LOAD segments share memory pages with incompatible permissions");
                }
            }
        }
    }

    // Start Transactional Guard
    LoadTransaction transaction(memory);

    Elf64LoadResult result;
    result.entry_point = parsed_elf.entry_point();
    result.min_vaddr = std::numeric_limits<std::uint64_t>::max();
    result.max_vaddr = 0;

    for (const auto& ph : load_segments) {
        if (ph.p_memsz == 0) continue;

        // Strict W^X check
        if ((ph.p_flags & PF_W) && (ph.p_flags & PF_X)) {
            throw LoaderException(LoaderErrorCategory::InvalidSegmentPermissions,
                                  "Segment requests simultaneous Write and Execute permissions (W^X violation)");
        }

        const auto page_start = align_down_page(ph.p_vaddr);
        const auto page_end = align_up_page(ph.p_vaddr + ph.p_memsz);
        const auto span_size = page_end - page_start;

        const auto final_flags = translate_flags(ph.p_flags);

        // 1. Temporarily map/protect range as ReadWrite to permit host data population
        for (std::uint64_t page = page_start; page < page_end; page += PAGE_SIZE) {
            const auto page_vaddr = GuestVirtualAddress(page);
            const auto entry_opt = memory.address_space().page_table().lookup(page_vaddr);
            if (!entry_opt.has_value()) {
                try {
                    memory.map(page, PAGE_SIZE, PageFlags::ReadWrite);
                    transaction.record_new_mapping(page);
                } catch (const MemoryFaultException& e) {
                    const auto cat = (e.category() == FaultCategory::AddressOverflow)
                                     ? LoaderErrorCategory::AddressOverflow
                                     : LoaderErrorCategory::MemoryMappingFailed;
                    throw LoaderException(cat, "Failed to map virtual memory for PT_LOAD segment: " + std::string(e.what()));
                }
            } else {
                transaction.record_modified_mapping(page, entry_opt->flags);
                try {
                    memory.protect(page, PAGE_SIZE, PageFlags::ReadWrite);
                } catch (const MemoryFaultException& e) {
                    const auto cat = (e.category() == FaultCategory::AddressOverflow)
                                     ? LoaderErrorCategory::AddressOverflow
                                     : LoaderErrorCategory::MemoryMappingFailed;
                    throw LoaderException(cat, "Failed to protect virtual memory for PT_LOAD segment: " + std::string(e.what()));
                }
            }
        }

        // 2. Load file data into guest memory
        if (ph.p_filesz > 0) {
            memory.load(ph.p_vaddr, parsed_elf.raw_data.data() + ph.p_offset, ph.p_filesz);
        }

        // 3. Zero-fill remaining BSS portion
        if (ph.p_memsz > ph.p_filesz) {
            const auto bss_size = ph.p_memsz - ph.p_filesz;
            const auto bss_vaddr = ph.p_vaddr + ph.p_filesz;
            for (std::size_t i = 0; i < bss_size; ++i) {
                memory.write8(bss_vaddr + i, 0);
            }
        }

        // 4. Apply final architectural page protection (enforcing W^X)
        try {
            memory.protect(page_start, span_size, final_flags);
        } catch (const MemoryFaultException& e) {
            const auto cat = (e.category() == FaultCategory::AddressOverflow)
                             ? LoaderErrorCategory::AddressOverflow
                             : LoaderErrorCategory::MemoryMappingFailed;
            throw LoaderException(cat, "Failed to set permissions for PT_LOAD segment: " + std::string(e.what()));
        }

        // 5. Record segment info
        LoadedSegment seg;
        seg.virtual_address = ph.p_vaddr;
        seg.memory_size = ph.p_memsz;
        seg.file_size = ph.p_filesz;
        seg.elf_flags = ph.p_flags;
        seg.page_flags = final_flags;
        result.segments.push_back(seg);

        result.total_file_bytes += ph.p_filesz;
        result.total_bss_bytes += (ph.p_memsz - ph.p_filesz);
        result.min_vaddr = std::min(result.min_vaddr, ph.p_vaddr);
        result.max_vaddr = std::max(result.max_vaddr, ph.p_vaddr + ph.p_memsz);
    }

    if (result.segments.empty()) {
        result.min_vaddr = 0;
    }

    // 6. Validate Entry Point
    bool entry_found = false;
    bool entry_is_exec = false;

    for (const auto& seg : result.segments) {
        if (result.entry_point >= seg.virtual_address &&
            result.entry_point < seg.virtual_address + seg.memory_size) {
            entry_found = true;
            if (has_flag(seg.page_flags, PageFlags::Execute)) {
                entry_is_exec = true;
            }
            break;
        }
    }

    if (!entry_found) {
        std::ostringstream ss;
        ss << "ELF entry point 0x" << std::hex << result.entry_point
           << " does not reside within any mapped PT_LOAD segment";
        throw LoaderException(LoaderErrorCategory::InvalidEntryPoint, ss.str());
    }

    if (!entry_is_exec) {
        std::ostringstream ss;
        ss << "ELF entry point 0x" << std::hex << result.entry_point
           << " resides in a segment without Execute permission";
        throw LoaderException(LoaderErrorCategory::NonExecutableEntryPoint, ss.str());
    }

    if (!memory.address_space().check_range_accessible(GuestVirtualAddress(result.entry_point), 1, AccessType::Execute)) {
        std::ostringstream ss;
        ss << "ELF entry point 0x" << std::hex << result.entry_point
           << " is not accessible with Execute permission in guest memory";
        throw LoaderException(LoaderErrorCategory::NonExecutableEntryPoint, ss.str());
    }

    // Commit transaction: mappings are permanent
    transaction.commit();
    return result;
}

Elf64LoadResult Elf64Loader::load_file(const std::filesystem::path& path, GuestMemory& memory) {
    const auto parsed = Elf64Parser::parse_file(path);
    return load(parsed, memory);
}

StackAllocation Elf64Loader::setup_user_stack(
    GuestMemory& memory,
    const Elf64LoadResult& load_result,
    std::uint64_t preferred_base,
    std::size_t stack_size,
    std::size_t guard_size) {

    if (!is_page_aligned(preferred_base)) {
        throw LoaderException(LoaderErrorCategory::StackAllocationFailed,
                              "Stack base address must be page aligned");
    }
    if (stack_size == 0 || !is_page_aligned(stack_size)) {
        throw LoaderException(LoaderErrorCategory::StackAllocationFailed,
                              "Stack size must be non-zero and page aligned");
    }
    if (guard_size == 0 || !is_page_aligned(guard_size)) {
        throw LoaderException(LoaderErrorCategory::StackAllocationFailed,
                              "Guard size must be non-zero and page aligned");
    }

    auto check_collision = [&](std::uint64_t start, std::uint64_t end) -> bool {
        for (const auto& seg : load_result.segments) {
            const auto seg_start = seg.virtual_address;
            const auto seg_end = seg.virtual_address + seg.memory_size;
            if (std::max(start, seg_start) < std::min(end, seg_end)) {
                return true;
            }
        }
        for (std::uint64_t p = start; p < end; p += PAGE_SIZE) {
            if (memory.address_space().page_table().is_mapped(GuestVirtualAddress(p))) {
                return true;
            }
        }
        return false;
    };

    std::uint64_t candidate_base = preferred_base;
    bool found_free_region = false;

    if (candidate_base >= guard_size) {
        const auto candidate_guard = candidate_base - guard_size;
        const auto candidate_top = candidate_base + stack_size;
        if (GuestVirtualAddress(candidate_guard).is_canonical() &&
            GuestVirtualAddress(candidate_top - 1).is_canonical() &&
            !check_collision(candidate_guard, candidate_top)) {
            found_free_region = true;
        }
    }

    if (!found_free_region) {
        constexpr std::uint64_t max_user_vaddr = 0x00007FFFFFFFF000ull;
        std::uint64_t search_base = (candidate_base < max_user_vaddr && candidate_base > 0x10000000ull)
                                    ? candidate_base : 0x0000700000000000ull;
        while (search_base >= 0x10000000ull) {
            const auto candidate_guard = search_base - guard_size;
            const auto candidate_top = search_base + stack_size;
            if (GuestVirtualAddress(candidate_guard).is_canonical() &&
                GuestVirtualAddress(candidate_top - 1).is_canonical() &&
                !check_collision(candidate_guard, candidate_top)) {
                candidate_base = search_base;
                found_free_region = true;
                break;
            }
            if (search_base < 0x10000000ull + 0x100000ull) break;
            search_base -= 0x100000ull; // Step down 1 MB
        }
    }

    if (!found_free_region) {
        throw LoaderException(LoaderErrorCategory::StackAllocationFailed,
                              "Failed to locate a collision-free virtual memory region for user stack");
    }

    const auto guard_addr = candidate_base - guard_size;
    const auto stack_top = candidate_base + stack_size;

    // 1. Map Guard Page: PageFlags::GuardPage
    try {
        memory.map(guard_addr, guard_size, PageFlags::GuardPage);
    } catch (const MemoryFaultException& e) {
        throw LoaderException(LoaderErrorCategory::StackAllocationFailed,
                              "Failed to map stack guard page: " + std::string(e.what()));
    }

    // 2. Map Usable Stack: PageFlags::ReadWrite
    try {
        memory.map(candidate_base, stack_size, PageFlags::ReadWrite);
    } catch (const MemoryFaultException& e) {
        memory.unmap(guard_addr, guard_size);
        throw LoaderException(LoaderErrorCategory::StackAllocationFailed,
                              "Failed to map usable stack: " + std::string(e.what()));
    }

    // 3. Align initial RSP to 16-byte boundary (System V AMD64 ABI requirement)
    const auto initial_rsp = stack_top & ~0xFull;

    StackAllocation alloc;
    alloc.guard_address = guard_addr;
    alloc.stack_base = candidate_base;
    alloc.stack_size = stack_size;
    alloc.initial_rsp = initial_rsp;
    return alloc;
}

ExecutionResult Elf64Loader::run_guest_program(Cpu& cpu, std::uint64_t max_instructions) {
    ExecutionResult result;
    try {
        cpu.run(max_instructions);
        result.instructions_executed = cpu.state().instructions_executed;
        if (cpu.state().halted) {
            result.status = ExecutionStatus::Halted;
            result.exit_code = 0;
            result.message = "CPU reached HLT instruction.";
        } else {
            result.status = ExecutionStatus::InstructionLimitReached;
            result.exit_code = 2;
            result.message = "Instruction execution limit reached without HLT.";
        }
    } catch (const std::exception& e) {
        result.instructions_executed = cpu.state().instructions_executed;
        result.status = ExecutionStatus::Faulted;
        result.exit_code = 1;
        result.message = "Guest execution failed with exception: " + std::string(e.what());
    }
    return result;
}

} // namespace nexora
