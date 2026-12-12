// bananads-jitcycles: the cycles melonDS's ARM64 JIT charges for a compiled block against the interpreter's for the
// same instructions from the same state. melonDS #2813 reports the register jumps (bananads-thunkcheck); its author's
// branch (onnie81/melonDS arm64-jit-branch-cycles) fixes three more places where they part, and this checks those
// (BananaLinux #270, the suspect for Pokemon Black 2's freeze on the handheld): Comp_AddCycles_C(true) put a
// condition-failed instruction's cycles into the block's constant ones, charged whether it ran or not (group 1); the
// ARM7's multiplies added the code cycles twice and the multiplier's width never (group 2); a Thumb MUL charged its
// code cycles twice (group 3). Group 4 is one #2813 left (in both of melonDS's
// JITs): a conditional instruction whose cycles are the same either way charged them only when its condition passed
// (BananaDS patch 0454). Group 5 reads the flags after a multiply (group 2's fix counts with a CMP, which writes the
// host's NZCV, where BananaDS keeps the guest's flags).
//
//   bananads-jitcycles [--frames N] [--set K=V]... [--show N] rom.nds
//     --frames N   frames the game runs first, with the JIT (default 600): the CPUs' timing tables, ITCM size and
//                  protection unit are then the game's own
//     --set K=V    a setting (as bananads.conf's lines), e.g. save.dir= or rtc.fixed=
//     --show N     mismatches printed in full (default 24)
//
// Each case is a few instructions (the one checked, and a branch back to the start) written to a 64-byte slot of its
// own, through the CPU's own writes (ARMv5/ARMv4::DataWrite32: melonDS's JIT invalidation sees them, so no stale block
// runs), in each region (ARM9: ITCM and main RAM; ARM7: main RAM and its WRAM). From one state (registers, the flags
// the condition reads, JumpTo to the start): the block is compiled (ARMJIT::CompileBlock, which also runs it through
// the interpreter, so the CPU and the data word are put back after), then run once through ARM_Dispatch, as
// ARMv5/ARMv4::Execute's loop runs it, with Halted set so that its exit goes back at once (the stop way of the exit
// stubs: no SliceChain9, no next block); then, from the same state again, the interpreter steps the instructions
// (as Execute's interpreter loop: prefetch, condition, the instruction's function or AddCycles_C) until R15 and the T
// bit are those the block left. Compared: the cycles charged (Cycles, and Timestamp in case the exit added them
// there), R0-R15, CPSR, RegionCodeCycles (ARM9) or CodeRegion and CodeCycles (ARM7), and the data word the loads and
// stores use.
// A conditional case runs with its condition passing and failing; one with "cross" is compiled under each and run
// under each (the JIT follows a conditional branch the way it went while compiling, so a block compiled one way and
// run the other leaves through Comp_BranchSpecialBehaviour's exit: the path with Comp_AddCycles_C(true) before it).
// Loads and stores aren't crossed: the JIT keeps the data cycles the compile's run measured (instrs[i].DataCycles),
// stale when the condition failed then, which is melonDS's way and not #2813's.
// The carry is clear in every starting CPSR: the ARM7's MULS clears it in the interpreter (A_MUL's SetC(0)) and the
// JIT's Comp_Mul_Mla leaves it (melonDS's own difference, read in the code, not one of #2813's).
// Slots are fresh per case so that no 16-byte granule is dropped often enough to count as hot self-modifying code
// (BananaDS patch 0017: a hot granule's blocks follow no branch, which would hide the followed-branch paths); a slot in
// a granule the game already made hot is skipped. Pages the game's protection unit doesn't let the ARM9 run or write
// are made so for the check (the regions are counted) and put back after.
//
// Prints a line per CPU, region and group, the mismatches (up to --show), then "group G (...) mismatches X / N" for
// each group and "mismatches X / N"; exit 0 when X is 0 (and N isn't), 1 when not, 2 on a usage or load error.
// aarch64 with BANANADS_JIT=melonds only (melonDS's ARM64 JIT).
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "ARMInterpreter.h"
#include "NDS.h"
#include "config.h"
#include "emu.h"

#if !defined(__aarch64__) || defined(BANANADS_JIT)
#error "bananads-jitcycles checks melonDS's ARM64 JIT: aarch64 with BANANADS_JIT=melonds"
#endif

