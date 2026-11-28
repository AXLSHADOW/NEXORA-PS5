#include "loader/elf64_loader.hpp"
#include "memory/page.hpp"
#include <algorithm>
#include <iomanip>
#include <limits>
#include <sstream>

namespace nexora {

PageFlags Elf64Loader::translate_flags(std::uint32_t elf_flags) noexcept {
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

    Elf64LoadResult result;
    result.entry_point = parsed_elf.entry_point();
    result.min_vaddr = std::numeric_limits<std::uint64_t>::max();
    result.max_vaddr = 0;

    for (const auto& ph : load_segments) {
        if (ph.p_memsz == 0) continue;

        const auto page_start = align_down_page(ph.p_vaddr);
        const auto page_end = align_up_page(ph.p_vaddr + ph.p_memsz);
        const auto span_size = page_end - page_start;

        const auto final_flags = translate_flags(ph.p_flags);

        // 1. Temporarily map/protect range as ReadWrite to permit host data population
        try {
            for (std::uint64_t page = page_start; page < page_end; page += PAGE_SIZE) {
                if (!memory.address_space().page_table().is_mapped(GuestVirtualAddress(page))) {
                    memory.map(page, PAGE_SIZE, PageFlags::ReadWrite);
                } else {
                    memory.protect(page, PAGE_SIZE, PageFlags::ReadWrite);
                }
            }
        } catch (const MemoryFaultException& e) {
            throw LoaderException(LoaderErrorCategory::AddressOverflow,
                                  "Failed to map virtual memory for PT_LOAD segment: " + std::string(e.what()));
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
            throw LoaderException(LoaderErrorCategory::AddressOverflow,
                                  "Failed to set permissions for PT_LOAD segment: " + std::string(e.what()));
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

    return result;
}

Elf64LoadResult Elf64Loader::load_file(const std::filesystem::path& path, GuestMemory& memory) {
    const auto parsed = Elf64Parser::parse_file(path);
    return load(parsed, memory);
}

} // namespace nexora
