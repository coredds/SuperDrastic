# BananaDS foundation: pin at upstream, repeatable runs, device check, melonDS #2813 (implementation plan)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** BananaDS on current upstream melonDS, with runs that repeat, a device check on the RG DS Plus that every
core change goes through, and melonDS #2813's fix (the ARM64 JIT's branch cycles) in, ready for the owner's freeze
runs.

**Architecture:** a WSL cross-build of what the image ships (`tools/build-device.sh`) and a deploy to
`/data/.research` on the handheld; `bananads-difftest` grows VRAM and sound comparison and becomes the
repeatability and patch-switch check (`tools/device-check.sh`); the pin moves by rebasing the patch series; the
#2813 fix comes in as four patches with two aarch64 harnesses (`tools/thunkcheck.cpp`, `tools/jitcycles.cpp`) run
under qemu-user and on the handheld.

**Tech Stack:** C++17, CMake + ninja, aarch64-linux-gnu-g++ 13 (WSL Ubuntu 24.04), qemu-user, busybox ash on the
handheld, git format-patch series.

**Spec:** `bananads/docs/superpowers/specs/2026-12-11-foundation-design.md` (read it first).

## Global Constraints

- Repository: `D:\projects\SuperDrastic` (WSL: `/mnt/d/projects/SuperDrastic`), branch `bananads/foundation`
  (from `4ecd12b`, `release/0.6.0-bananads` `b735f96` plus the PC build fix). Push to `fork` only.
- melonDS's new pin: `068ef390` (upstream master, 2026-12-10). The old pin: `906e9ebb`.
- The handheld: `root@192.168.1.16`, key `C:\Users\david\.ssh\id_ed25519_opencode2`, RG DS Plus, BananaOS 0.7.0,
  glibc 2.41, busybox ash. Writes only under `/data/.research` (and `/tmp`); the player's saves, states,
  settings and ROMs are read only. One emulator run at a time. banana-ui stays running.
- "The player's configuration" is what `run-bananads` (BananaLinux `system/rootfs/usr/libexec/banana/run-bananads`)
  sets: `render.renderer=gengis`, `render.scale=2`, per-game `core.slice` / `core.card_fast` / `core.arm9_mhz`
  from its tables; headless in place of kms.
- The shipped build's options (BananaLinux `buildroot/package/bananads/bananads.mk`): `BANANADS_JIT=melonds`,
  `SDL=OFF`, `ALSA=ON`, `KMS=ON`, `LAN=OFF`, `CPU=cortex-a55`, `LTO=ON`; plus BananaLinux's patches
  `buildroot/patches/bananads/0002,0010-0013` (paths `bananads/...`, applied at the SuperDrastic root).
- fps is measured with `banana-perf superdrastic` set, headless, the player's configuration; "within noise" means
  inside the spread of three runs of the shipped build (Task 1 measures it).
- Code style: 4 spaces in `bananads/`; comments say why, with the report's number. Commit subjects
  `BananaDS: <what is different> (BananaLinux #N)` (#270 for the freeze work, #434-style numbers where one
  applies); bodies say what was wrong, what is done, how it was checked. `VERSION` untouched.
- melonDS patches stay a `git format-patch` series in `bananads/patches/melonds/`, numbered names kept, applying
  with CMake's `git apply` loop and Buildroot's `APPLY_PATCHES` alike.

## Review Focus

1. A run on the handheld that leaves files outside `/data/.research` (a save written beside the ROM, `bananads.conf`
   created, a log in `/data/banana/logs`): every device script runs with `BANANADS_DATA`, `save.dir`, `state.dir`,
   `log.file` inside the scratch folder and `resume.*=off`; Task 4's check lists `/data` before and after and fails
   on any new file outside `/data/.research`.
2. A comparison that can't see: every check (difftest's VRAM and sound, device-check, thunkcheck, jitcycles) is run
   once against a deliberate difference and must report it (Tasks 2, 4, 6, 7 each have that step).
3. A game that saves during the run, so run B starts from run A's save: every A=B comparison uses `--fresh-save`.
4. A patch series that applies on a PC but not in Buildroot (fuzz, CRLF, renamed files): Task 3 applies it with
   `patch -p1 --no-backup-if-mismatch -F0` too, as `APPLY_PATCHES` does.
5. A stopped run (Ctrl-C, ssh dropped) leaving the CPU governor set or a bind mount in place: the device scripts
   restore `banana-perf ui` on exit (trap), and the owner's swap is a bind mount gone at reboot.

---