namespace bananads {
extern int g_log_level;
}
using namespace bananads;

// ARMJIT_A64/ARMJIT_Compiler.cpp: an exit's slot waiting for ARM_Dispatch to link it to the block dispatched next.
// Cleared before and after each run: the game's last exit must not be linked to a test block, nor a test exit to
// anything.
extern "C" uint64_t melonds_jit_link[2];

namespace {

enum { G_CONTROL, G_COND, G_MUL, G_TMUL, G_REGCOND, G_MULFLAGS, G_COUNT };
const char* const kGroupName[G_COUNT] = {"0 (control: unconditional, no multiply)",
                                         "1 (conditions, forceNonConstant: 4cc1148813)",
                                         "2 (multiplies: 68eab0cdf3)", "3 (Thumb MUL: 15cdb1eb0c)",
                                         "4 (regular-cycle conditions: BananaDS patch 0454)",
                                         "5 (flags read after a multiply: 68eab0cdf3's CMP)"};

struct Case {
    const char* name;
    int group;
    bool thumb;
    std::vector<std::pair<uint32_t, uint32_t>> code;   // (offset in the slot, instruction: a word, or a halfword)
    uint32_t start;                                      // where it starts
    bool cond;                                           // EQ: run with Z set (passes) and clear (fails)
    bool cross;                                          // compiled under each, run under each
    int valreg;                                          // the register taking each of vals (-1: none)
    std::vector<uint32_t> vals;
};

// a multiplier's operand of each width the ARM7 counts (1 to 4 significant bytes, signed and unsigned)
const std::vector<uint32_t> kWidths = {0x00000012, 0x000000FF, 0xFFFFFF80, 0x00001234, 0x0000FF00, 0xFFFF8000,
                                       0x00123456, 0xFF800000, 0x12345678, 0x80000000, 0x00000000, 0xFFFFFFFF};

std::vector<Case> cases() {
    // ARM: r0 0x11, r1 the data word's address, r2 0x22, r3 3 (shift amount, multiplier), r4 0x44, r5 the slot + 0x20
    // (a jump target), r6 0x66. B back to the slot's start from +4: EAFFFFFD; from +0x20: EAFFFFF6. Thumb's from +2:
    // E7FD; from +0x10: E7F6.
    std::vector<Case> v;
    // control
    v.push_back({"ADD r0, r2, r4, LSL r3", G_CONTROL, false, {{0, 0xE0820314}, {4, 0xEAFFFFFD}}, 0, false, false, -1, {}});
    v.push_back({"MOV r0, #1", G_CONTROL, false, {{0, 0xE3A00001}, {4, 0xEAFFFFFD}}, 0, false, false, -1, {}});
    v.push_back({"LDR r0, [r1]", G_CONTROL, false, {{0, 0xE5910000}, {4, 0xEAFFFFFD}}, 0, false, false, -1, {}});
    v.push_back({"Thumb LSL r0, r1", G_CONTROL, true, {{0, 0x4088}, {2, 0xE7FD}}, 0, false, false, -1, {}});
    // group 4: conditional instructions with regular cycles (the same whether the condition passes or fails): the JIT
    // charged them only on the way it passed (melonDS's x64 backend too; not #2813's)
    v.push_back({"MOVEQ r0, #1", G_REGCOND, false, {{0, 0x03A00001}, {4, 0xEAFFFFFD}}, 0, true, true, -1, {}});
    v.push_back({"ADDEQ r0, r2, r3", G_REGCOND, false, {{0, 0x00820003}, {4, 0xEAFFFFFD}}, 0, true, true, -1, {}});
    v.push_back({"ADDSEQ r0, r2, r3", G_REGCOND, false, {{0, 0x00920003}, {4, 0xEAFFFFFD}}, 0, true, true, -1, {}});
    // group 1: conditional instructions with irregular cycles, and the forceNonConstant jumps
    // (MOVEQ pc: regular code cycles, then a jump through a register: its failed way must not charge them again)
    v.push_back({"MOVEQ pc, r5", G_COND, false, {{0, 0x01A0F005}, {4, 0xEAFFFFFD}, {0x20, 0xEAFFFFF6}}, 0, true, true,
                 -1, {}});
    v.push_back({"ADDEQ r0, r2, r4, LSL r3", G_COND, false, {{0, 0x00820314}, {4, 0xEAFFFFFD}}, 0, true, true, -1, {}});
    v.push_back({"LDREQ r0, [r1]", G_COND, false, {{0, 0x05910000}, {4, 0xEAFFFFFD}}, 0, true, false, -1, {}});
    v.push_back({"STREQ r2, [r1]", G_COND, false, {{0, 0x05812000}, {4, 0xEAFFFFFD}}, 0, true, false, -1, {}});
    v.push_back({"MULEQ r0, r4, r3", G_COND, false, {{0, 0x00000394}, {4, 0xEAFFFFFD}}, 0, true, true, 3,
                 {0x00000012, 0x12345678}});
    // BEQ +0x20 (followed one way or the other); at +0x20 a B back
    v.push_back({"BEQ forward", G_COND, false, {{0, 0x0A000006}, {4, 0xEAFFFFFD}, {0x20, 0xEAFFFFF6}}, 0, true, true,
                 -1, {}});
    // MOV, then BEQ back to it: compiled taken it ends the block (CONDEXIT/FOLDEXIT); compiled not taken the B at +8
    // follows it
    v.push_back({"BEQ back", G_COND, false, {{0, 0xE3A00001}, {4, 0x0AFFFFFD}, {8, 0xEAFFFFFC}}, 0, true, true, -1, {}});
    v.push_back({"BXEQ r5", G_COND, false, {{0, 0x012FFF15}, {4, 0xEAFFFFFD}, {0x20, 0xEAFFFFF6}}, 0, true, true, -1,
                 {}});
    // Thumb: BEQ +0x10 (Comp_JumpTo with forceNonConstant), and MOV, BEQ back to it, B back
    v.push_back({"Thumb BEQ forward", G_COND, true, {{0, 0xD006}, {2, 0xE7FD}, {0x10, 0xE7F6}}, 0, true, true, -1, {}});
    v.push_back({"Thumb BEQ back", G_COND, true, {{0, 0x2001}, {2, 0xD0FD}, {4, 0xE7FC}}, 0, true, true, -1, {}});
    // (the same with the BEQ at a word's start: at +2 its code cycles are 0 on the ARM9, and a cycle too many there
    // would not show)
    v.push_back({"Thumb BEQ back (at +4)", G_COND, true, {{0, 0x2001}, {2, 0x2202}, {4, 0xD0FC}, {6, 0xE7FB}}, 0, true,
                 true, -1, {}});
    // group 2: the multiplies, the multiplier (r3) of each width
    v.push_back({"MUL r0, r4, r3", G_MUL, false, {{0, 0xE0000394}, {4, 0xEAFFFFFD}}, 0, false, false, 3, kWidths});
    v.push_back({"MULS r0, r4, r3", G_MUL, false, {{0, 0xE0100394}, {4, 0xEAFFFFFD}}, 0, false, false, 3, kWidths});
    v.push_back({"MLA r0, r4, r3, r2", G_MUL, false, {{0, 0xE0202394}, {4, 0xEAFFFFFD}}, 0, false, false, 3, kWidths});
    v.push_back({"UMULL r0, r6, r4, r3", G_MUL, false, {{0, 0xE0860394}, {4, 0xEAFFFFFD}}, 0, false, false, 3, kWidths});
    v.push_back({"UMLAL r0, r6, r4, r3", G_MUL, false, {{0, 0xE0A60394}, {4, 0xEAFFFFFD}}, 0, false, false, 3, kWidths});
    v.push_back({"SMULL r0, r6, r4, r3", G_MUL, false, {{0, 0xE0C60394}, {4, 0xEAFFFFFD}}, 0, false, false, 3, kWidths});
    v.push_back({"SMLAL r0, r6, r4, r3", G_MUL, false, {{0, 0xE0E60394}, {4, 0xEAFFFFFD}}, 0, false, false, 3, kWidths});
    v.push_back({"MLAEQ r0, r4, r3, r2", G_MUL, false, {{0, 0x00202394}, {4, 0xEAFFFFFD}}, 0, true, true, 3,
                 {0x00000012, 0xFFFF8000, 0x12345678}});
    v.push_back({"UMULLEQ r0, r6, r4, r3", G_MUL, false, {{0, 0x00860394}, {4, 0xEAFFFFFD}}, 0, true, true, 3,
                 {0x00000012, 0xFFFF8000, 0x12345678}});
    // group 3: Thumb MUL r0, r1 (the ARM7 counts r0's width), at a word's start (its code cycles count) and at +2
    v.push_back({"Thumb MUL r0, r1", G_TMUL, true, {{0, 0x4348}, {2, 0xE7FD}}, 0, false, false, 0, kWidths});
    v.push_back({"Thumb MUL r0, r1 (at +2)", G_TMUL, true, {{0, 0x46C0}, {2, 0x4348}, {4, 0xE7FC}}, 0, false, false, 0,
                 {0x00000012, 0x00123456, 0x80000000}});
    // group 5: an instruction reading the flags after a multiply. 68eab0cdf3 counts the ARM7's multiplier width with
    // a CMP, which writes the host's NZCV, where patch 0002 keeps the guest's flags to branch on and patch 0007
    // (LAZYFLAGS) keeps them pending. MOVNE r5, #1 after a MULEQ must see the flags as before it (Z set: the MUL
    // runs, the MOV doesn't; Z clear: the other way); after a CMP in the block, its flags; after a MULS, the MUL's.
    // Then a B back (from +8: EAFFFFFC; from +0xC: EAFFFFFB). (No carry set before an ARM7 multiply: see above.)
    const std::vector<uint32_t> two = {0x00000012, 0x12345678};
    for (auto [name, op] : std::vector<std::pair<const char*, uint32_t>>{
             {"MULEQ r0, r4, r3; MOVNE r5, #1", 0x00000394}, {"MLAEQ r0, r4, r3, r2; MOVNE r5, #1", 0x00202394},
             {"UMULLEQ r0, r6, r4, r3; MOVNE r5, #1", 0x00860394}, {"SMLALEQ r0, r6, r4, r3; MOVNE r5, #1", 0x00E60394}})
        v.push_back({name, G_MULFLAGS, false, {{0, op}, {4, 0x13A05001}, {8, 0xEAFFFFFC}}, 0, true, true, 3, two});
    v.push_back({"MULSEQ r0, r4, r3; MOVNE r5, #1", G_MULFLAGS, false, {{0, 0x00100394}, {4, 0x13A05001},
                 {8, 0xEAFFFFFC}}, 0, true, true, 3, {0x00000012, 0x00000000, 0x80000000}});
    // CMP r2, r2 sets Z (and C: no ARM7 multiply follows it unconditionally); CMP r2, r6 clears Z and C
    v.push_back({"CMP r2, r2; MULEQ r0, r4, r3; MOVNE r5, #1", G_MULFLAGS, false, {{0, 0xE1520002}, {4, 0x00000394},
                 {8, 0x13A05001}, {0xC, 0xEAFFFFFB}}, 0, false, false, 3, two});
    v.push_back({"CMP r2, r6; MULEQ r0, r4, r3; MOVNE r5, #1", G_MULFLAGS, false, {{0, 0xE1520006}, {4, 0x00000394},
                 {8, 0x13A05001}, {0xC, 0xEAFFFFFB}}, 0, false, false, 3, two});
    v.push_back({"CMP r2, r6; MUL r0, r4, r3; MOVNE r5, #1", G_MULFLAGS, false, {{0, 0xE1520006}, {4, 0xE0000394},
                 {8, 0x13A05001}, {0xC, 0xEAFFFFFB}}, 0, false, false, 3, two});
    v.push_back({"CMP r2, r6; UMLAL r0, r6, r4, r3; MOVNE r5, #1", G_MULFLAGS, false, {{0, 0xE1520006},
                 {4, 0xE0A60394}, {8, 0x13A05001}, {0xC, 0xEAFFFFFB}}, 0, false, false, 3, two});
    // Thumb: CMP r2, r6; MUL r0, r1 (sets N and Z); BNE +0x10 (B back there); B back
    v.push_back({"Thumb CMP r2, r6; MUL r0, r1; BNE", G_MULFLAGS, true, {{0, 0x42B2}, {2, 0x4348}, {4, 0xD104},
                 {6, 0xE7FB}, {0x10, 0xE7F6}}, 0, false, false, 0, {0x00000012, 0x00000000}});
    return v;
}

// What a run leaves that is compared.
struct Effect {
    int32_t cycles = 0;
    uint32_t r[16] = {};
    uint32_t cpsr = 0;
    int32_t rcc = 0;           // ARM9: RegionCodeCycles
    uint32_t region = 0;       // ARM7: CodeRegion
    int32_t codecycles = 0;    // ARM7: CodeCycles
    int steps = 0;             // the interpreter's instructions
    bool ok = true;
    std::string why;
};

struct Region { const char* name; uint32_t base; };

struct Checker {
    melonDS::NDS& nds;
    int num;
    bool arm9;
    melonDS::ARM& cpu;
    size_t span;
    std::vector<uint8_t> b0;   // the CPU as the game left it
    uint64_t* ts;              // its Timestamp
    uint32_t data_addr;

