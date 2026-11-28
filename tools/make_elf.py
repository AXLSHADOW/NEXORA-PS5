import struct
import os

def build_demo_elf():
    # Machine code:
    # mov eax, 100    (B8 64 00 00 00)
    # mov ebx, 23     (BB 17 00 00 00)
    # add rax, 20     (48 83 C0 14)
    # hlt             (F4)
    code = bytes([
        0xB8, 0x64, 0x00, 0x00, 0x00,
        0xBB, 0x17, 0x00, 0x00, 0x00,
        0x48, 0x83, 0xC0, 0x14,
        0xF4
    ])

    data_payload = b"NEXORA-PS5-ELF64"

    # Layout:
    # 0x0000: ELF Header (64 bytes)
    # 0x0040: 2 Program Headers (2 * 56 = 112 bytes) -> ends at 0x00B0
    # 0x1000: Code segment (15 bytes) -> VAddr 0x400000
    # 0x2000: Data segment (16 bytes data + 48 bytes BSS = 64 bytes memsz) -> VAddr 0x401000

    ehdr_size = 64
    phdr_size = 56
    num_phdrs = 2

    # Elf64_Ehdr
    e_ident = bytearray(16)
    e_ident[0] = 0x7F
    e_ident[1] = ord('E')
    e_ident[2] = ord('L')
    e_ident[3] = ord('F')
    e_ident[4] = 2 # ELFCLASS64
    e_ident[5] = 1 # ELFDATA2LSB
    e_ident[6] = 1 # EV_CURRENT

    ehdr = struct.pack(
        '<16sHHIQQQIHHHHHH',
        bytes(e_ident),
        2,      # e_type: ET_EXEC
        62,     # e_machine: EM_X86_64
        1,      # e_version: EV_CURRENT
        0x400000, # e_entry
        ehdr_size, # e_phoff
        0,      # e_shoff
        0,      # e_flags
        ehdr_size, # e_ehsize
        phdr_size, # e_phentsize
        num_phdrs, # e_phnum
        64,     # e_shentsize
        0,      # e_shnum
        0       # e_shstrndx
    )

    # Phdr 1: Code (RX)
    # Elf64_Phdr: p_type, p_flags, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align
    # Format: '<IIQQQQQQ'
    phdr1 = struct.pack(
        '<IIQQQQQQ',
        1,       # PT_LOAD
        5,       # PF_R | PF_X
        0x1000,  # p_offset
        0x400000,# p_vaddr
        0x400000,# p_paddr
        len(code), # p_filesz
        len(code), # p_memsz
        0x1000   # p_align
    )

    # Phdr 2: Data (RW)
    phdr2 = struct.pack(
        '<IIQQQQQQ',
        1,       # PT_LOAD
        6,       # PF_R | PF_W
        0x2000,  # p_offset
        0x401000,# p_vaddr
        0x401000,# p_paddr
        len(data_payload), # p_filesz
        64,      # p_memsz (16 bytes file + 48 bytes BSS)
        0x1000   # p_align
    )

    total_size = 0x2000 + len(data_payload)
    output = bytearray(total_size)
    output[0:64] = ehdr
    output[64:64+phdr_size] = phdr1
    output[64+phdr_size:64+2*phdr_size] = phdr2
    output[0x1000:0x1000+len(code)] = code
    output[0x2000:0x2000+len(data_payload)] = data_payload

    os.makedirs('tests/fixtures', exist_ok=True)
    with open('tests/fixtures/fixture_demo.elf', 'wb') as f:
        f.write(output)
    print("Successfully generated tests/fixtures/fixture_demo.elf")

if __name__ == '__main__':
    build_demo_elf()