### Task 1: The shipped build from WSL, deployed, and the baseline

**Files:**
- Create: `bananads/tools/build-device.sh`, `bananads/tools/deploy-device.sh`
- Modify: `bananads/docs/DEVICE-TEST.md` (a "Building" section; the rest is rewritten in Task 4)

**Interfaces:**
- Produces: `sh bananads/tools/build-device.sh [--bananalinux <path>] [--melonds <dir>] <outdir>` → `<outdir>/bananads`,
  `<outdir>/bananads-difftest` (aarch64, stripped). `sh bananads/tools/deploy-device.sh <outdir> [host]` → copies them
  to `/data/.research/bin/` on the handheld. Later tasks build and deploy only through these two.

- [ ] **Step 1: Set up WSL** — `sudo apt-get install -y cmake ninja-build qemu-user qemu-user-static clang lld llvm`;
  arm64 multiarch (`dpkg --add-architecture arm64`, `ports.ubuntu.com` noble sources restricted to `arch=arm64`)
  and `libdrm-dev:arm64 libasound2-dev:arm64 zlib1g-dev:arm64`. Check: `aarch64-linux-gnu-g++ --version`,
  `cmake --version`, `qemu-aarch64 --version` all answer.
- [ ] **Step 2: Write `build-device.sh`** — copies the tree to a build folder, applies BananaLinux's patches there
  when `--bananalinux` is given (`git apply` at the root, in name order), configures with the toolchain file and
  the shipped options above (`PKG_CONFIG_LIBDIR=/usr/lib/aarch64-linux-gnu/pkgconfig`), builds `bananads` and
  `bananads-difftest`, strips. `--melonds <dir>` passes `BANANADS_MELONDS_DIR` (a local melonDS tree; used by
  Tasks 3, 6, 7).
- [ ] **Step 3: Build** — `sh bananads/tools/build-device.sh --bananalinux /mnt/d/projects/BananaLinux /tmp/bd-ship`.
  Expected: both binaries; `file` says `ARM aarch64`; `aarch64-linux-gnu-objdump -p` shows no `GLIBC_2.4[0-9]`.
- [ ] **Step 4: Write `deploy-device.sh` and deploy** — `scp` to `/data/.research/bin/`, `chmod +x`, then on the
  handheld `/data/.research/bin/bananads --version`. Expected: `BananaDS 0.1.0`.
- [ ] **Step 5: Baseline** — on the handheld, headless, the player's configuration, `banana-perf superdrastic`:
  Platinum, Spirit Tracks, Black 2, TWEWY, Mario Kart DS (`/data/.research/roms/*.nds`, unpacked from
  `/data/roms/nds` as needed), 1800 frames, `headless.measure_from=600`, three runs each, with the shipped
  `/usr/bin/bananads` and with ours, plus `headless.ram_hash`. Expected: our ram_hash equals the shipped one's
  for each game (where the shipped build repeats itself); fps within each other's spread. Record the table
  (game, binary, fps ×3, ram_hash equal y/n) in `bananads/docs/superpowers/results/2026-12-baseline.md`.
- [ ] **Step 6: Commit** — the two scripts, the DEVICE-TEST section, the results file.

### Task 2: difftest compares VRAM and sound, and proves it sees

**Files:**
- Modify: `bananads/tools/difftest.cpp`
- Test: `bananads/tests/difftest_test.sh` (new), registered with `add_test(NAME difftest ...)` in `CMakeLists.txt`

**Interfaces:**
- Produces: `bananads-difftest --vram` (all of the DS's VRAM banks A–I in the hash) and `--audio` (the samples
  `SPU::ReadOutput` hands the frontend, per frame, in the hash); with `--every`, the first differing frame names
  what differed: `ram`, `regs`, `timing`, `vram`, `audio`. Exit codes as today (0 same, 1 different, 2 error).

- [ ] **Step 1: Write the failing test** — `difftest_test.sh <difftest> <stress ROM>` (the stress ROM built by
  `stressrom/build.py`, as `package-device.sh` does): (a) `--a jit=off --b jit=off --every --regs --timing --vram
  --audio --frames 300` exits 0; (b) the same with `--b core.arm9_mhz=133` exits 1; (c) a run with
  `--b test.vram_poke=1` (a setting Step 3 adds to difftest only: after frame 100 of run B, one byte of VRAM
  bank A flipped) exits 1 and prints `vram`; (d) with `--b test.audio_poke=1` (one sample of run B's frame 100
  changed) exits 1 and prints `audio`.
