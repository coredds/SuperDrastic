// bananads-thunkcheck: melonDS's ARM64 JIT jumps to an address in a register (BX, POP {pc}, LDR pc, MOV pc) through
// small generated functions, Compiler::JumpToFuncs9[3] and JumpToFuncs7[3] (ARMJIT_A64/ARMJIT_Branch.cpp's Gen_JumpTo9
// and Gen_JumpTo7), not through ARMv5::JumpTo / ARMv4::JumpTo as the interpreter and the x64 JIT do. They must charge
// the same cycles: melonDS #2813 found they didn't (a `bx lr` into main RAM 16 cycles instead of 4), the leading
// suspect for Pokemon Black 2's freeze on the handheld (BananaLinux #270). This check calls both on the same CPU
// state and compares what they leave.
//
//   bananads-thunkcheck [--frames N] [--set K=V]... [--show N] rom.nds
//     --frames N   frames the game runs first, with the JIT (default 600): the CPUs' timing tables, ITCM size and
//                  protection unit are then the game's own
//     --set K=V    a setting (as bananads.conf's lines), e.g. save.dir= or rtc.fixed=
//     --show N     mismatches printed in full per CPU (default 16)
//
// For each CPU, thunk kind (0: BX, the target's bit 0 picks ARM or Thumb; 1: from ARM, staying ARM; 2: from Thumb,
// staying Thumb, as Comp_JumpTo picks them), target region, place in a cache line, alignment (0, 2) and mode bit (0,
// 1), and for kind 0 each starting mode: the CPU's state is saved, JumpTo is called with the address the interpreter
// would pass for that kind (kind 1: addr & ~1, kind 2: addr | 1, as ARMInterpreter_ALU.cpp's writes to the PC), and
// Cycles, R[15], CPSR and RegionCodeCycles (ARM9) or CodeRegion and CodeCycles (ARM7) are recorded; the state is put
// back; then the thunk is called through a shim (below) that loads the JIT's registers as a block's `BL` to it has
// them, and the same is recorded. Also checked of the thunk: W4, the next block's address for DynExitA (OptDynAddr,
// BananaDS patch 0007: R[15] less 4 (ARM), or less 2 and | 1 (Thumb)); x5-x17 and x19-x26 unchanged (pinned guest
// registers live in w19 up across the call, patch 0300); and no byte of the CPU written but those named.
// The ARM9's CodeCycles isn't compared: JumpTo leaves the last fetch's there, the thunks never stored it, and the JIT
// stores the instruction's own before anything reads it (ARMJIT_Compiler.cpp, before an interpreter call).
// Where the game's protection unit doesn't let the ARM9 execute (often shared WRAM, the GBA slot), JumpTo would take
// a prefetch abort after charging the fetches, and a thunk never does (the JIT finds no block there): the page is made
// executable for that one JumpTo call, so the cycles of those regions are compared too, and the regions are counted.
//
// Prints "ARM9 mismatches X / N" and "ARM7 mismatches X / N"; exit 0 when both X are 0, 1 when not, 2 on a usage or
// load error. aarch64 with BANANADS_JIT=melonds only (the thunks are melonDS's ARM64 code).
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "NDS.h"
#include "config.h"
#include "emu.h"

#if !defined(__aarch64__) || defined(BANANADS_JIT)
#error "bananads-thunkcheck checks melonDS's ARM64 JIT: aarch64 with BANANADS_JIT=melonds"
#endif

namespace bananads {
extern int g_log_level;
}
using namespace bananads;

// The shim's block, shared with the assembly below (offsets fixed: static_asserts). In: the thunk, RCPU (x29), RCycles
// (w28), RCPSR (w27), the address (w0), and a value per register x5-x26 put there before the call. Out: RCycles,
// RCPSR, W4, and each register's value after the call.
struct ShimIO {
    uint64_t fn;         // 0
    uint64_t cpu;        // 8
    uint64_t cycles;     // 16
    uint64_t cpsr;       // 24
    uint64_t addr;       // 32
    uint64_t w4;         // 40
    uint64_t regs[32];   // 48 + 8 * n: xn
};
static_assert(offsetof(ShimIO, cycles) == 16 && offsetof(ShimIO, w4) == 40 && offsetof(ShimIO, regs) == 48, "shim");

