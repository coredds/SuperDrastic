# The baseline: the shipped BananaDS against builds from WSL (BananaLinux #270)

Task 1 of the foundation plan (`docs/superpowers/plans/2026-12-11-foundation.md`): is a build from a PC
(`tools/build-device.sh`) the build BananaOS ships, how fast is that, and do runs repeat. The same runs answer
Task 3's device step (the new melonDS pin, `068ef390`, against the old, `906e9ebb`; `2026-12-pin.md`).

## The binaries

| Name | What | Where on the handheld |
|---|---|---|
| shipped | BananaOS 0.7.0's `/usr/bin/bananads`: SuperDrastic `b735f96`, melonDS `906e9ebb`, BananaLinux's 5 patches, Buildroot with Bootlin's GCC 14.3 | `/usr/bin/bananads` |
| base | `build-device.sh --bananalinux` (BananaLinux `2f8014e9`) on SuperDrastic `4ecd12b` (`b735f96` plus the PC build fix, which touches only `frontend_kms.cpp`), `BANANADS_BOOTLIN` set: the shipped source and compiler | `/data/.research/bin/bananads-base` |
| head | the same on `0dd169f` (Task 3: melonDS `068ef390`, the series rebased) | `/data/.research/bin/bananads` |

base's `.text` is 4653273 bytes, the shipped one's 4653977; both PIE, the same `NEEDED` libraries, newest symbol
`GLIBC_2.38`, PGO profiles used. A first build with Ubuntu's GCC 13 (the brief's toolchain) read none of the PGO
profiles (`'...gcda' is version 'B43*', expected version 'B33*'`, they are GCC 14.3's) and its `.text` was 6299858
bytes; it ran 5-7% slower (below), which is why `build-device.sh` uses Bootlin's GCC when `BANANADS_BOOTLIN` is set.

## How it was run

RG DS Plus, BananaOS 0.7.0, banana-ui in the menu, one run at a time, `banana-perf superdrastic` (and `ui` after),
`/run/banana/awake.pid` held. Headless, the player's configuration: `render.renderer=gengis render.scale=2`
(`core.slice` BananaDS's default, `auto` at 2x); none of these games has a timing, CPU or resolution of its own in
`/data/banana/nds-per-game-*.conf`, and the player's `bananads.conf` sets no `core.*` key. Plus `rtc.fixed`: the DS
clock otherwise starts at the current time and main RAM differs from the first frames on (Platinum at frame 9).
1800 frames, fps from frame 600 on (`headless.measure_from`); three rounds, each the three binaries in turn, 5 s
apart, fresh save and state folders each run. The script (on the handheld as `/data/.research/bl/baseline.sh`):

```sh
R=/data/.research
W=$R/bl
# (the run had this check after the next three lines; it belongs first: see "Notes for later runs")
pidof bananads drastic >/dev/null && { echo "an emulator is running" >&2; exit 1; }
[ -e /run/banana/awake.pid ] || { echo $$ > /run/banana/awake.pid; AWAKE=1; }
trap 'banana-perf ui; [ -n "${AWAKE:-}" ] && rm -f /run/banana/awake.pid' EXIT
trap 'exit 130' INT TERM HUP
mkdir -p $W/out
banana-perf superdrastic
for g in ${GAMES:-plat st b2 twewy mkds sm64}; do
    for i in 1 2 3; do
        for b in shipped base head; do
            case $b in shipped) exe=/usr/bin/bananads ;; base) exe=$R/bin/bananads-base ;; head) exe=$R/bin/bananads ;; esac
            n=$g-$b-$i
            rm -rf $W/saves $W/states; mkdir -p $W/saves $W/states
            BANANADS_DATA=$R/d $exe --config $R/d/none.conf --frontend headless --set save.dir=$W/saves \
                --set state.dir=$W/states --set resume.on_start=off --set resume.on_quit=off --set wifi.dns=off \
                --set render.renderer=gengis --set render.scale=2 --set rtc.fixed=2026-01-01T12:00:00 \
                --set log.file=$W/out/$n.log --set headless.frames=1800 --set headless.measure_from=600 \
                --set headless.ram_hash=$W/out/$n.hash $R/roms/$g.nds > $W/out/$n.out 2>&1
            echo "$n rc=$? $(grep '^\[headless\]' $W/out/$n.log | tr '\n' ' ')"
            sleep 5
        done
    done
done
```

`ram_hash` compared with `awk 'NR==FNR { a[$1] = $2; next } a[$1] != $2 { print $1; exit }' A B` (the first frame
whose main RAM differs; nothing printed: the same all 1800 frames).

**Correction (Task 4, `2026-12-repeat.md`):** that comparison was wrong, not the runs. busybox awk compares the two
hashes as numbers when both look like one, and a hash such as `5e49545539184363` reads as infinite, which busybox awk
calls unequal to itself. The frames "where runs part" below (Platinum 279, Black 2 385, TWEWY 940, Super Mario 64 DS
707) are each game's first frame with such a hash; their hashes are the same in every run. Compared as text
(`tools/ramhash-cmp.sh`), all 36 pairs of each game's nine files (three binaries, three runs), and of the rerun's,
are the same all 1800 frames: the three builds' main RAM is identical, frame for frame, in all six games.

## Results

The first session, all six games. fps, frames 600-1800; "first diff" is the first frame where main RAM differs.

| Game | Binary | fps ×3 | mean | ram_hash equal to shipped |
|---|---|---|---|---|
| Pokémon Platinum | shipped | 225.0, 225.2, 226.5 | 225.6 | (its own runs: first diff 279) |
| | base | 226.5, 222.7, 227.4 | 225.5 | y, up to 279 as the shipped's own |
| | head | 229.0, 226.5, 228.4 | 228.0 | y, up to 279 as the shipped's own |
| Zelda: Spirit Tracks | shipped | 51.4, 51.5, 51.4 | 51.4 | (its own runs: same all 1800 frames) |
| | base | 51.1, 51.1, 51.2 | 51.1 | y, all 1800 frames |
| | head | 51.1, 50.8, 51.2 | 51.0 | y, all 1800 frames |
| Pokémon Black 2 | shipped | 100.5, 100.5, 100.8 | 100.6 | (its own runs: first diff 385) |
| | base | 100.4, 101.3, 99.7 | 100.5 | y, up to 385 |
| | head | 100.4, 100.5, 100.0 | 100.3 | y, up to 385 |
| The World Ends With You | shipped | 236.8, 233.4, 239.9 | 236.7 | (its own runs: first diff 940) |
| | base | 235.4, 236.2, 239.3 | 237.0 | y, up to 940 |
| | head | 238.1, 237.3, 234.7 | 236.7 | y, up to 940 |
| Mario Kart DS | shipped | 129.9, 129.9, 127.6 | 129.1 | (its own runs: same all 1800 frames) |
| | base | 129.4, 129.2, 129.5 | 129.4 | y, all 1800 frames |
| | head | 133.1, 132.1, 133.8 | 133.0 | y, all 1800 frames |
| Super Mario 64 DS | shipped | 193.9, 192.2, 187.6 | 191.2 | (its own runs: first diff 707) |
| | base | 190.9, 191.4, 193.1 | 191.8 | y, up to 707 |
| | head | 190.1, 190.6, 190.4 | 190.4 | y, up to 707 |

Every pair of runs, any binary against any other or itself, first differs at the same frame of a game (Platinum
279, Black 2 385, TWEWY 940, Super Mario 64 DS 707) or not at all (Spirit Tracks, Mario Kart DS). So base and head
are the shipped build as far as the shipped build repeats itself; why runs part at those frames is Task 4's.

This first session ran each round in the same order, shipped, base, head, 5 s apart, so the shipped build always
ran first and coolest (Spirit Tracks: thermal_zone0 47.8 °C at its first run, 54.4 °C at the last). By the plan's
definition (within noise: inside the spread of the shipped build's three runs):
- **base against shipped:** inside the shipped spread for TWEWY, Mario Kart DS and Super Mario 64 DS. Outside it:
  Platinum (one run of three under it, 222.7 against 225.0-226.5), Black 2 (one under, 99.7, and one over, 101.3,
  against 100.5-100.8), Spirit Tracks (all three under it, 51.1-51.2 against 51.4-51.5; mean -0.6%). The rerun
  below (rotated order, cool-downs) puts the Spirit Tracks gap the other way.
- **head (new pin) against base (old pin):** Spirit Tracks, Black 2, TWEWY, Super Mario 64 DS inside or overlapping
  the base's spread; Platinum +1.1% (two runs over the base's highest); Mario Kart DS 2.8% faster, all three runs
  over the base's highest. RAM the same as far as each build repeats itself.

### The rerun: order rotated, cool-downs

Spirit Tracks, Platinum and Black 2 again, the games with base runs outside the shipped spread above, with the order
rotated per round (round 1 shipped, base, head; round 2 base, head, shipped; round 3 head, shipped, base) and before
each run at least 30 s idle and until thermal_zone0 was back at the round's starting temperature (180 s at most;
taken right after the previous game, so in practice the 30 s: each run started at 48-52 °C, but the first, at
40.6 °C). Otherwise as above (`/data/.research/bl/rerun.sh`, output in `bl/rerun.txt` and `bl/out2/`).

| Game | Binary | fps ×3 (in run order: rounds 1, 2, 3) | mean | against the shipped spread |
|---|---|---|---|---|
| Spirit Tracks | shipped | 51.0, 51.1, 51.0 | 51.03 | (51.0-51.1) |
| | base | 51.5, 51.5, 51.1 | 51.37 | two of three over it; +0.7% |
| | head | 51.0, 50.8, 51.2 | 51.00 | one under, one over; -0.1% |
| Platinum | shipped | 223.5, 228.1, 229.8 | 227.1 | (223.5-229.8) |
| | base | 225.9, 230.5, 221.9 | 226.1 | one over, one under; -0.5% |
| | head | 229.1, 227.2, 227.7 | 228.0 | inside; +0.4% |
| Black 2 | shipped | 99.7, 101.0, 100.1 | 100.3 | (99.7-101.0) |
| | base | 99.6, 100.1, 100.3 | 100.0 | one just under (99.6); -0.3% |
| | head | 100.8, 100.4, 100.5 | 100.6 | inside; +0.3% |

ram_hash as in the first session: Spirit Tracks the same all 1800 frames for every pair checked (shipped/base,
shipped/head, shipped/shipped, base/head, round 3's shipped/base), Platinum parting at 279 and Black 2 at 385 for
every pair.

So the base build is **not** within the shipped build's three-run spread in all three games, in either session, but
the sign of the gap changes with the session and the order: Spirit Tracks' base was 0.6% under the shipped build
with the shipped build running first, 0.7% over with the order rotated, and the shipped build itself moved 0.8%
between the two sessions (51.4-51.5, then 51.0-51.1). Three runs' spread (0.1 fps in Spirit Tracks) is narrower than
the drift from one session to the next; across both sessions the shipped build's six runs span 51.0-51.5 in Spirit
Tracks, 223.5-229.8 in Platinum, 99.7-101.0 in Black 2. No steady difference between the base and the shipped
build shows above that, and none is expected from the code (the same source, compiler and flags; `.text` 704
bytes apart).

### Ubuntu GCC 13 (no PGO) against the shipped build

The first round, before the handheld went to idle sleep mid-run (`awake.pid` wasn't held then; no `rtc.fixed`):

| Game | shipped fps ×3 | GCC 13 build fps ×3 | |
|---|---|---|---|
| Platinum | 221.6, 223.9, 224.6 | 210.9, 211.4, 212.8 | -5.5% |
| Spirit Tracks | 51.2, 50.8, 50.7 | 47.5, 47.5, 47.4 | -6.8% |
| Black 2 | 99.4, 100.0, 100.1 | 95.3, 95.1, 95.0 | -4.9% |
| TWEWY | 235.4, 236.1, 237.9 | 217.1, 220.5, 222.8 | -6.8% |

## Notes for later runs

- **The reference for fps checks:** `/data/.research/bin/bananads-base` (this file's base: the shipped source and
  compiler, built by `build-device.sh` on `4ecd12b`) or, for a change on top of another build, that build; never
  the numbers in this file. Run the reference and the build under test in the same session, three rounds, the order
  rotated per round as in the rerun (round 1 reference, test; round 2 test, reference; round 3 reference, test, or
  the three-way rotation above with three binaries), at least 30 s idle before each run, `banana-perf
  superdrastic`, the player's configuration with `rtc.fixed`, 1800 frames, fps from frame 600. The test is within
  noise when the median of its three rounds is within 1.5% of the reference's median from the same session (the
  device check's rule, `docs/DEVICE-TEST.md`). This file first used "inside the reference's three-run spread", but
  above, three runs' spread (0.1 fps in Spirit Tracks) was narrower than the drift between sessions, and two builds
  of the same code fell outside it.
- Without `rtc.fixed`, no two runs of these games keep the same main RAM past the first few frames.
- A run script checks that no emulator is running (`pidof bananads drastic`) before it takes `/run/banana/awake.pid`
  or sets its traps, so finding the player's game it exits without touching the clocks.
- When a script's `awake.pid` goes at its end, a handheld idle longer than the auto-sleep time sleeps at once
  (`sleep.log`: "sleep (idle)" the second the baseline ended); ssh drops until someone presses the power button.
