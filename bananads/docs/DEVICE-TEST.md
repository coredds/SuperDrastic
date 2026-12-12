# Testing BananaDS on a handheld

BananaDS is tested on an RG DS or RG DS Plus running BananaOS, with the build BananaOS's image ships (melonDS's JIT,
BananaLinux's patches), made on a PC and run from the handheld's scratch folder `/data/.research`, beside the
shipped `/usr/bin/bananads`. Everything runs headless: no picture, no sound, frames as fast as the CPUs go, while
banana-ui stays in its menu. The device check (`tools/device-check.sh`) is run before a change to the core is kept:
its quick size for each change, the full one now and then.

## Building

On Ubuntu 24.04 (WSL's will do; keep the build folders in its own filesystem, not on `/mnt/c` or `/mnt/d`):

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
  `bananads.mk`'s options and Buildroot's flags, and leaves `bananads`, `bananads-difftest`,
  `bananads-thunkcheck` (the JIT's register jumps against `JumpTo`) and `bananads-jitcycles` (its blocks' cycles
  against the interpreter's; both in `docs/JIT.md`), stripped, in `<outdir>` (the log in `<outdir>/build.log`).
  `--melonds <dir>` builds against a melonDS tree of your own.
  Without `BANANADS_BOOTLIN` it uses Ubuntu's GCC 13, which can't read the PGO profiles: that build ran 5-7%
  slower than the shipped one (`docs/superpowers/results/2026-12-baseline.md`), so don't compare speed with it.
- Bootlin's sysroot has no libdrm or alsa-lib (Buildroot builds its own into its copy). The first build with
  `BANANADS_BOOTLIN` copies the arm64 packages' headers, libraries and `.pc` files (installed above) into
  `$BANANADS_BOOTLIN/aarch64-buildroot-linux-gnu/sysroot/usr` itself; later builds find them there. Nothing to do
  by hand; a fresh unpack of the toolchain gets them again at its first build.
- `deploy-device.sh` puts the four (`bananads`, `bananads-difftest`, `bananads-thunkcheck`, `bananads-jitcycles`)
  in `/data/.research/bin/` on the handheld and prints `bananads --version`. With them
  go the device check (`/data/.research/device-check.sh`, `switches.txt`, `known.txt`) and the stress ROMs it runs
  (`/data/.research/stress/{arm,thumb}/`), which it builds with `stressrom/build.py` (clang, lld, llvm).
- Keep a reference build for speed beside it: `/data/.research/bin/bananads-base` is the shipped source's
  (`docs/superpowers/results/2026-12-baseline.md`); a build of the commit a change sits on does as well (copy it
  there under another name).

## The device check

```sh
ssh root@<handheld> sh /data/.research/device-check.sh quick                       # ~15 min, ~20 with --ref
ssh root@<handheld> sh /data/.research/device-check.sh full --ref /data/.research/bin/bananads-base   # ~50 min
```

Options: `--switches <a,b>` (names from `switches.txt`), `--games <a,b>` (`plat`, `st`, `b2`, `twewy`, `mkds`,
`sm64`, a `.nds` in `/data/.research/roms` or a path), `--ref <binary>` (a reference build for the speed part),
`--frames N` (shorter runs, only to try the check itself).

What it does, in the player's configuration (`run-bananads`'s: Gengis at 2x; none of the default games has a timing
of its own) with the DS clock fixed (`rtc.fixed`):

| | quick | full |
|---|---|---|
| Games | Spirit Tracks, Black 2 | Platinum, Spirit Tracks, Black 2, TWEWY, Mario Kart DS |
| Repeat | two processes of the player's run: the same | the same |
| Switches | the lines of `switches.txt` marked `y` (the JIT's and the mixer's) | every line |
| Stress ROMs | the interpreter against the JIT on their result block: ARM and Thumb, L1, L5, L10 | the same |
| Speed | headless fps per game, three rounds | the same |

- **The comparisons.** Each is two processes of `bananads-difftest --every --regs --timing --vram --audio
  --fresh-save --frames 1800 --hashes <file>`, the files compared frame by frame: main RAM, both CPUs' registers,
  the geometry engine's timing, VRAM (banks A-I) and the sound. A switch's process gets its line's settings as
  `--a` and its environment variables exported. Two processes and not one difftest's runs A and B: a setting or
  variable read once per process (`MELONDS_DMABLOCK`, `MELONDS_JIT_NOFASTLDM`, `jit.fastclz`, ...) would keep run
  A's value in run B, and off against on would be the same run twice.
- **A switch that differs** is run off once more: the report says whether its off side repeats (the path isn't
  exact) or doesn't (its off side isn't repeatable, which is a finding of its own). Then split its line into its
  parts (`--switches` runs one) to find which, and put that part on a line of its own above the group: a group whose
  run is that part's, frame for frame, says "the same run as <part>'s off side", so its other parts are seen exact.
  Three such parts were found on melonDS `068ef390` (`loopcode`: Spirit Tracks and TWEWY; `inval16`: Spirit
  Tracks; `lazyflags`: Platinum; `docs/superpowers/results/2026-12-check.md`). They went away with patch 0450
  (melonDS #2813's register jumps; `docs/superpowers/results/2026-12-2813.md`), and `known.txt` (below) is empty.
- **Known findings** (`tools/known.txt`, deployed beside `switches.txt`): `<game> <line> [=<part>]`, a `#` comment
  saying which patch. A listed failure is KNOWN, not counted in the exit code, only when its off side repeats and,
  for `=<part>`, its run is that part's off side byte for byte (the part is run if the check didn't run it). Never
  frame numbers: they move with the JIT's cycles. A listed line that is now the same as the player's run says
  "known, now exact" (take it out). A new finding goes in only once it is recorded in a results file.
