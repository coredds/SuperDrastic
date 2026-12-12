# The core: melonDS, pinned

`CMakeLists.txt` pins melonDS to one commit (`BANANADS_MELONDS_COMMIT`) and applies BananaDS's patches to it,
`patches/melonds/*.patch` in name order (80 at `068ef390`: the JIT's, the scheduler's, the renderers' and the
cycle fixes; `docs/PERF.md` says what they do). BananaDS builds melonDS's `src/` as the `core` library and `src/net`
for slirp and LAN; everything it needs from outside goes through `Platform.h`, which `src/platform.cpp` implements.
BananaDS doesn't build without the patches (`docs/superpowers/results/2026-12-pin.md`, "Stock melonDS"). The
patches are a `git format-patch` series, so moving to a newer commit is a rebase.

Two appliers take the series: CMake's loop (`git apply`, each patch once) for builds from this tree, and BananaLinux's
Buildroot package (`buildroot/package/bananads/bananads.mk`), which downloads melonDS at `BANANADS_MELONDS_VERSION`
and applies the same files with its `APPLY_PATCHES` (`patch -p1`, no fuzz). A patch has to apply with both.

| Pinned | Date | Why |
|---|---|---|
| `906e9ebb27da8c6a715cd7abab4abfe8a8d29427` | 2026-08-24 | the newest master when BananaDS began (2026-10-11) |
| `068ef39083b4983819ee4ee25c748ff4be59f049` | 2026-12-10 | upstream master, `patches/melonds` rebased onto it (BananaLinux #270; 0085 adapted to upstream's `7d8dea42`) |

## Moving to a newer commit

1. Read melonDS's commits since the pin for changes to `Platform.h`, `NDS.h`, `Args.h`, `GPU.h`, `SPU.h`,
   `net/` and `SPI_Firmware.h`, the interfaces BananaDS uses, and for changes to the files the patches touch.
2. Rebase the series. In a melonDS clone, put it on the old pin as commits: `git checkout -b bananads <old pin>`,
   then `git am` the patches in order (for a patch without a mail header, `git apply` it and commit it with the
   author and date of the SuperDrastic commit that added it). Check that the tree equals the old `git apply` loop's.
   Then `git rebase <new commit>` and resolve conflicts; a patch adapted to upstream's change says so in its message.
3. Write the series back with its numbers kept: `git format-patch -N --zero-commit --abbrev=7 <new commit>..bananads`,
   then rename each file to the name it had in `patches/melonds` (format-patch numbers them 0001 up; the series'
   gaps, 0450 and so on, have to stay), LF line endings only.
4. Check both appliers on a fresh copy of the new commit (no `.git`, or `GIT_CEILING_DIRECTORIES` set, so that
   `git apply` doesn't skip files): `git apply` each patch in order, and on another copy `patch -p1
   --no-backup-if-mismatch -F0 < <patch>` each, as `APPLY_PATCHES` does. Both must apply every patch with no fuzz
   and no `.rej`, and give the rebased branch's tree.
5. Change `BANANADS_MELONDS_COMMIT`, build for the PC and for aarch64, and run `ctest` (difftest and, on aarch64,
   thunkcheck and jitcycles want the stress ROM: `python3 stressrom/build.py`).
6. Run the stress ROM headless on both (README) and compare its pictures with the last pin's: the same scene
   at the same frame should come out the same. On a handheld, the device check (`docs/DEVICE-TEST.md`).
7. Add a row to the table above.
8. In BananaLinux, `bananads.mk`'s `BANANADS_MELONDS_VERSION` moves to the new commit in the same commit that moves
   `BANANADS_VERSION` to the SuperDrastic commit with the new pin: the rebased patches don't apply to the old one.

## What BananaDS leaves out of melonDS

The Qt frontend, the OpenGL and compute renderers (desktop GL; the handhelds have GLES, see PLAN.md F), the GDB
stub, netplay's UI, pcap (slirp needs no root), DSi mode (DS games only, as with DraStic; melonDS's DSi needs
real DSi BIOS and NAND dumps).