    Checker(melonDS::NDS& n, int which)
        : nds(n), num(which), arm9(which == 0),
          cpu(which == 0 ? (melonDS::ARM&)n.ARM9 : (melonDS::ARM&)n.ARM7),
          // (the ARM9's bytes up to its ITCM: the big tables after it are only read; all of the ARM7)
          span(which == 0 ? (size_t)((uint8_t*)n.ARM9.ITCM - (uint8_t*)&n.ARM9) : sizeof(melonDS::ARMv4)),
          ts(which == 0 ? &n.ARM9Timestamp : &n.ARM7Timestamp), data_addr(which == 0 ? 0x0200F000 : 0x0200F100) {
        b0.resize(span);
        memcpy(b0.data(), &cpu, span);
    }
    void put(const std::vector<uint8_t>& s) { memcpy((void*)&cpu, s.data(), span); }
    std::vector<uint8_t> take() {
        std::vector<uint8_t> s(span);
        memcpy(s.data(), &cpu, span);
        return s;
    }
    // the CPU's own writes and reads (DataWrite32 calls the JIT's CheckAndInvalidate: ITCM in ARMv5's, the bus's in
    // NDS::ARM9Write32/ARM7Write32); they change DataRegion/DataCycles, so they come before a state is put back
    void write32(uint32_t addr, uint32_t val) { cpu.DataWrite32(addr, val); }
    uint32_t read32(uint32_t addr) {
        uint32_t v = 0;
        cpu.DataRead32(addr, &v);
        return v;
    }

