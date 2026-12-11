# Testing BananaDS on a handheld

This kit tests BananaDS on an RG DS or RG DS Plus running ROCKNIX(DS). It checks two things:
- **Correctness on real hardware:** BananaJIT against melonDS's interpreter, on the A55 cores rather than under qemu.
- **Speed:** milestone B in `docs/PLAN.md`. Here, "the JIT" means BananaJIT unless it says melonDS's.

BananaDS has no handheld display path yet (milestone D). So the main test is **headless**: no picture, no sound,
frames as fast as the CPUs go. A desktop-window test under ROCKNIX's sway is optional, at the end.

## Building

For BananaOS on the RG DS and RG DS Plus, the build the image ships is made on a PC and run from the handheld's
scratch folder, beside the shipped `/usr/bin/bananads`. On Ubuntu 24.04 (WSL's will do; keep the build folders in
its own filesystem, not on `/mnt/c` or `/mnt/d`):

```sh
sudo apt-get install -y cmake ninja-build qemu-user qemu-user-static clang lld llvm g++-aarch64-linux-gnu
# arm64 packages beside the PC's: the existing sources restricted to amd64, ports.ubuntu.com for arm64
sudo sed -i '/^Types: deb/a Architectures: amd64' /etc/apt/sources.list.d/ubuntu.sources
printf 'Types: deb\nURIs: http://ports.ubuntu.com/ubuntu-ports/\nSuites: noble noble-updates noble-security\nComponents: main universe restricted multiverse\nArchitectures: arm64\nSigned-By: /usr/share/keyrings/ubuntu-archive-keyring.gpg\n' |
  sudo tee /etc/apt/sources.list.d/ubuntu-ports-arm64.sources
sudo dpkg --add-architecture arm64 && sudo apt-get update
sudo apt-get install -y libdrm-dev:arm64 libasound2-dev:arm64 zlib1g-dev:arm64
# the image's compiler, Bootlin's GCC 14.3 (BananaLinux's Buildroot uses it; the PGO profiles in pgo/ are its)
mkdir -p ~/toolchains && cd ~/toolchains
curl -fsSLO https://toolchains.bootlin.com/downloads/releases/toolchains/aarch64/tarballs/aarch64--glibc--stable-2025.08-1.tar.xz
echo "dfb47eee874eef9e8a7fc042eee4e0a183f444b6bcde6a82fef8f009918389c9  aarch64--glibc--stable-2025.08-1.tar.xz" | sha256sum -c -
tar -xf aarch64--glibc--stable-2025.08-1.tar.xz
```

Then, from the SuperDrastic checkout, with a BananaLinux checkout beside it for its patches to BananaDS:

```sh
export BANANADS_BOOTLIN=~/toolchains/aarch64--glibc--stable-2025.08-1
sh bananads/tools/build-device.sh --bananalinux ../BananaLinux ~/bd-ship     # ~1 min on 12 threads
BANANADS_SSH_KEY=~/.ssh/<key> sh bananads/tools/deploy-device.sh ~/bd-ship root@<handheld>
```

- `build-device.sh` copies the working tree to `<outdir>/src`, applies BananaLinux's patches there, builds with
  `bananads.mk`'s options and Buildroot's flags, and leaves `bananads` and `bananads-difftest`, stripped, in
  `<outdir>` (the log in `<outdir>/build.log`). `--melonds <dir>` builds against a melonDS tree of your own.
  Without `BANANADS_BOOTLIN` it uses Ubuntu's GCC 13, which can't read the PGO profiles: that build ran 5-7%
  slower than the shipped one (`docs/superpowers/results/2026-12-baseline.md`), so don't compare speed with it.
- Bootlin's sysroot has no libdrm or alsa-lib (Buildroot builds its own into its copy). The first build with
  `BANANADS_BOOTLIN` copies the arm64 packages' headers, libraries and `.pc` files (installed above) into
  `$BANANADS_BOOTLIN/aarch64-buildroot-linux-gnu/sysroot/usr` itself; later builds find them there. Nothing to do
  by hand; a fresh unpack of the toolchain gets them again at its first build.
- `deploy-device.sh` puts both in `/data/.research/bin/` on the handheld and prints `bananads --version`.

On the handheld, everything a run writes stays in `/data/.research` (the player's saves, states, settings and logs
are never read or written) and the CPU goes back to the menu's clocks at the end. A headless run isn't input, so
bananad's idle sleep would put the handheld to sleep in the middle of it (ssh drops): bananad skips the sleep while
`/run/banana/awake.pid` holds a live pid, so a script writes its own there when there is none (never over another's,
and the one file written outside `/data/.research` and `/tmp`) and removes it at the end:

```sh
R=/data/.research
# first: the player's game running means no run at all, and the clocks and awake.pid left as they are
pidof bananads drastic >/dev/null && { echo "an emulator is running" >&2; exit 1; }
[ -e /run/banana/awake.pid ] || { echo $$ > /run/banana/awake.pid; AWAKE=1; }
trap 'banana-perf ui; [ -n "${AWAKE:-}" ] && rm -f /run/banana/awake.pid' EXIT
trap 'exit 130' INT TERM HUP
banana-perf superdrastic
BANANADS_DATA=$R/d $R/bin/bananads --config $R/d/none.conf --frontend headless --set save.dir=$R/saves \
  --set state.dir=$R/states --set resume.on_start=off --set resume.on_quit=off --set wifi.dns=off \
  --set render.renderer=gengis --set render.scale=2 --set rtc.fixed=2026-01-01T12:00:00 \
  --set log.file=$R/out/<name>.log --set headless.frames=1800 --set headless.measure_from=600 \
  --set headless.ram_hash=$R/out/<name>.hash <rom.nds>
```