- [ ] **Step 2: Run it** — `ctest -R difftest` on the PC build. Expected: FAIL (unknown options).
- [ ] **Step 3: Implement** `--vram`, `--audio` and the two test pokes in `difftest.cpp` (pokes read from run B's
  settings, compiled in always; they cost nothing unset).
- [ ] **Step 4: Run** — `ctest -R difftest` on the PC; then the aarch64 build under `qemu-aarch64 -L
  /usr/aarch64-linux-gnu`. Expected: PASS both.
- [ ] **Step 5: Commit.**

### Task 3: melonDS pinned at upstream master

**Files:**
- Modify: `bananads/CMakeLists.txt:25` (`BANANADS_MELONDS_COMMIT 068ef390…` full hash), every
  `bananads/patches/melonds/*.patch` that needs it, `bananads/docs/PERF.md` / `TRACKING.md` where they name the pin.

**Interfaces:**
- Consumes: Task 1's scripts, Task 2's difftest.
- Produces: a patch series that applies to `068ef390`; the melonDS clone with the series as commits, at
  `~/melonds-work` in WSL (branch `bananads`), which Tasks 6 and 7 add commits to.

- [ ] **Step 1: The series as commits** — in WSL, clone melonDS to `~/melonds-work`, `git checkout -b bananads
  906e9ebb`, `git am` every patch in name order. Expected: all apply (they do today on the old pin).
- [ ] **Step 2: Rebase** — `git rebase 068ef390`. Known clashes: `0085` (`ARMJIT_Global.cpp`, upstream `7d8dea42`),
  patches on `NDS.cpp` near `SqrtDone` (upstream `497aa6cd`). Resolve keeping both the patch's claim and
  upstream's fix; a patch adapted in meaning gets a line in its commit message saying how.
- [ ] **Step 3: Regenerate** — `git format-patch 068ef390..bananads`, each output renamed to the old file name of the
  patch it came from (same order, same count), so numbers and names don't change. Check: `git diff --stat` shows
  only the patches that changed plus line-number shifts.
- [ ] **Step 4: Both appliers** — a fresh `068ef390` tree: the series with `git apply` in order; another fresh tree
  with `patch -p1 --no-backup-if-mismatch -F0` in order. Expected: both clean.
- [ ] **Step 5: Build and test on the PC** — configure fresh (FetchContent at the new pin), `ctest`. Expected: all
  pass.
- [ ] **Step 6: On the handheld** — build-device + deploy; Task 1's baseline runs with the new binary. Expected: fps
  within noise; differences in ram_hash against the old pin are expected only where upstream's commits change
  behaviour (record them; none of the 11 should touch DS games except `SqrtDone` for huge inputs).
- [ ] **Step 7: Stock melonDS, once** — a PC build with `-DBANANADS_MELONDS_PATCHES=OFF` in a build folder of its
  own. Record whether it builds; if it fails only on BananaDS's uses of patch APIs (0015 mapped ROM, 0091 snapshot,
  0180 mixer tap) and small `#ifdef`-style guards would fix it, note them for later; no change made here.
- [ ] **Step 8: Commit** (`BananaDS: melonDS at upstream master 068ef390 …`), results appended to the results file.

### Task 4: Runs that repeat

**Files:** depends on the cause; the investigation notes go to `bananads/docs/superpowers/results/2026-12-repeat.md`.

**Interfaces:**
- Consumes: difftest with `--vram --audio` (Task 2), the new pin (Task 3).
- Produces: a list of configurations proven repeatable (A=B over 1800 frames) and a list of switches left out
  (with why), which Task 5's check reads.

Use superpowers:systematic-debugging for this task.

- [ ] **Step 1: Reproduce** — on the handheld: `bananads-difftest --a <cfg> --b <cfg> --every --regs --timing --vram
  --audio --fresh-save --frames 1800` for Spirit Tracks with `core.fast_mix=off core.fast_samples=off`, three times.
  Expected (today): differs at some frame. Note the first frame and what differed. If difftest's two runs in one
  process repeat but separate processes don't (the result from `hw2.sh`), compare two `bananads` headless
  processes' `ram_hash` files as well, and find out which.
- [ ] **Step 2: Narrow** — one switch at a time: `render.renderer=soft`, Gengis's thread count, the 2D thread
  (`render.2d_thread=off`), the polygon-build worker, the ROM's background read, `jit=off`, `core.slice=64`. The
  first switch that makes it repeat names the area; read its code for host time, thread timing or
  uninitialised state reaching the emulation.
