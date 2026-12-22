# Upstream fixes implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Validate independently reversible fixes for both handheld emulators.

**Architecture:** Use local branches based on BananaDS device e67b15b and SuperDrastic 38ddea84. Keep melonDS changes in the pinned patch series. Use host tests for decisions, AArch64/QEMU for rendering and JIT checks.

**Tech Stack:** C/C++, CMake, CTest, GCC, WSL, QEMU.

**Spec:** `bananads/docs/superpowers/specs/2026-12-22-upstream-validation.md`

## Global Constraints

Keep existing explicit console settings, save paths and governor thresholds. Preserve upstream attribution. No pushes, deployments or commercial ROM fixtures. Compare each change to its own base.

## Review Focus

- DSi-enhanced cartridges remain DS games in auto mode.
- The region mask may exclude the console or the region may be invalid.
- Small palettes, mirrored textures and magnification need separate checks.
- A busy host must not invalidate the governor's simulated strike sequence.
- A Thumb constant invalidated after compilation must be reloaded at the correct address.

### Task 1: DSi boot decisions

**Files:** `bananads/src/emu.cpp`, `bananads/tests/tests.cpp`, `bananads/docs/SETTINGS.md`.

**Interfaces:** `Emu::load_rom`, `Emu::is_dsi()`, direct boot region selection.

- [ ] Test auto unit 0, 2, 3 → DS, DS, DSi; unit 2 with title category `0x00030004` → DSi, forced DS → DS, forced DSi → DSi. Test user region 1 with masks `0x02` (keep) and `0x0c` (fallback), region 32 and no user NAND (fallback).
- [ ] Run `ctest -R host --output-on-failure` and confirm the missed DSiWare and region fallback.
- [ ] Port #30 and #31 separately. Guard header length and region shift.
- [ ] Rebuild and repeat host checks; require all cases to pass. Commit each fix with tests.

### Task 2: Governor test

**Files:** `bananads/tests/cpugov_test.cpp`.

**Interfaces:** `GovFeed`, `Pacer`, simulated cpufreq files.

- [ ] Reproduce `ctest -R cpugov -V` missing the 816 MHz strike at 1104 MHz (seen twice).
- [ ] Separate simulated loads from the 96% early step-up threshold. Preserve the 816 MHz late frame, next-session memory, floor and restoration assertions.
- [ ] Run `ctest -R cpugov --repeat until-fail:3 --output-on-failure` and commit on three passes.

### Task 3: SuperDrastic palette

**Files:** `src/rast/fused.c`, `tools/rast/ut/`.

**Interfaces:** `tex_min_alpha_scan` on format 8, unrelated palette formats unchanged.

- [ ] Use a 59-entry format-8 palette with a distinct sentinel outside the active palette and a final highest index. Run the focused AArch64 test; verify the old scanner includes the sentinel.
- [ ] Port #33. Verify correct minimum for index 0, 58 and 255, including a non-vector tail; run `sh tools/rast/ut/run.sh`. Commit.

### Task 4: Depth comparison

**Files:** `src/rast/` and `bananads/gengis/` fused, NEON, kernel generator and generated assembly; matching raster tests.

**Interfaces:** depth equal attribute bit 14, W-buffer flag bit 3.

- [ ] Check both signs of `0xff, 0x100, 0x1ff, 0x200, 0x201`. Confirm the old Z path rejects `0x1ff`.
- [ ] Port #34 and #35 to their respective branches. Verify Z accepts through `0x200`, W through `0xff`, verify generated kernels and run compiled AArch64 tests under QEMU. Commit separately.

### Task 5: Texture sampling

**Files:** `bananads/gengis/gx.c`, `src/rast/{fused.c,fused.h,hr.c,rast.c}`, matching raster tests.

**Interfaces:** textured spans across 1–4x BananaDS and 2–3x SuperDrastic.

- [ ] Use a synthetic textured quad to exercise missing/repeated texels; retain comparisons for negative steps, zero span length, magnification and untextured pixels.
- [ ] Confirm baseline mismatch, port #64 and #65, repeat the image checks and capture timing on identical workloads. Commit separately. Treat QEMU timing as diagnostic only.

### Task 6: Thumb literals

**Files:** `bananads/patches/melonds/0455-*.patch`, `bananads/tests/`, `bananads/CMakeLists.txt`.

**Interfaces:** melonDS Thumb PC-relative load, interpreter and x64/A64 JIT.

- [ ] Exercise a Thumb instruction at address `2 mod 4`, change its compiled pool word to `0x4a8` and require that exact value after invalidation. Compare with a word-aligned instruction.
- [ ] Confirm the JIT mismatch before changing either backend. Apply the aligned Thumb PC base on the retry in both backends and preserve ARM behavior.
- [ ] Rebuild and run the regression on x64 and AArch64 under QEMU. Run `ctest --output-on-failure` with `BANANA_RNDS_FONTS` set, and the ARM64 JIT checks. Commit verified fixes and document any remaining validation gaps.