    // ARMv5/ARMv4::Execute's interpreter loop, one instruction (no IRQ: the I bit is set)
    void step() {
        melonDS::ARM& c = cpu;
        if (c.CPSR & 0x20) {
            c.R[15] += 2;
            c.CurInstr = c.NextInstr[0];
            c.NextInstr[0] = c.NextInstr[1];
            if (arm9) {
                if (c.R[15] & 0x2) { c.NextInstr[1] >>= 16; c.CodeCycles = 0; }
                else c.NextInstr[1] = nds.ARM9.CodeRead32(c.R[15], false);
            } else {
                c.NextInstr[1] = nds.ARM7.CodeRead16(c.R[15]);
            }
            melonDS::ARMInterpreter::THUMBInstrTable[(c.CurInstr >> 6) & 0x3FF](&c);
        } else {
            c.R[15] += 4;
            c.CurInstr = c.NextInstr[0];
            c.NextInstr[0] = c.NextInstr[1];
            c.NextInstr[1] = arm9 ? nds.ARM9.CodeRead32(c.R[15], false) : nds.ARM7.CodeRead32(c.R[15]);
            if (c.CheckCondition(c.CurInstr >> 28))
                melonDS::ARMInterpreter::ARMInstrTable[((c.CurInstr >> 4) & 0xF) | ((c.CurInstr >> 16) & 0xFF0)](&c);
            else if (arm9 && (c.CurInstr & 0xFE000000) == 0xFA000000)
                melonDS::ARMInterpreter::A_BLX_IMM(&c);
            else
                c.AddCycles_C();
        }
    }