extern "C" void thunkcheck_call(ShimIO* io);
// The JIT's registers (ARMJIT_A64/ARMJIT_Compiler.h: RCPU x29, RCycles w28, RCPSR w27) and the callee-saved ones it
// uses are the caller's to keep, so they are saved here, and x29 is the frame pointer only outside the call.
asm(R"(
    .text
    .p2align 2
    .global thunkcheck_call
    .type thunkcheck_call, %function
thunkcheck_call:
    stp x29, x30, [sp, #-112]!
    stp x19, x20, [sp, #16]
    stp x21, x22, [sp, #32]
    stp x23, x24, [sp, #48]
    stp x25, x26, [sp, #64]
    stp x27, x28, [sp, #80]
    str x0, [sp, #96]
    ldr x1, [x0, #0]
    ldr x29, [x0, #8]
    ldr w28, [x0, #16]
    ldr w27, [x0, #24]
    ldp x5, x6, [x0, #88]
    ldp x7, x8, [x0, #104]
    ldp x9, x10, [x0, #120]
    ldp x11, x12, [x0, #136]
    ldp x13, x14, [x0, #152]
    ldp x15, x16, [x0, #168]
    ldr x17, [x0, #184]
    ldp x19, x20, [x0, #200]
    ldp x21, x22, [x0, #216]
    ldp x23, x24, [x0, #232]
    ldp x25, x26, [x0, #248]
    ldr w0, [x0, #32]
    blr x1
    str x5, [sp, #104]
    ldr x5, [sp, #96]
    str x28, [x5, #16]
    str x27, [x5, #24]
    str x4, [x5, #40]
    str x6, [x5, #96]
    stp x7, x8, [x5, #104]
    stp x9, x10, [x5, #120]
    stp x11, x12, [x5, #136]
    stp x13, x14, [x5, #152]
    stp x15, x16, [x5, #168]
    str x17, [x5, #184]
    stp x19, x20, [x5, #200]
    stp x21, x22, [x5, #216]
    stp x23, x24, [x5, #232]
    stp x25, x26, [x5, #248]
    ldr x6, [sp, #104]
    str x6, [x5, #88]
    ldp x19, x20, [sp, #16]
    ldp x21, x22, [sp, #32]
    ldp x23, x24, [sp, #48]
    ldp x25, x26, [sp, #64]
    ldp x27, x28, [sp, #80]
    ldp x29, x30, [sp], #112
    ret
    .size thunkcheck_call, . - thunkcheck_call
)");

static bool kept_reg(int n) { return n >= 5 && n <= 26 && n != 18; }
static uint64_t canary(int n) { return 0x5ca1ab1e00000000ull | (uint64_t)n << 8 | (uint64_t)(n * 37 & 0xFF); }

// What a jump leaves that the check compares.
struct Effect {
    int32_t cycles = 0;
    uint32_t r15 = 0, cpsr = 0;
    int32_t rcc = 0;                // ARM9: RegionCodeCycles
    uint32_t region = 0;            // ARM7: CodeRegion
    int32_t codecycles = 0;         // ARM7: CodeCycles
    uint32_t w4 = 0;                // the next block's address (OptDynAddr)
    std::string extra;              // the thunk only: registers or CPU bytes it changed that it shouldn't
};

// The state JumpTo changes, put back after it.
struct Saved {
    int32_t cycles;
    uint32_t r15, cpsr, region;
    int32_t codecycles, rcc;
    uint32_t next[2];
    melonDS::MemRegion codemem;
};
static Saved save(melonDS::ARM& c, bool arm9) {
    Saved s{c.Cycles, c.R[15], c.CPSR, c.CodeRegion, c.CodeCycles, 0, {c.NextInstr[0], c.NextInstr[1]}, c.CodeMem};
    if (arm9) s.rcc = ((melonDS::ARMv5&)c).RegionCodeCycles;
    return s;
}
static void restore(melonDS::ARM& c, bool arm9, const Saved& s) {
    c.Cycles = s.cycles;
    c.R[15] = s.r15;
    c.CPSR = s.cpsr;
    c.CodeRegion = s.region;
    c.CodeCycles = s.codecycles;
    c.NextInstr[0] = s.next[0];
    c.NextInstr[1] = s.next[1];
    c.CodeMem = s.codemem;
    if (arm9) ((melonDS::ARMv5&)c).RegionCodeCycles = s.rcc;
}

struct Target { const char* name; uint32_t base; };

int main(int argc, char** argv) {
    std::string rom;
    long frames = 600, show = 16;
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
        fprintf(stderr, "usage: bananads-thunkcheck [--frames N] [--set K=V]... [--show N] rom.nds\n");
        return 2;
    }
    g_log_level = 2;

    Config cfg;
    cfg.set("wifi.dns", "off");
    cfg.set("resume.on_start", "off");
    cfg.set("save.dir", "/tmp/bananads-thunkcheck");
    cfg.set("render.threaded", "off");
    for (auto& s : sets) cfg.set_line(s);
    cfg.set("jit", "on");
    Emu emu(cfg);
    if (!emu.load_rom(rom)) return 2;
    // (Emu hands out the DS read-only; the check writes the CPUs' state and puts it back)
    melonDS::NDS& nds = const_cast<melonDS::NDS&>(*emu.nds());
    if (!nds.IsJITEnabled()) {
        fprintf(stderr, "bananads-thunkcheck: the JIT isn't on\n");
        return 2;
    }
    for (long f = 0; f < frames; f++) {
        emu.run_frame();
        int16_t snd[4096 * 2];
        while (emu.audio(snd, 4096) > 0) {}
    }
    melonDS::Compiler& jit = nds.JIT.JITCompiler;
    printf("after %ld frames: ARM9 ITCM size %08x, DTCM at %08x; ARM9 pc %08x, ARM7 pc %08x; W4 checked: %s\n", frames,
           nds.ARM9.ITCMSize, nds.ARM9.DTCMBase, nds.ARM9.R[15], nds.ARM7.R[15], jit.OptDynAddr ? "yes" : "no");

    static const uint32_t lows[] = {0x00, 0x04, 0x18, 0x1C};   // a cache line's start and end (the next fetch's line)
    int total_bad = 0;
    for (int num = 0; num < 2; num++) {
        const bool arm9 = num == 0;
        melonDS::ARM& cpu = arm9 ? (melonDS::ARM&)nds.ARM9 : (melonDS::ARM&)nds.ARM7;
        std::vector<Target> targets;
        if (arm9) {
            const uint32_t itcm = nds.ARM9.ITCMSize, dtcm = nds.ARM9.DTCMBase;
            // (ITCM's 32 KB repeat up to its size; games run it from the last copy, 01FF8000 when it is 32 MB: the
            // protection unit lets them execute there, not always at 0)
            targets = {{"ITCM", 0x00000100}, {"ITCM's last copy", itcm >= 0x8000 ? itcm - 0x7F00 : 0x100},
                       {"ITCM's end", itcm - 0x20}, {"main RAM", 0x02004000},
                       {"main RAM below DTCM", dtcm - 0x20}, {"DTCM's addresses", dtcm}, {"shared WRAM", 0x03000000},
                       {"VRAM (BG)", 0x06000000}, {"VRAM (LCDC)", 0x06800000}, {"GBA slot", 0x08000000},
                       {"BIOS", 0xFFFF0000}};
        } else {
            targets = {{"BIOS", 0x00000100}, {"main RAM", 0x02004000}, {"shared WRAM", 0x03000000},
                       {"ARM7 WRAM", 0x03800000}, {"VRAM", 0x06000000}, {"GBA slot", 0x08000000}};
        }
        // the CPU's bytes the thunk may write (the rest must stay): up to the ARM9's ITCM (its big tables after it
        // only read) or all of the ARM7
        const size_t span = arm9 ? (size_t)((uint8_t*)nds.ARM9.ITCM - (uint8_t*)&nds.ARM9) : sizeof(melonDS::ARMv4);
        std::vector<uint8_t> before(span), after(span);
        auto allow = [&](std::vector<uint8_t>& v, const void* field, size_t n) {
            size_t off = (size_t)((const uint8_t*)field - (const uint8_t*)&cpu);
            memcpy(&v[off], &before[off], n);
        };
        int n = 0, bad = 0, noexec = 0, shown = 0;
        std::vector<int> region_bad(targets.size()), region_n(targets.size());
        const Saved s0 = save(cpu, arm9);
        for (size_t t = 0; t < targets.size(); t++)
        for (int kind = 0; kind < 3; kind++)
        for (int from = 0; from < 2; from++) {   // the mode the jump starts in: kind 1 ARM, kind 2 Thumb, kind 0 both
            if ((kind == 1 && from == 1) || (kind == 2 && from == 0)) continue;
            for (uint32_t low : lows)
            for (uint32_t align = 0; align <= 2; align += 2)
            for (uint32_t bit = 0; bit <= 1; bit++) {
                const uint32_t addr = targets[t].base + low + align + bit;
                const uint32_t to = kind == 1 ? addr & ~1u : kind == 2 ? addr | 1 : addr;
                const uint32_t start_cpsr = (s0.cpsr & ~0x20u) | (from ? 0x20 : 0);
                // JumpTo, as the interpreter jumps
                restore(cpu, arm9, s0);
                cpu.CPSR = start_cpsr;
                uint8_t* pu = arm9 ? &nds.ARM9.PU_Map[((to & 1) ? to & ~1u : to & ~3u) >> 12] : nullptr;
                const uint8_t pu_was = pu ? *pu : 0;
                if (pu && !(pu_was & 0x04)) {
                    *pu |= 0x04;
                    if (kind == 0 && from == 0 && low == 0 && align == 0 && bit == 0) noexec++;
                }
                cpu.JumpTo(to, false);
                if (pu) *pu = pu_was;
                Effect want;
                want.cycles = cpu.Cycles - s0.cycles;
                want.r15 = cpu.R[15];
                want.cpsr = cpu.CPSR;
                if (arm9) want.rcc = nds.ARM9.RegionCodeCycles;
                else want.region = cpu.CodeRegion, want.codecycles = cpu.CodeCycles;
                const bool thumb = cpu.CPSR & 0x20;
                want.w4 = jit.OptDynAddr ? (cpu.R[15] - (thumb ? 2 : 4)) | (thumb ? 1 : 0) : 0;

                // the thunk, as a block calls it (W0 the register's value, unchanged)
                restore(cpu, arm9, s0);
                cpu.CPSR = start_cpsr;
                memcpy(before.data(), &cpu, span);
                ShimIO io{};
                io.fn = (uint64_t)(arm9 ? jit.JumpToFuncs9 : jit.JumpToFuncs7)[kind];
                io.cpu = (uint64_t)&cpu;
                io.cycles = (uint32_t)s0.cycles;
                io.cpsr = start_cpsr;
                io.addr = addr;
                for (int r = 0; r < 32; r++) io.regs[r] = kept_reg(r) ? canary(r) : 0;
                thunkcheck_call(&io);
                memcpy(after.data(), &cpu, span);
                Effect got;
                got.cycles = (int32_t)(uint32_t)io.cycles - s0.cycles;
                got.r15 = cpu.R[15];
                got.cpsr = (uint32_t)io.cpsr;
                if (arm9) got.rcc = nds.ARM9.RegionCodeCycles;
                else got.region = cpu.CodeRegion, got.codecycles = cpu.CodeCycles;
                got.w4 = jit.OptDynAddr ? (uint32_t)io.w4 : 0;
                for (int r = 0; r < 32; r++)
                    if (kept_reg(r) && io.regs[r] != canary(r)) got.extra += " x" + std::to_string(r) + " changed;";
                allow(after, &cpu.R[15], 4);
                if (arm9) allow(after, &nds.ARM9.RegionCodeCycles, 4);
                else allow(after, &cpu.CodeRegion, 4), allow(after, &cpu.CodeCycles, 4);
                if (after != before) got.extra += " other CPU bytes written;";
                memcpy((void*)&cpu, before.data(), span);   // (all of it: a stray write must not carry to the next)
                restore(cpu, arm9, s0);

                n++;
                region_n[t]++;
                const bool same = want.cycles == got.cycles && want.r15 == got.r15 && want.cpsr == got.cpsr &&
                                  want.rcc == got.rcc && want.region == got.region &&
                                  want.codecycles == got.codecycles && want.w4 == got.w4 && got.extra.empty();
                if (same) continue;
                bad++;
                region_bad[t]++;
                if (shown++ < show) {
                    printf("ARM%d kind %d from %s, W0 %08x (%s): JumpTo(%08x) +%d cycles, r15 %08x, cpsr %08x",
                           arm9 ? 9 : 7, kind, from ? "Thumb" : "ARM", addr, targets[t].name, to, want.cycles,
                           want.r15, want.cpsr);
                    if (arm9) printf(", RegionCodeCycles %d", want.rcc);
                    else printf(", CodeRegion %u, CodeCycles %d", want.region, want.codecycles);
                    if (jit.OptDynAddr) printf(", W4 %08x", want.w4);
                    printf("; thunk +%d, %08x, %08x", got.cycles, got.r15, got.cpsr);
                    if (arm9) printf(", %d", got.rcc);
                    else printf(", %u, %d", got.region, got.codecycles);
                    if (jit.OptDynAddr) printf(", %08x", got.w4);
                    printf("%s\n", got.extra.c_str());
                }
            }
        }
        restore(cpu, arm9, s0);
        for (size_t t = 0; t < targets.size(); t++)
            printf("  ARM%d %-20s %08x: %d of %d differ\n", arm9 ? 9 : 7, targets[t].name, targets[t].base,
                   region_bad[t], region_n[t]);
        if (noexec)
            printf("  ARM9: %d of these regions not executable under the game's protection unit, made so for JumpTo\n",
                   noexec);
        printf("ARM%d mismatches %d / %d\n", arm9 ? 9 : 7, bad, n);
        total_bad += bad;
        if (n == 0) total_bad++;   // (nothing compared is no pass)
    }
    return total_bad ? 1 : 0;
}
