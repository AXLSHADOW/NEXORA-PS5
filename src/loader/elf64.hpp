#pragma once

#include <cstddef>
#include <cstdint>

namespace nexora {

// Standard ELF64 data types
using Elf64_Addr   = std::uint64_t;
using Elf64_Off    = std::uint64_t;
using Elf64_Half   = std::uint16_t;
using Elf64_Word   = std::uint32_t;
using Elf64_Sword  = std::int32_t;
using Elf64_Xword  = std::uint64_t;
using Elf64_Sxword = std::int64_t;

// ELF Identification indexes
inline constexpr std::size_t EI_MAG0       = 0;
inline constexpr std::size_t EI_MAG1       = 1;
inline constexpr std::size_t EI_MAG2       = 2;
inline constexpr std::size_t EI_MAG3       = 3;
inline constexpr std::size_t EI_CLASS      = 4;
inline constexpr std::size_t EI_DATA       = 5;
inline constexpr std::size_t EI_VERSION    = 6;
inline constexpr std::size_t EI_OSABI      = 7;
inline constexpr std::size_t EI_ABIVERSION = 8;
inline constexpr std::size_t EI_PAD        = 9;
inline constexpr std::size_t EI_NIDENT     = 16;

// ELF Magic Bytes
inline constexpr std::uint8_t ELFMAG0 = 0x7F;
inline constexpr std::uint8_t ELFMAG1 = 'E';
inline constexpr std::uint8_t ELFMAG2 = 'L';
inline constexpr std::uint8_t ELFMAG3 = 'F';

// ELF Class
inline constexpr std::uint8_t ELFCLASSNONE = 0;
inline constexpr std::uint8_t ELFCLASS32   = 1;
inline constexpr std::uint8_t ELFCLASS64   = 2;

// ELF Endianness
inline constexpr std::uint8_t ELFDATANONE = 0;
inline constexpr std::uint8_t ELFDATA2LSB = 1; // Little-endian
inline constexpr std::uint8_t ELFDATA2MSB = 2; // Big-endian

// ELF Version
inline constexpr std::uint8_t EV_NONE    = 0;
inline constexpr std::uint8_t EV_CURRENT = 1;

// ELF Object File Types
inline constexpr Elf64_Half ET_NONE = 0;
inline constexpr Elf64_Half ET_REL  = 1;
inline constexpr Elf64_Half ET_EXEC = 2;
inline constexpr Elf64_Half ET_DYN  = 3;
inline constexpr Elf64_Half ET_CORE = 4;

// Target Architectures
inline constexpr Elf64_Half EM_NONE   = 0;
inline constexpr Elf64_Half EM_386    = 3;
inline constexpr Elf64_Half EM_X86_64 = 62; // AMD x86-64

// Segment Types (p_type)
inline constexpr Elf64_Word PT_NULL         = 0;
inline constexpr Elf64_Word PT_LOAD         = 1;
inline constexpr Elf64_Word PT_DYNAMIC      = 2;
inline constexpr Elf64_Word PT_INTERP       = 3;
inline constexpr Elf64_Word PT_NOTE         = 4;
inline constexpr Elf64_Word PT_SHLIB        = 5;
inline constexpr Elf64_Word PT_PHDR         = 6;
inline constexpr Elf64_Word PT_TLS          = 7;
inline constexpr Elf64_Word PT_GNU_EH_FRAME = 0x6474e550;
inline constexpr Elf64_Word PT_GNU_STACK    = 0x6474e551;
inline constexpr Elf64_Word PT_GNU_RELRO    = 0x6474e552;

// Segment Permission Flags (p_flags)
inline constexpr Elf64_Word PF_X        = 1u << 0; // Execute
inline constexpr Elf64_Word PF_W        = 1u << 1; // Write
inline constexpr Elf64_Word PF_R        = 1u << 2; // Read
inline constexpr Elf64_Word PF_MASKOS   = 0x0ff00000;
inline constexpr Elf64_Word PF_MASKPROC = 0xf0000000;

// Section Header Types (sh_type)
inline constexpr Elf64_Word SHT_NULL     = 0;
inline constexpr Elf64_Word SHT_PROGBITS = 1;
inline constexpr Elf64_Word SHT_SYMTAB   = 2;
inline constexpr Elf64_Word SHT_STRTAB   = 3;
inline constexpr Elf64_Word SHT_RELA     = 4;
inline constexpr Elf64_Word SHT_HASH     = 5;
inline constexpr Elf64_Word SHT_DYNAMIC  = 6;
inline constexpr Elf64_Word SHT_NOTE     = 7;
inline constexpr Elf64_Word SHT_NOBITS   = 8; // BSS
inline constexpr Elf64_Word SHT_REL      = 9;

#pragma pack(push, 1)

// ELF64 Executable Header (64 bytes)
struct Elf64_Ehdr {
    std::uint8_t e_ident[EI_NIDENT]{};
    Elf64_Half   e_type{0};
    Elf64_Half   e_machine{0};
    Elf64_Word   e_version{0};
    Elf64_Addr   e_entry{0};
    Elf64_Off    e_phoff{0};
    Elf64_Off    e_shoff{0};
    Elf64_Word   e_flags{0};
    Elf64_Half   e_ehsize{0};
    Elf64_Half   e_phentsize{0};
    Elf64_Half   e_phnum{0};
    Elf64_Half   e_shentsize{0};
    Elf64_Half   e_shnum{0};
    Elf64_Half   e_shstrndx{0};
};
static_assert(sizeof(Elf64_Ehdr) == 64, "Elf64_Ehdr must be exactly 64 bytes");

// ELF64 Program Header (56 bytes)
struct Elf64_Phdr {
    Elf64_Word  p_type{0};
    Elf64_Word  p_flags{0};
    Elf64_Off   p_offset{0};
    Elf64_Addr  p_vaddr{0};
    Elf64_Addr  p_paddr{0};
    Elf64_Xword p_filesz{0};
    Elf64_Xword p_memsz{0};
    Elf64_Xword p_align{0};
};
static_assert(sizeof(Elf64_Phdr) == 56, "Elf64_Phdr must be exactly 56 bytes");

// ELF64 Section Header (64 bytes)
struct Elf64_Shdr {
    Elf64_Word  sh_name{0};
    Elf64_Word  sh_type{0};
    Elf64_Xword sh_flags{0};
    Elf64_Addr  sh_addr{0};
    Elf64_Off   sh_offset{0};
    Elf64_Xword sh_size{0};
    Elf64_Word  sh_link{0};
    Elf64_Word  sh_info{0};
    Elf64_Xword sh_addralign{0};
    Elf64_Xword sh_entsize{0};
};
static_assert(sizeof(Elf64_Shdr) == 64, "Elf64_Shdr must be exactly 64 bytes");

#pragma pack(pop)

} // namespace nexora