    void record(Effect& e, int32_t cycles) {
        e.cycles = cycles;
        memcpy(e.r, cpu.R, sizeof(e.r));
        e.cpsr = cpu.CPSR;
        if (arm9) e.rcc = nds.ARM9.RegionCodeCycles;
        else e.region = cpu.CodeRegion, e.codecycles = cpu.CodeCycles;
    }

    bool lookup(melonDS::JitBlockEntry& entry) {
        const uint32_t addr = cpu.R[15] - ((cpu.CPSR & 0x20) ? 2 : 4);
        uint64_t* entries;
        uint32_t start, size;
        if (!nds.JIT.SetupExecutableRegion(num, addr, entries, start, size)) return false;
        entry = nds.JIT.LookUpBlock(num, entries, addr - start, addr);
        return entry != nullptr;
    }

    // the compiled block, from the state s
    Effect jit(const std::vector<uint8_t>& s) {
        Effect e;
        put(s);
        melonDS::JitBlockEntry entry;
        if (!lookup(entry)) {
            e.ok = false;
            e.why = "no compiled block";
            return e;
        }
        const int32_t c0 = cpu.Cycles;
        const uint64_t t0 = *ts;
        melonds_jit_link[0] = melonds_jit_link[1] = 0;
        cpu.Halted = 1;   // (StopExecution: the block's exit goes back to the loop, here)
        ARM_Dispatch(&cpu, entry, nds.JIT.Memory.FastMemStart(num));
        melonds_jit_link[0] = melonds_jit_link[1] = 0;
        cpu.Halted = 0;
        record(e, (int32_t)(cpu.Cycles - c0) + (int32_t)(*ts - t0));
        *ts = t0;
        return e;
    }