- [ ] **Step 3: Test first** — a check that fails today: a PC test if the cause shows on x86 (a `bananads-tests`
  case or `difftest_test.sh` case), else the device command from Step 1 written into
  `bananads/tools/device-check.sh`'s list in Task 5.
- [ ] **Step 4: Fix at the cause** — in BananaDS's code, or as a new melonDS patch (next free number in the
  `0440`s) if it's in melonDS (then check whether upstream has it too and note it). A fix costing fps beyond noise
  stops here for the owner.
- [ ] **Step 5: Prove** — each of Platinum, Spirit Tracks, Black 2, TWEWY, Mario Kart DS: A=B in the player's
  configuration and with each switch Task 5 will use, three runs. Record the matrix; a switch that can't be made
  repeatable cheaply goes to the left-out list with its reason.
- [ ] **Step 6: Commit** (fix + test + results).

### Task 5: The device check

**Files:**
- Create: `bananads/tools/device-check.sh` (runs on the handheld, busybox ash), `bananads/tools/switches.txt`
- Modify: `bananads/tools/deploy-device.sh` (also copies these and the stress ROMs), `bananads/docs/DEVICE-TEST.md`
  (rewritten for BananaOS: `/data/.research`, zips unpacked by the check, melonDS's JIT, no BananaJIT)

**Interfaces:**
- Consumes: difftest (Task 2), the repeatable list and left-out list (Task 4).
- Produces: `sh /data/.research/device-check.sh quick|full [--switches <names>] [--games <a.nds,…>]`, exit 0 only
  when every comparison is equal; a report `/data/.research/out/check-<date>.md`. `switches.txt`: one switch per
  line, `<name> <settings for off>` (e.g. `fast_mix core.fast_mix=off core.fast_samples=off`), groups as one line
  (`jit_no MELONDS_JIT_NOA=1 MELONDS_JIT_NOB=1 …`), from `docs/SETTINGS.md` and the patches' `MELONDS_*` variables.

- [ ] **Step 1: Write the check** — for each game: repeatability (A=B, player's configuration), then each switch in
  `switches.txt` (quick: the ones `--switches` names, default those the current branch's diff touches; full: all),
  off against on, `difftest --every --regs --timing --vram --audio --fresh-save --frames 1800`; stress ROMs
  L1/L5/L10 interpreter against JIT with `--region`; headless fps. Settings reach difftest as `--a/--b`; switches
  that are environment variables are exported for both runs' process. `trap` restores `banana-perf ui`. Lists
  `/data` (depth 3, names and mtimes, excluding `/data/.research`) before and after and fails on any change.
- [ ] **Step 2: Prove it sees** — run quick with a switch line that changes timing on purpose
  (`sees core.arm9_mhz=133`). Expected: that line FAILs, the rest pass, exit 1. Remove the line.
- [ ] **Step 3: Run quick** (expected under 20 minutes) and **full once** on the new pin. A switch found not exact
  is recorded in the results file as a finding, not fixed here.
- [ ] **Step 4: Commit** (scripts, DEVICE-TEST.md, the report copied to `docs/superpowers/results/`).

### Task 6: #2813, the branch thunks

**Files:**
- Create: `bananads/patches/melonds/0450-ARMJIT_A64-register-branch-thunks-charge-JumpTo-s-cycles.patch`,
  `bananads/tools/thunkcheck.cpp` (aarch64, `BANANADS_JIT=melonds` only, `add_executable(bananads-thunkcheck …)`
  linked like difftest)
- Modify: `bananads/CMakeLists.txt`, `bananads/tools/build-device.sh` (also builds `bananads-thunkcheck`)

**Interfaces:**
- Consumes: `~/melonds-work` branch `bananads` (Task 3); `Compiler::JumpToFuncs9[3]` / `JumpToFuncs7[3]`
  (`ARMJIT_A64/ARMJIT_Compiler.h:282-283`), `ARMv5::JumpTo` / `ARMv4::JumpTo`.
- Produces: `bananads-thunkcheck <rom.nds> [--frames N]` → prints `ARM9 mismatches X / N`, `ARM7 mismatches X / N`;
  exit 0 when both X are 0.

- [ ] **Step 1: Write the check** — run the ROM `--frames` (default 600) with the JIT; then for each CPU, each
  thunk kind (0..2), each target region (ITCM, DTCM-adjacent main RAM, main RAM, shared/ARM7 WRAM, VRAM, GBA slot,
  BIOS), each alignment (0, 2) and mode (ARM/Thumb): save the CPU state, call `JumpTo(addr, …)` and record
  `Cycles`, `R[15]`, `CPSR`, `CodeCycles`/`RegionCodeCycles`; restore; call the thunk through a small aarch64
  shim that loads the registers the compiler's thunks expect (read them from `ARMJIT_Compiler.h`'s register
  names: `RCPU`, `RCycles`, the address in `W0`) and record the same; compare.
- [ ] **Step 2: Run unfixed** — under `qemu-aarch64` with Mario Kart DS and Platinum. Expected: many mismatches
  (#2813 reports 1696/1760 ARM9, 400/720 ARM7 on its build); this proves the check sees.
- [ ] **Step 3: Port** onnie81's `b6606e065a` (`onnie81/melonDS` branch `arm64-jit-branch-cycles`: `git fetch
  https://github.com/onnie81/melonDS arm64-jit-branch-cycles`, `git cherry-pick` onto `~/melonds-work`), resolving
  against 0007/0346/0300 so the thunks match `JumpTo` exactly; keep its message, add "(melonDS #2813, ported onto
  BananaDS's patches)"; `git format-patch -1` to the file above.
- [ ] **Step 4: Run fixed** — thunkcheck under qemu, then on the handheld. Expected: `0 / N` both, exit 0.
- [ ] **Step 5: Device check quick** with `--switches` for the JIT groups, and fps. Expected: repeatable; fps
  change recorded (may drop, the owner accepted a cost; report it).
- [ ] **Step 6: Commit.**

### Task 7: #2813, the other three cycle fixes

**Files:**
- Create: `bananads/patches/melonds/0451-…`, `0452-…`, `0453-…` (from `4cc1148813`, `68eab0cdf3`, `15cdb1eb0c`),
  `bananads/tools/jitcycles.cpp` (`bananads-jitcycles`, aarch64, like thunkcheck)

**Interfaces:**
- Consumes: Task 6's tree and harness pattern.
- Produces: `bananads-jitcycles` → for each case, the cycles the JIT charges for a one-instruction block against the
  interpreter's for the same instruction and state; prints `mismatches X / N`, exit 0 when X is 0.

- [ ] **Step 1: Write the check** — cases: conditional ARM ALU ops passing and failing their condition (ARM9 and
  ARM7, ITCM and main RAM), the `forceNonConstant` paths (`Comp_JumpTo` with it set), ARM7 MUL/MLA/UMULL/SMLAL
  with operands of each multiplier width, Thumb MUL on both CPUs. Each case: the instruction (plus a branch back)
  written to a RAM page, run once by the interpreter and once as a compiled block from the same state, cycles
  compared.
- [ ] **Step 2: Run unfixed** under qemu. Expected: mismatches in each of the three groups (proves it sees).
- [ ] **Step 3: Port** the three commits as in Task 6 Step 3, one patch each, in upstream's order.
- [ ] **Step 4: Run fixed** — jitcycles and thunkcheck, qemu then handheld. Expected: 0 mismatches both.
- [ ] **Step 5: Device check quick**, fps per commit (three binaries: after 0451, 0452, 0453). Record.
- [ ] **Step 6: Commit** (one commit per patch, the harness with the first).

### Task 8: Ready for the owner

**Files:**
- Create: `bananads/docs/superpowers/results/2026-12-2813-owner-runs.md` (what to run and how to report)
- Modify: BananaLinux `docs/investigations/2026-11-w2-freezes.md` (in the BananaLinux fork, its own commit: the
  `jit.timing = exact` row never ran in a melonDS-JIT build; `bef6d71` never published; #2813 as the suspect and
  where the fix is)

- [ ] **Step 1: The owner's build on the handheld** — build-device with everything, deploy as
  `/data/.research/bin/bananads`; the swap: `mount --bind /data/.research/bin/bananads /usr/bin/bananads`, undo
  `umount /usr/bin/bananads` (or reboot). Check from banana-ui: a game starts, and `bananads.log`'s first line is
  the new build (add a build id to `--version`'s line if it isn't distinguishable today).
- [ ] **Step 2: The runs sheet** — shipped build first, then the fixed one: TWEWY credits after the first frog
  fight; Black 2 Route 6: 3 counted battles, ~8 switches, the game still answering; #270's save at Castelia Gym if
  present. What to send back: the `bananads.log` of each session, freeze yes/no, at which battle.
- [ ] **Step 3: Correct the investigation document** (BananaLinux fork, `docs: …` commit).
- [ ] **Step 4: Push** both branches to `fork`; summary to the owner with every result file.