(`$R/d/none.conf` is an empty file; BananaDS opens plain `.nds` only: `unzip -p <zip> '*.nds' > $R/roms/<x>.nds`.)
Two runs' `ram_hash` files compare with `sh tools/ramhash-cmp.sh A B` (the first frame that differs; exit 0 the same)
or `cmp`, never with awk's `a[$1] != $2`: a hash like `5e49545539184363` is a number to awk, infinite, and busybox awk
calls two infinities different (identical runs "parted" at such frames; `docs/superpowers/results/2026-12-repeat.md`).
Keep `rtc.fixed` in runs that are compared: without it the DS clock starts at the current time.

## What's in the kit

| | |
|---|---|
| `bin/bananads-bananajit` | BananaDS with BananaJIT (`jit=off` gives melonDS's interpreter) |
| `bin/bananads-melonjit` | BananaDS with melonDS's own JIT (the comparison) |
| `bin/bananads-difftest-*` | The difference harness (two runs of a ROM compared frame by frame) |
| `roms/stress/{arm,thumb,arm7,arm7-thumb}/` | SuperDrastic's 3D stress ROMs: the ARM9 code as ARM or as Thumb, and with an ARM7 that never halts |
| `roms/diff/` | The DraStic JIT study's differential ROMs (one instruction per test, expected values in `tests*.txt`) |
| `device-test.sh` | Runs everything and writes the report |
| `tools/check_results.py` | Checks a differential ROM's results (needs python3, which ROCKNIX has) |

The binaries are aarch64, linked against the handheld's own glibc (2.39 or newer), SDL2 and ALSA. libstdc++
is linked in.

## Getting the kit

- **From CI:** the newest green `bananads` workflow run on the `claude/bananads` branch has an artifact named
  `bananads-device`:
  ```sh
  gh run download -R JorreFog/SuperDrastic -n bananads-device \
    $(gh run list -R JorreFog/SuperDrastic -b claude/bananads -w bananads -s success -L 1 --json databaseId -q '.[0].databaseId')
  ```
  The zip holds `bananads-device-<commit>.tar.gz`.
- **Or build it:** on an x86-64 Debian/Ubuntu PC, run `sh bananads/tools/package-device.sh` from a SuperDrastic
  checkout of `claude/bananads`. Its header lists the packages it needs.

## Running it

```sh
scp bananads-device-*.tar.gz root@<handheld>:/storage/      # password: rocknix
ssh root@<handheld>
cd /storage && tar xzf bananads-device-*.tar.gz && cd bananads-device
sh device-test.sh                       # ~30-45 min; or: sh device-test.sh --quick   (~10 min)
sh device-test.sh /storage/roms/nds/Game1.nds /storage/roms/nds/Game2.nds   # choose the games
```

- **Before:** no game running. Leave the handheld in the menu (EmulationStation idle), plugged in, and keep it
  the same for the whole run.
- **What it touches:**
  - Saves and states only in `/tmp/bananads-test`, so your saves are never read or written.
  - The CPU governor and limits (policy0): set for the benchmark, put back on exit, Ctrl-C included.
- **Games:** with no paths given, it takes up to three `.nds` files from `/storage/roms/nds`. BananaDS reads
  plain `.nds` only, not `.zip`/`.7z`.
- **Output:** `/storage/bananads-results-<date>.md`, the report, and `.log`, the raw output.
- **Exit code:** 0 when every correctness check passed.

### What it does

1. **Correctness:**
   - The stress ROM's pictures at frames 150/300/450/600, BananaJIT against the interpreter, for all four ROM
     variants.
   - Each BananaJIT fast path off against on, with main RAM compared after every frame: `fastloads`,
     `faststores`, `link`, `mul`, `ldm`, `fastmem7`.
   - The differential ROMs on the interpreter, BananaJIT and melonDS's JIT, against the ARMv5TE values.
   - On qemu all of these pass. On the handheld, a failure would point at something only real hardware does, such
     as instruction-cache flushing after code is written.
2. **Speed:**
   - Headless fps for the interpreter, melonDS's JIT and BananaJIT.
   - On stress L1/L5/L10, L5 with the ARM7 busy, and the games.
   - At the full clock and at 1104 MHz, with 15 s cool-downs.
   - Also, once: the 3D renderer's thread on and off.

## Optional: a desktop window under sway (sound, the microphone, the stylus)

The binaries include SDL2 (`VERSION` says `SDL window: ON`). Under ROCKNIX's sway, a window may come up with
picture and sound.
- This is not the handheld path: sway composites, and the window may span or land on one panel.
- The pad isn't mapped in the window: it reads a keyboard.

So this only checks that it runs, that sound plays, and that the mic reaches the game.

```sh
export $(tr '\0' '\n' < /proc/$(pidof sway)/environ | grep -E '^(XDG_RUNTIME_DIR|WAYLAND_DISPLAY)=')   # sway's own
timeout 60 ./bin/bananads-bananajit --set save.dir=/tmp/bananads-test --set resume.on_start=off \
  --set resume.on_quit=off --set log.file=/storage/bananads-sdl.log /storage/roms/nds/<game>.nds
```

`timeout 60` ends it. Look in `/storage/bananads-sdl.log` for `[sdl]` and `[mic]` lines, and note what showed and
whether there was sound.

## What to send back

- `bananads-results-<date>.md`, the report, and `bananads-results-<date>.log`.
- For any FAIL: the log's lines around it.
- Anything odd: a crash, the handheld getting hot, a game that won't boot. melonDS needs no BIOS, but a game
  that fails with its FreeBIOS is worth naming.
