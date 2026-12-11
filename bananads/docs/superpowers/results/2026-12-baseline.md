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
[ -e /run/banana/awake.pid ] || { echo $$ > /run/banana/awake.pid; AWAKE=1; }
trap 'banana-perf ui; [ -n "${AWAKE:-}" ] && rm -f /run/banana/awake.pid' EXIT
trap 'exit 130' INT TERM HUP
pidof bananads drastic >/dev/null && { echo "an emulator is running" >&2; exit 1; }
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

## Results

fps, frames 600-1800; "first diff" is the first frame where main RAM differs.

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

- **base against shipped:** the same within noise: Platinum, Black 2, TWEWY, Mario Kart DS and Super Mario 64 DS
  means within 0.3% of the shipped one's, mostly inside its spread (base's Platinum has one run under it, 222.7;
  Black 2 one under and one over); Spirit Tracks 0.6% under it (51.1-51.2 against 51.4-51.5, a spread of 0.1 fps).
- **head (new pin) against base (old pin):** within noise for Platinum (+1.1%, about the base's spread), Spirit
  Tracks (-0.2%), Black 2, TWEWY, Super Mario 64 DS; Mario Kart DS 2.8% faster, outside the spread, in all three
  runs. RAM the same as far as each build repeats itself.

### Ubuntu GCC 13 (no PGO) against the shipped build

The first round, before the handheld went to idle sleep mid-run (`awake.pid` wasn't held then; no `rtc.fixed`):

| Game | shipped fps ×3 | GCC 13 build fps ×3 | |
|---|---|---|---|
| Platinum | 221.6, 223.9, 224.6 | 210.9, 211.4, 212.8 | -5.5% |
| Spirit Tracks | 51.2, 50.8, 50.7 | 47.5, 47.5, 47.4 | -6.8% |
| Black 2 | 99.4, 100.0, 100.1 | 95.3, 95.1, 95.0 | -4.9% |
| TWEWY | 235.4, 236.1, 237.9 | 217.1, 220.5, 222.8 | -6.8% |

## Notes for later runs

- Without `rtc.fixed`, no two runs of these games keep the same main RAM past the first few frames.
- When a script's `awake.pid` goes at its end, a handheld idle longer than the auto-sleep time sleeps at once
  (`sleep.log`: "sleep (idle)" the second the baseline ended); ssh drops until someone presses the power button.