- **The stress ROMs** compute a checksum of their first 64 frames' surfaces into a result block
  (`stressrom/main9.c`'s `stress_result`, "DONE" when complete), which `--region` compares: the rest of their RAM
  can't, the JIT's ARM9 boots slower than the interpreter's and their frame counters stay apart.
- **Speed:** headless fps from frame 600 to 1800, the median of three rounds, each run after 30 s idle (and until
  the SoC is back at the round's starting temperature, 180 s at most), under `banana-perf superdrastic`. With
  `--ref` the order is rotated each round and the gap given; within 1.5% is within noise. Speed is reported, never
  failed: a change may cost speed on purpose (the owner's call; the report says so).
- **The report:** `/data/.research/out/check-<date>.md`, the runs' files in `out/check-<date>/` (a `.h` file and
  difftest's output per run, the speed runs' logs). Exit 0 when every comparison is equal or a known finding as
  recorded, and every run exited 0: nothing beyond the recorded findings; 1 when not; 2 when nothing ran (usage,
  files missing, the player's game running).
- **Games:** `.nds` in `/data/.research/roms` (BananaDS opens plain `.nds` only). The check unpacks a missing one
  from the library (`/data/roms/nds/<name>.zip`, read only) itself.

### switches.txt

A line per switch: `<name> <y|n> <the off side...>`, the off side's words `key=value` (settings) or
`NAME=value` (environment variables, upper case). `y` puts it in the quick size. A family is one line (all of
`MELONDS_JIT_NO*` with `jit_no`): everything off at once against everything on; it is split only when it differs.
The file's end lists what is left out and why (not exact by design, off in the player's configuration already,
values rather than switches, readouts, BananaJIT's). A patch that adds a switch adds it to a line here.

To see the check see: a line that must fail, e.g. `sees y core.arm9_mhz=133` (and `sees_env y
BANANADS_CORE_ARM9_MHZ=133` for the environment's way), gives FAIL on that line alone and exit 1
(`docs/superpowers/results/2026-12-check.md`).

### What it touches

Everything a run writes is under `/data/.research` (the runs' saves, `BANANADS_DATA`, the logs) and `/tmp`; the
player's saves, states, settings and ROMs are read only. `/data` outside `/data/.research` (depth 3: names, sizes,
mtimes) is listed before and after, and any change fails the check. It runs nothing while `bananads` or `drastic`
runs (the player's game). A headless run isn't input, so bananad's idle sleep would put the handheld to sleep in the
middle of it (ssh drops): bananad skips the sleep while `/run/banana/awake.pid` holds a live pid, so the check writes
its own there when there is none (never over another's) and removes it at the end. The CPU clocks go back to the
menu's (`banana-perf ui`) at the end, Ctrl-C and a dropped ssh included (it ignores SIGPIPE: a dropped connection
without a terminal sends no hangup, and the next write to it would end the shell past its exit trap; the check runs
to its end and writes its report). Leave the handheld plugged in, and run one
thing at a time.

## Runs of your own

A script of your own keeps the same rules, in this order:

```sh
R=/data/.research
# first: the player's game running means no run at all, and the clocks and awake.pid left as they are
pidof bananads drastic >/dev/null && { echo "an emulator is running" >&2; exit 1; }
[ -e /run/banana/awake.pid ] || { echo $$ > /run/banana/awake.pid; AWAKE=1; }
trap 'banana-perf ui; [ -n "${AWAKE:-}" ] && rm -f /run/banana/awake.pid' EXIT
trap 'exit 130' INT TERM HUP
banana-perf superdrastic
mkdir -p $R/d $R/out && : > $R/d/none.conf
BANANADS_DATA=$R/d $R/bin/bananads --config $R/d/none.conf --frontend headless --set save.dir=$R/saves \
  --set state.dir=$R/states --set resume.on_start=off --set resume.on_quit=off --set wifi.dns=off \
  --set render.renderer=gengis --set render.scale=2 --set rtc.fixed=2026-01-01T12:00:00 \
  --set log.file=$R/out/<name>.log --set headless.frames=1800 --set headless.measure_from=600 \
  --set headless.ram_hash=$R/out/<name>.hash $R/roms/<game>.nds
```

(`$R/d/none.conf` is an empty file, so the player's `bananads.conf` isn't read; an exported `BANANADS_<KEY>` is a
setting and wins over it, so keep the shell's environment clean.) Two runs' `ram_hash` files compare with
`sh tools/ramhash-cmp.sh A B` (the first frame that differs; exit 0 the same) or `cmp`, never with awk's
`a[$1] != $2`: a hash like `5e49545539184363` is a number to awk, infinite, and busybox awk calls two infinities
different (identical runs "parted" at such frames; `docs/superpowers/results/2026-12-repeat.md`). Keep `rtc.fixed`
in runs that are compared: without it the DS clock starts at the current time.

## The ROCKNIX kit

`tools/package-device.sh` and `tools/device-test.sh` are the kit from before BananaOS: ROCKNIX's `/storage`,
BananaJIT against the interpreter, a window under sway. BananaOS ships melonDS's JIT and doesn't use them; they are
kept for a BananaJIT build on ROCKNIX.
