#include "cpu/decoder.hpp"
#include "memory/memory.hpp"
#include <stdexcept>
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
}

} // namespace nexora
