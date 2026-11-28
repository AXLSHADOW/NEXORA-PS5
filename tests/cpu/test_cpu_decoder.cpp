#include "cpu/cpu.hpp"
#include "cpu/decoder.hpp"
#include "memory/memory.hpp"
#include <stdexcept>
#include <type_traits>
#include <vector>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
} // namespace

namespace nexora {

void run_cpu_decoder_tests() {
    GuestMemory mem(4096);

    // 1. Test NOP (0x90) and HLT (0xF4)
    mem.load(0, {0x90, 0xF4});
    InstructionDecoder decoder(mem);

    auto nop = decoder.decode(0);
    require(nop.mnemonic == Mnemonic::NOP, "Decode 0x90 as NOP");
    require(nop.length == 1, "NOP length should be 1");

    auto hlt = decoder.decode(1);
    require(hlt.mnemonic == Mnemonic::HLT, "Decode 0xF4 as HLT");
    require(hlt.length == 1, "HLT length should be 1");

    // 2. Test REX.W prefix decoding: 48 B8 01 02 03 04 05 06 07 08 (MOV RAX, imm64)
    mem.load(10, {0x48, 0xB8, 1, 2, 3, 4, 5, 6, 7, 8});
    auto mov_rax = decoder.decode(10);
    require(mov_rax.mnemonic == Mnemonic::MOV, "Decode MOV RAX, imm64");
    require(mov_rax.rex.present && mov_rax.rex.w, "REX.W must be set");
    require(mov_rax.op_size == OperandSize::Qword, "Operand size must be Qword");
    require(mov_rax.immediate == 0x0807060504030201ull, "Immediate 64-bit value decoded correctly");
    require(mov_rax.length == 10, "Instruction length should be 10");

    // 3. Test REX.B prefix extending opcode register: 49 B8 ... (MOV R8, imm64)
    mem.load(30, {0x49, 0xB8, 0x11, 0, 0, 0, 0, 0, 0, 0});
    auto mov_r8 = decoder.decode(30);
    require(mov_r8.rex.b, "REX.B must be set");
    require(mov_r8.ea.base_reg == 8, "Register must be R8 (index 8)");

    // 4. Test ModRM decoding: 48 89 C3 (MOV RBX, RAX -> mod=3, reg=0 RAX, rm=3 RBX)
    mem.load(50, {0x48, 0x89, 0xC3});
    auto mov_reg_reg = decoder.decode(50);
    require(mov_reg_reg.mnemonic == Mnemonic::MOV, "Decode MOV r/m, r");
    require(mov_reg_reg.modrm.mod == 3, "Mod should be 3 (direct register)");
    require(mov_reg_reg.modrm.reg == 0, "Reg should be 0 (RAX)");
    require(mov_reg_reg.modrm.rm == 3, "Rm should be 3 (RBX)");

    // 5. Test ModRM memory base + disp8: 48 89 43 10 (MOV [RBX + 0x10], RAX -> mod=1, rm=3, disp=0x10)
    mem.load(60, {0x48, 0x89, 0x43, 0x10});
    auto mov_mem_disp8 = decoder.decode(60);
    require(mov_mem_disp8.ea.mode == AddressingMode::MemoryBaseDisp, "Mode should be MemoryBaseDisp");
    require(mov_mem_disp8.ea.base_reg == 3, "Base reg RBX");
    require(mov_mem_disp8.ea.displacement == 0x10, "Displacement 0x10");

    // 6. Test SIB addressing: 48 89 04 8B (MOV [RBX + RCX * 4], RAX)
    // SIB = 8B -> scale=2 (4x), index=1 (RCX), base=3 (RBX)
    mem.load(70, {0x48, 0x89, 0x04, 0x8B});
    auto mov_sib = decoder.decode(70);
    require(mov_sib.ea.mode == AddressingMode::MemorySib, "Mode should be MemorySib");
    require(mov_sib.ea.scale == 4, "Scale should be 4");
    require(mov_sib.ea.has_index && mov_sib.ea.index_reg == 1, "Index should be RCX");
    require(mov_sib.ea.has_base && mov_sib.ea.base_reg == 3, "Base should be RBX");

    // 7. Test RIP-relative addressing: 48 8B 05 20 00 00 00 (MOV RAX, [RIP + 0x20])
    // mod=0, rm=5 (modrm = 0x05)
    mem.load(80, {0x48, 0x8B, 0x05, 0x20, 0x00, 0x00, 0x00});
    auto mov_rip = decoder.decode(80);
    require(mov_rip.ea.mode == AddressingMode::MemoryRipRelative, "Mode should be MemoryRipRelative");
    require(mov_rip.ea.displacement == 0x20, "Displacement should be 0x20");

    // 8. Test invalid opcode exception handling
    mem.load(100, {0x06}); // 0x06 is invalid in 64-bit mode (PUSH ES)
    bool decode_threw = false;
    try {
        (void)decoder.decode(100);
    } catch (const DecodeException&) {
        decode_threw = true;
    }
    require(decode_threw, "Invalid opcode should throw DecodeException");

    // 9. Prefix ordering: FS then REX (0x64, 0x48, 0x8B, 0xC3)
    mem.load(120, {0x64, 0x48, 0x8B, 0xC3});
    auto fs_rex = decoder.decode(120);
    require(fs_rex.ea.segment == SegmentOverride::FS, "FS then REX: segment should be FS");
    require(fs_rex.rex.present && fs_rex.rex.w, "FS then REX: REX.W should be set");
    require(fs_rex.op_size == OperandSize::Qword, "FS then REX: op size Qword");

    // 10. Prefix ordering: REX then FS (0x48, 0x64, 0x8B, 0xC3)
    // In x86-64, legacy prefix following REX cancels the preceding REX
    mem.load(130, {0x48, 0x64, 0x8B, 0xC3});
    auto rex_fs = decoder.decode(130);
    require(rex_fs.ea.segment == SegmentOverride::FS, "REX then FS: segment should be FS");
    require(!rex_fs.rex.present, "REX then FS: REX should be cancelled by following legacy prefix");

    // 11. Prefix ordering: GS then REX (0x65, 0x48, 0x8B, 0xC3)
    mem.load(140, {0x65, 0x48, 0x8B, 0xC3});
    auto gs_rex = decoder.decode(140);
    require(gs_rex.ea.segment == SegmentOverride::GS, "GS then REX: segment should be GS");
    require(gs_rex.rex.present && gs_rex.rex.w, "GS then REX: REX.W should be set");

    // 12. Prefix ordering: REX then GS (0x48, 0x65, 0x8B, 0xC3)
    mem.load(150, {0x48, 0x65, 0x8B, 0xC3});
    auto rex_gs = decoder.decode(150);
    require(rex_gs.ea.segment == SegmentOverride::GS, "REX then GS: segment should be GS");
    require(!rex_gs.rex.present, "REX then GS: REX should be cancelled");

    // 13. Repeated segment prefixes (0x64, 0x64, 0x64, 0x90)
    mem.load(160, {0x64, 0x64, 0x64, 0x90});
    auto rep_fs = decoder.decode(160);
    require(rep_fs.ea.segment == SegmentOverride::FS, "Repeated FS: segment should be FS");
    require(rep_fs.mnemonic == Mnemonic::NOP, "Repeated FS: mnemonic NOP");
    require(rep_fs.length == 4, "Repeated FS: length 4");

    // 14. Conflicting segment prefixes (0x64, 0x65, 0x90 -> last prefix GS wins)
    mem.load(170, {0x64, 0x65, 0x90});
    auto conflict_seg = decoder.decode(170);
    require(conflict_seg.ea.segment == SegmentOverride::GS, "Conflicting FS/GS: last prefix GS must win");

    // 15. Exactly 15-byte instruction: 5 legacy prefixes + REX + MOV RAX, imm64 = 5 + 1 + 1 + 8 = 15 bytes
    mem.load(180, {0x66, 0x66, 0x66, 0x66, 0x64, 0x48, 0xB8, 1, 2, 3, 4, 5, 6, 7, 8});
    auto exactly_15 = decoder.decode(180);
    require(exactly_15.length == 15, "Instruction length must be exactly 15 bytes");
    require(exactly_15.mnemonic == Mnemonic::MOV, "Mnemonic should be MOV");

    // 16. More than 15-byte instruction: 15 prefix bytes + 1 opcode = 16 bytes -> must throw DecodeException
    std::vector<std::uint8_t> overlong(15, 0x66);
    overlong.push_back(0x90); // 16th byte
    mem.load(200, overlong);
    bool overlong_threw = false;
    try {
        (void)decoder.decode(200);
    } catch (const DecodeException&) {
        overlong_threw = true;
    }
    require(overlong_threw, "Instructions exceeding 15 bytes must throw DecodeException");

    // 17. Truncated prefix sequence at end of mapped memory (4095 is last byte)
    mem.load(4095, {0x64}); // Prefix at very last byte of page, opcode would be unmapped at 4096
    bool trunc_threw = false;
    try {
        (void)decoder.decode(4095);
    } catch (const MemoryFaultException&) {
        trunc_threw = true;
    }
    require(trunc_threw, "Truncated instruction at boundary must throw MemoryFaultException");

    // 18. Unsupported prefix bytes must throw DecodeException deterministically
    const std::vector<std::uint8_t> unsupported_prefixes = {
        0xF0, // LOCK
        0xF2, // REPNE / REPNZ
        0xF3, // REP / REPE / REPZ
        0x67, // Address-size override
        0x2E, // CS segment override / branch not taken
        0x36, // SS segment override
        0x3E, // DS segment override / branch taken
        0x26  // ES segment override
    };
    for (std::size_t i = 0; i < unsupported_prefixes.size(); ++i) {
        const auto pfx = unsupported_prefixes[i];
        const std::uint64_t addr = 300 + i * 4;
        mem.load(addr, {pfx, 0x90}); // Unsupported prefix followed by NOP
        bool pfx_threw = false;
        try {
            (void)decoder.decode(addr);
        } catch (const DecodeException&) {
            pfx_threw = true;
        }
        require(pfx_threw, "Unsupported prefix byte must throw DecodeException");
    }

    // 19. Decoder memory binding ownership (CPU is sole authority)
    GuestMemory mem_other(4096);
    Cpu cpu_binding_test(mem);
    require(cpu_binding_test.is_memory_bound(), "CPU must be memory-bound");
    require(cpu_binding_test.decoder().is_memory_bound(), "Decoder must be memory-bound via CPU");

    cpu_binding_test.bind_memory(mem_other);
    require(cpu_binding_test.bound_memory() == &mem_other, "CPU bound to mem_other");

    cpu_binding_test.unbind_memory();
    require(!cpu_binding_test.is_memory_bound(), "CPU must be unbound");
    require(!cpu_binding_test.decoder().is_memory_bound(), "Decoder must be unbound via CPU");
}

} // namespace nexora
