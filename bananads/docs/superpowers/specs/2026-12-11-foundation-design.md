# BananaDS closer to upstream, and checked on the handheld: the foundation (design)

Status: approved by the owner (2026-12-11), with the builder check's answers folded in. Work happens in our forks (coredds/SuperDrastic, coredds/BananaLinux);
pull requests to Bananalinux come later, each on its own.

## Why

The goal is a better emulator that stays close to upstream melonDS, with stability first. Research on the open
reports (BananaLinux #270, #297, #300, #236, #432, #82, #330, #444, #318, #327, #315, #114, #268, #261, #319,
#441, #174, #260, #245, #301, #347, #281, #370) found:

- The worst bug players meet, the Pokémon Black 2 / White 2 freeze (BananaLinux `docs/investigations/
  2026-11-w2-freezes.md`, #270's Castelia Gym), was narrowed to the JIT but never to a cause. Its "JIT timing
  ruled out" row never ran: `jit.timing` exists only in BananaJIT builds (`src/emu.cpp:772-778`) and the handheld
  ships `-DBANANADS_JIT=melonds`. The fix branch it names (`bef6d71`) exists nowhere.
- The leading suspect is an upstream bug, melonDS #2813 (open, not merged): the ARM64 JIT's register-branch
  thunks (`src/ARMJIT_A64/ARMJIT_Branch.cpp` `Gen_JumpTo9`/`Gen_JumpTo7`) charge the wrong cycles; a `bx lr` into
  main RAM costs 16 cycles instead of 4. Its author's fix is on `onnie81/melonDS` branch `arm64-jit-branch-cycles`
  (4 commits on master: `ARMJIT_ALU.cpp`, `ARMJIT_Branch.cpp`, `ARMJIT_Compiler.cpp`). Our patches 0007 and 0346
  edit the same thunks and keep the bug. x86 builds use the x64 JIT, which our patches don't touch (26 patches
  touch `ARMJIT_A64`, none the x64 back-end), so this class of bug only shows on aarch64.
- melonDS is pinned at `906e9ebb` (2026-08-23), 11 commits behind master `068ef390`; among them `497aa6cd`
  (`SqrtDone` overflow) and `361ffa95` (DSi StopDMAs).
- **Runs aren't repeatable.** On the RG DS Plus (BananaOS 0.7.0, BananaDS 0.1.0), headless, the same command twice:

  | 1800 frames, audio dumped | same run twice, bytes differing of 5 776 728 |
  |---|---|
  | Platinum, defaults | 0 |
  | Platinum, `core.fast_mix=off core.fast_samples=off` | 2 954 |
  | Spirit Tracks, defaults | 0 |
  | Spirit Tracks, fast mix and samples off | 523 735 |

  `docs/JIT.md` states the interpreter against itself is repeatable on the stress ROM; with real games and the
  JIT it isn't, at least on some paths. Until that is understood, a difference between two configurations
  proves nothing.
- The device test kit (`docs/DEVICE-TEST.md`, `tools/package-device.sh`, `tools/device-test.sh`) was written for
  ROCKNIX and BananaJIT, before BananaOS: `/storage`, `.nds` only, BananaJIT first. It has never been run on BananaOS.

## Goals

1. melonDS pinned at current upstream master, our patches rebased onto it, nothing else changed.
2. A headless run of a real game is repeatable: the same command twice gives the same main RAM, frames and
   sound, for every configuration we compare (defaults, each patch's switch off, the interpreter).
3. A device check we run before every change that touches the core: built on this PC, copied to the RG DS Plus,
   run from a scratch folder, reporting what differs. It covers what each "exact" patch claims (on vs off gives
   identical results) and repeatability.
4. melonDS #2813 fixed in BananaDS in a form as close to onnie81's diff as our patches allow, so the patch can be
   dropped when upstream merges it; then the B2W2 freeze retested.

## Non-goals

- Any player-facing fix besides #2813 (the mic steps, WFC, shaders, anti-aliasing, BIOS, …). They come after,
  each checked with this foundation.
- Removing or rewriting our speed patches. A patch is measured when its area is touched; that is how the fork
  shrinks, later.
- BananaJIT (`-DBANANADS_JIT=banana`). The handheld ships melonDS's JIT; BananaJIT is left as it is and stays
  out of the kit unless it builds without work.
- Upstream contributions. #2813's fix is onnie81's to land; we keep ours identical where we can.

## Anti-goals (a failure even if it works)

- Slower on the handheld without saying so: the pin move must keep headless fps within noise of today's
  (measured, `banana-perf superdrastic`). The #2813 fix may cost some speed (correct timing comes first, the
  owner's call); its cost is measured per commit and reported, never hidden.
- A check that passes because it can't see: every comparison is first shown to catch a deliberate difference.
- Anything written outside a scratch folder on the handheld: the player's saves, states, settings and ROMs are
  read only (`/data/.research` is the scratch folder; it holds unpacked test ROMs already).
- A "fix" that only hides a symptom (the freeze doc's own lesson: count battles, check the game still answers).

## Constraints

- Build machine: Windows with WSL (Ubuntu 24.04, x86-64, 12 threads, `aarch64-linux-gnu-g++` 13.3). cmake,
  ninja and qemu-user aren't installed yet. The handheld's glibc is 2.41, so binaries cross-built against WSL's
  aarch64 glibc 2.39 run there.
- The handheld: RG DS Plus, `root@192.168.1.16`, key `~/.ssh/id_ed25519_opencode2`; 4 Cortex-A55, 1 GB RAM; `/data`
  is exFAT and allows exec; `/tmp` is tmpfs. banana-ui runs; a headless run doesn't disturb it. Runs go one at
  a time.
- Its library is zips; the test ROMs are unpacked into `/data/.research/roms`. Present: Pokémon Black/White/
  Black 2/White 2/Platinum/Diamond/HeartGold/SoulSilver, The World Ends With You (USA), Spirit Tracks, Super
  Mario 64 DS, Mario Kart DS, Love Plus and more. No save states exist for them; saves for the freeze spots
  have to be made by playing, or taken from the reports (#270 has a White save attached).
- The shipped BananaDS is `release/0.6.0-bananads` (`b735f96`) plus BananaLinux's own patches
  (`buildroot/patches/bananads/0010`–`0013`); the kit must build what ships, those included.
- Patches are applied by Buildroot in the image and by BananaDS's CMake on a PC (`BANANADS_MELONDS_PATCHES`);
  both must still apply after the pin moves. BananaLinux's `bananads.mk` (`BANANADS_MELONDS_VERSION`) moves with
  the pin when the image is next built.
- Repository conventions: 4 spaces in `bananads/`; comments say why, with the report's number; commit subjects
  "BananaDS: <what is different> (BananaLinux #N)"; `VERSION` untouched. Code is GPL-3.0+ (melonDS's).

## Approaches

Considered for the whole program, with the owner:

- **A. Bug by bug** in priority order. Fastest first fix; repeatability problems would weaken every check.
- **B. Foundation first, then fixes (chosen).** Pin, repeatability, device check, then #2813, then the rest.
  One or two sessions before the first player-facing fix; every fix after comes with evidence.
- **C. Cut the fork first** (measure all ~75 patches, drop the weak). Closest to upstream, but long with no fixes,
  and the A55 likely needs most patches.

Within B, for the comparisons:

- *Interpreter against JIT on real games:* useless as a pass/fail, because melonDS's JIT counts cycles per
  block and timing drifts within frames (`docs/JIT.md`). Kept only for ROMs that compute a result and stop.
- *Each exact patch off against on (chosen as the routine check):* a patch that claims identical results must
  give identical RAM, frames and sound; that needs repeatability first.
- *A build with no patches at all (`BANANADS_MELONDS_PATCHES=OFF`):* the closest to upstream, but BananaDS's
  frontend may use patch APIs (0015 mapped ROM, 0091 snapshot, 0180 mixer tap). Tried once; used if it builds
  with small guards, else the per-patch switches stand in.

## The work, in order

### 1. The pin at upstream master

Move `BANANADS_MELONDS_COMMIT` to `068ef390`, rebase every patch in `bananads/patches/melonds` onto it
(regenerated with `git format-patch` so they apply with `git apply` and Buildroot's `APPLY_PATCHES` alike), build on
the PC and for aarch64, run `ctest`. Done when every patch applies, the tests pass, and headless fps on the
handheld is within noise of the shipped build on the same games.

The pin is never held back. A patch that an upstream commit touches in meaning (0122 with `497aa6cd`'s
`SqrtDone`; the DMA patches 0018, 0020, 0062, 0066, 0082, 0092 with `361ffa95`'s StopDMAs) is adapted so it
keeps its own claim and upstream's fix both; dropped only if adapting is large, with its speed measured (the
builder's call, said in the commit).

### 2. Repeatable runs

Find what makes two identical runs differ (seen with fast mix and samples off; possibly elsewhere: the threads
of the 2D, 3D and polygon-build engines, the ROM read in the background, wall-clock time reaching the emulation,
an uninitialised field). Fix it at its cause; if it's in melonDS itself, check whether upstream has it too.
Done when, on the handheld, each of a few games (Platinum, Spirit Tracks, Black 2, TWEWY, Mario Kart DS) gives
identical main RAM, frames and sound across three runs for each configuration the check uses.

"The configuration" is what players run, not BananaDS's built-in defaults: the settings `run-bananads` passes
(`render.renderer=gengis`, `render.scale=2`, and per game `core.slice`, `core.arm9_mhz`, `core.card_fast` where
its tables set them), headless in place of kms. The stopping rule (the author's call): everything that reaches
the emulated state (main RAM, VRAM, sound) must be repeatable in that configuration and with each switch the
check turns off; a difference only in the pictures handed to the frontend is recorded, not chased. A switch
whose off side can't be made repeatable cheaply is left out of the check and listed as such. A fix that costs
fps beyond noise goes to the owner before it's kept.

### 3. The device check

Bring the kit up to BananaOS: built in WSL, copied with `scp`, run from `/data/.research`, games given as
`.nds` from there (unpacked from the library by the kit). It runs: repeatability (twice each), every patch
switch off against on (the list of switches comes from `docs/SETTINGS.md` and the patches' own `MELONDS_*`
variables), the stress ROMs, and fps. It writes one report; exit 0 only when everything that should be equal
is. Before trusting it, each comparison is shown to catch a deliberate one-byte or one-cycle change.
`docs/DEVICE-TEST.md` is rewritten for BananaOS. A patch found not exact is a finding for the next step, not
fixed here.

Two sizes (the author's call): a **quick** check for every core change, about 15 minutes (two games,
repeatability, and the switches of the patches the change touches), and a **full** one run now and then (every
game, every switch; sub-switches such as the `MELONDS_JIT_NO*` family in groups, split only when a group
differs), which may take hours.

### 4. melonDS #2813

Port all four commits of onnie81's `arm64-jit-branch-cycles` (the owner's call: correct timing and closeness to
upstream before speed) onto our patched tree, one patch per commit, as close to their diffs as 0007, 0346,
PINREGS, LOOPREGS and the other `ARMJIT_A64` patches allow:
- the register-branch thunks (`Gen_JumpTo9`/`Gen_JumpTo7`: the `MemTimings` index, the doubled first fetch, the
  swapped Thumb cases, the ARM7's N/S order);
- `Comp_AddCycles_C`'s run-time cycles for conditional and non-constant paths, the ARM7 multiply cycles, and
  Thumb MUL no longer charged twice.

Checks:
- The thunks as #2813 did: call them directly and compare with `ARMv5::JumpTo`/`ARMv4::JumpTo` on the same CPU
  state, every target region, alignment and mode (0 mismatches; the unfixed build shows many, proving the check
  sees).
- The other three: the cycles a block charges against the interpreter's for the same instructions, on the
  stress and differential ROMs (`bananads-difftest` with a cycle count, or a small harness of the same kind).
- fps on the handheld per commit, reported.
- The device check passes (its quick size).

Then the owner, by hand on the RG DS Plus (same SoC as the RG DS the freeze was found on, so a reproduction
there counts): the shipped build first, then the fixed one, on
- TWEWY's opening credits (after the first frog fight);
- the B2W2 freeze session of the investigation (3 battles, about 8 switches, counted battles, the game still
  answering) on Black 2 at Route 6; #270's own save at Castelia Gym if it's in the report.

The fixed build reaches the player's path without touching the read-only root: `mount --bind
/data/.research/bananads /usr/bin/bananads` (gone at the next reboot), so `run-bananads` and banana-ui run it as
they run the shipped one; the player's own saves are used, as in any play. If the shipped build doesn't freeze
on the Plus, the evidence for the fix is the checks above and upstream's TWEWY reproduction, and the report
says so. If the freeze stays with the fix, the per-patch switches bisect it next. The investigation document
is corrected either way.

## Left to the builder

- How the kit's scripts are laid out, and their names.
- How the repeatability cause is found (bisecting threads and switches is the obvious start).
- The fps noise band (measure the shipped build three times first).
- Tools to install in WSL (cmake, ninja, qemu-user for quick aarch64 checks before the handheld).

## Needs the owner

- Saves at the TWEWY credits and a B2W2 battle spot (found or played to), and the by-hand freeze runs in step 4
  once the fixed build is ready. Only an RG DS Plus is at hand.