    // the interpreter, from the state s, until R15 and the T bit are the block's (want)
    Effect interp(const std::vector<uint8_t>& s, const Effect& want) {
        Effect e;
        put(s);
        const int32_t c0 = cpu.Cycles;
        for (e.steps = 1; e.steps <= 4; e.steps++) {
            step();
            if (cpu.R[15] == want.r[15] && ((cpu.CPSR ^ want.cpsr) & 0x20) == 0) break;
        }
        if (e.steps > 4) {
            e.steps = 4;
            e.ok = false;
            e.why = "the interpreter never reached the block's R15 in 4 instructions";
        }
        record(e, cpu.Cycles - c0);
        return e;
    }
};

std::string hex(uint32_t v) {
    char b[16];
    snprintf(b, sizeof(b), "%08x", v);
    return b;
}

}   // namespace

int main(int argc, char** argv) {
    std::string rom;
    long frames = 600, show = 24;
    std::vector<std::string> sets;
    for (int i = 1; i < argc; i++) {
        std::string s = argv[i];
        if (s == "--frames" && i + 1 < argc) frames = strtol(argv[++i], nullptr, 0);
        else if (s == "--show" && i + 1 < argc) show = strtol(argv[++i], nullptr, 0);
        else if (s == "--set" && i + 1 < argc) sets.push_back(argv[++i]);
        else if (s[0] != '-' && rom.empty()) rom = s;
        else rom.clear(), i = argc;
    }
    if (rom.empty() || frames < 0) {
        fprintf(stderr, "usage: bananads-jitcycles [--frames N] [--set K=V]... [--show N] rom.nds\n");
        return 2;
    }
    g_log_level = 2;

    Config cfg;
    cfg.set("wifi.dns", "off");
    cfg.set("resume.on_start", "off");
    cfg.set("save.dir", "/tmp/bananads-jitcycles");
    cfg.set("render.threaded", "off");
    for (auto& s : sets) cfg.set_line(s);
    cfg.set("jit", "on");
    Emu emu(cfg);
    if (!emu.load_rom(rom)) return 2;
    // (Emu hands out the DS read-only; the check writes the CPUs' state and memory and puts them back)
    melonDS::NDS& nds = const_cast<melonDS::NDS&>(*emu.nds());
    if (!nds.IsJITEnabled()) {
        fprintf(stderr, "bananads-jitcycles: the JIT isn't on\n");
        return 2;
    }
    for (long f = 0; f < frames; f++) {
        emu.run_frame();
        int16_t snd[4096 * 2];
        while (emu.audio(snd, 4096) > 0) {}
    }
    printf("after %ld frames: ARM9 ITCM size %08x; ARM9 pc %08x, ARM7 pc %08x; JIT max block %d, branch following %s\n",
           frames, nds.ARM9.ITCMSize, nds.ARM9.R[15], nds.ARM7.R[15], nds.JIT.GetMaxBlockSize(),
           nds.JIT.BranchOptimizationsEnabled() ? "on" : "off");

    const std::vector<Case> all = cases();
    int bad[G_COUNT] = {}, n[G_COUNT] = {}, shown = 0, noexec = 0, hot = 0;
    const uint64_t link0 = melonds_jit_link[0], link1 = melonds_jit_link[1];
    for (int num = 0; num < 2; num++) {
        Checker ck(nds, num);
        melonDS::ARM& cpu = ck.cpu;
        const uint32_t itcm = nds.ARM9.ITCMSize;
        std::vector<Region> regions;
        if (num == 0) regions = {{"ITCM", (itcm >= 0x8000 ? itcm - 0x8000 : 0) + 0x6000}, {"main RAM", 0x02004000}};
        else regions = {{"main RAM", 0x02006000}, {"ARM7 WRAM", 0x03806000}};

        // the ARM9's protection unit: every page used readable, writable and executable for the check
        std::vector<std::pair<uint32_t, uint8_t>> pu;
        auto pu_page = [&](uint32_t addr, bool count) {
            if (num != 0) return;
            uint8_t& m = nds.ARM9.PU_Map[addr >> 12];
            for (auto& p : pu) if (p.first == addr >> 12) return;
            pu.push_back({addr >> 12, m});
            if (count && !(m & 0x04)) noexec++;
            m |= 0x07;
        };
        pu_page(ck.data_addr, false);
        for (auto& r : regions) pu_page(r.base, true), pu_page(r.base + 0xFFF, false), pu_page(r.base + 0x1FFF, false);

        // what the check overwrites, put back at the end
        std::vector<std::pair<uint32_t, uint32_t>> saved;
        saved.push_back({ck.data_addr, ck.read32(ck.data_addr)});
        for (auto& r : regions)
            for (uint32_t a = 0; a < 0x2000; a += 4) saved.push_back({r.base + a, ck.read32(r.base + a)});

        for (auto& reg : regions) {
            int rbad[G_COUNT] = {}, rn[G_COUNT] = {};
            uint32_t slot = reg.base;
            for (const Case& cs : all) {
                // a fresh slot, not in a granule the game made hot
                auto is_hot = [&](uint32_t a) {
                    const uint32_t local = nds.JIT.LocaliseCodeAddress(num, a);
                    return local && nds.JIT.IsHotSmc(local);
                };
                while (slot < reg.base + 0x2000 - 0x40 && (is_hot(slot) || is_hot(slot + 0x10) || is_hot(slot + 0x20)))
                    slot += 0x40, hot++;
                if (slot >= reg.base + 0x2000 - 0x40) {
                    printf("ARM%d %s: out of slots\n", num ? 7 : 9, reg.name);
                    break;
                }
                const uint32_t base = slot;
                slot += 0x40;
                ck.put(ck.b0);
                // the slot: a branch to itself everywhere (nothing runs past the case), then the case's instructions
                uint8_t img[0x40];
                for (uint32_t o = 0; o < 0x40; o += 4) {
                    const uint32_t w = cs.thumb ? 0xE7FEE7FE : 0xEAFFFFFE;
                    memcpy(img + o, &w, 4);
                }
                for (auto& [off, ins] : cs.code) {
                    if (cs.thumb) { const uint16_t h = (uint16_t)ins; memcpy(img + off, &h, 2); }
                    else memcpy(img + off, &ins, 4);
                }
                for (uint32_t o = 0; o < 0x40; o += 4) {
                    uint32_t w;
                    memcpy(&w, img + o, 4);
                    ck.write32(base + o, w);
                }
                const uint32_t data = 0x5A5A0000u | (base & 0xFFFF);

                // the state: the game's, with these registers and flags, at the case's start
                auto state = [&](bool zset, uint32_t val) {
                    ck.write32(ck.data_addr, data);
                    ck.put(ck.b0);
                    cpu.Halted = 0;
                    cpu.IRQ = 0;
                    cpu.IdleLoop = 0;
                    const uint32_t regs[8] = {0x11, ck.data_addr, 0x22, 3, 0x44, base + 0x20, 0x66, 0x77};
                    for (int r = 0; r < 8; r++) cpu.R[r] = regs[r];
                    if (cs.valreg >= 0) cpu.R[cs.valreg] = val;
                    // the game's mode and F bit; IRQs masked; Z as asked, N, C, V clear
                    cpu.CPSR = (cpu.CPSR & 0x5F) | 0x80 | (zset ? 0x40000000u : 0);
                    // (the ARM9's JumpTo renews CodeMem, where the interpreter fetches from, only when the region
                    // changes, and the JIT's own jumps never do: after the game's frames it can be another region's)
                    cpu.SetupCodeMem(base + cs.start);
                    cpu.JumpTo((base + cs.start) | (cs.thumb ? 1 : 0), false);
                    return ck.take();
                };
                const std::vector<uint32_t> vals = cs.vals.empty() ? std::vector<uint32_t>{0} : cs.vals;
                const int nstates = cs.cond ? 2 : 1;
                for (int c = 0; c < nstates; c++) {
                    // compiled from this state (a rewrite of the first word drops the block compiled before)
                    if (c) {
                        uint32_t w;
                        memcpy(&w, img + (cs.start & ~3u), 4);
                        ck.write32(base + (cs.start & ~3u), w);
                    }
                    ck.put(state(c == 0, vals[0]));
                    nds.JIT.CompileBlock(&cpu);
                    for (int r = 0; r < nstates; r++) {
                        if (r != c && !cs.cross) continue;
                        for (uint32_t val : vals) {
                            const std::vector<uint8_t> s = state(r == 0, val);
                            const Effect got = ck.jit(s);
                            const uint32_t mem_got = ck.read32(ck.data_addr);
                            ck.write32(ck.data_addr, data);
                            const Effect want = ck.interp(s, got);
                            const uint32_t mem_want = ck.read32(ck.data_addr);
                            std::string diff;
                            if (mem_got != mem_want) diff += " data word " + hex(mem_want) + "/" + hex(mem_got) + ";";
                            if (!got.ok) diff += " " + got.why + ";";
                            if (!want.ok) diff += " " + want.why + ";";
                            if (got.cycles != want.cycles)
                                diff += " cycles: interpreter +" + std::to_string(want.cycles) + ", JIT +" +
                                        std::to_string(got.cycles) + ";";
                            for (int i = 0; i < 16; i++)
                                if (got.r[i] != want.r[i])
                                    diff += " r" + std::to_string(i) + " " + hex(want.r[i]) + "/" + hex(got.r[i]) + ";";
                            if (got.cpsr != want.cpsr) diff += " cpsr " + hex(want.cpsr) + "/" + hex(got.cpsr) + ";";
                            if (got.rcc != want.rcc)
                                diff += " RegionCodeCycles " + std::to_string(want.rcc) + "/" + std::to_string(got.rcc) + ";";
                            if (got.region != want.region || got.codecycles != want.codecycles)
                                diff += " CodeRegion/CodeCycles " + std::to_string(want.region) + "," +
                                        std::to_string(want.codecycles) + "/" + std::to_string(got.region) + "," +
                                        std::to_string(got.codecycles) + ";";
                            rn[cs.group]++;
                            n[cs.group]++;
                            if (diff.empty()) continue;
                            rbad[cs.group]++;
                            bad[cs.group]++;
                            if (shown++ < show) {
                                printf("ARM%d %s %08x %s", num ? 7 : 9, reg.name, base, cs.name);
                                if (cs.cond)
                                    printf(" (compiled %s, run %s)", c == 0 ? "passing" : "failing",
                                           r == 0 ? "passing" : "failing");
                                if (cs.valreg >= 0) printf(" r%d=%08x", cs.valreg, val);
                                printf(", %d instructions:%s\n", want.steps, diff.c_str());
                            }
                        }
                    }
                }
            }
            for (int g = 0; g < G_COUNT; g++)
                if (rn[g])
                    printf("  ARM%d %-10s group %d: %d of %d differ\n", num ? 7 : 9, reg.name, g, rbad[g], rn[g]);
        }

        // put back what the check wrote, then the CPU and the protection unit
        ck.put(ck.b0);
        for (auto& [a, v] : saved) ck.write32(a, v);
        ck.put(ck.b0);
        for (auto& [page, m] : pu) nds.ARM9.PU_Map[page] = m;
    }
    melonds_jit_link[0] = link0;
    melonds_jit_link[1] = link1;
    if (noexec) printf("  ARM9: %d of the regions not executable under the game's protection unit, made so\n", noexec);
    if (hot) printf("  %d slots skipped: in granules the game made hot self-modifying code\n", hot);
    int total = 0, total_n = 0;
    for (int g = 0; g < G_COUNT; g++) {
        printf("group %s mismatches %d / %d\n", kGroupName[g], bad[g], n[g]);
        total += bad[g];
        total_n += n[g];
    }
    printf("mismatches %d / %d\n", total, total_n);
    return total || !total_n ? 1 : 0;
}
