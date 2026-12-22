#!/bin/sh
# BananaDS's device check (BananaLinux #270): run on the handheld (BananaOS, busybox ash) before a change to the core
# is kept. deploy-device.sh puts it in /data/.research with the build under test, switches.txt and the stress ROMs.
#   sh /data/.research/device-check.sh quick|full [--switches <a,b,...>] [--games <a,b,...>] [--ref <binary>]
# quick: two games (Spirit Tracks, Black 2) and the switches.txt lines marked y, ~15 minutes; full: five games
# (Platinum, Spirit Tracks, Black 2, TWEWY, Mario Kart DS) and every line, ~50 minutes. --switches and --games
# name others (switches.txt's names; a game as plat, st, b2, twewy, mkds, sm64, a .nds in /data/.research/roms or a
# path). --ref <binary>: a reference build for the speed part (bananads-base, or the build the change sits on).
# --frames N: shorter runs, only to try the check itself.
#
# For each game, in the player's configuration (run-bananads's: Gengis at 2x; headless) with the DS clock fixed:
# - repeat: two processes of bananads-difftest --hashes (main RAM, both CPUs' registers, the geometry engine's timing,
#   VRAM and the sound, every frame of 1800) give the same file;
# - each switch: a process with the switch's off side (its settings as --a, its environment variables exported) gives
#   the same file as the player's run. Every comparison is two processes: a setting or variable read once per process
#   (MELONDS_DMABLOCK, MELONDS_JIT_NOFASTLDM, jit.fastclz...) would keep run A's value in run B of one difftest, and
#   off against on would be the same run twice. A switch that differs is run off again, to tell "not exact" from
#   "its off side doesn't repeat".
# Then the stress ROMs (arm and thumb, L1/L5/L10): the interpreter against the JIT on their result block (stressrom/
# main9.c's stress_result, --region; the rest of RAM drifts with the JIT's boot time); and headless fps per game, the
# median of three rounds after 30 s idle each (with --ref, the order rotated and the gap to the reference).
#
# The report: /data/.research/out/check-<date>.md (the runs' files in out/check-<date>/). Exit 0 when every comparison
# is equal or a known finding as known.txt records it (KNOWN: its off side repeats and, for "=<part>", its run is that
# part's), and every run exited 0 (speed is reported, never failed: a change may cost speed on purpose); 1 when not;
# 2 when nothing was run (usage, files missing, or the player's game running).
#
# It writes only under /data/.research and /tmp, plus /run/banana/awake.pid while it runs when nobody holds it
# (bananad's idle sleep counts only input: a headless run isn't, and the handheld would sleep in the middle of it);
# /data outside /data/.research is listed before and after, and any change fails the check. The CPU clocks go back
# to the menu's (banana-perf ui) at the end, Ctrl-C and a dropped ssh included.
set -u
R=/data/.research
BIN=$R/bin/bananads
DT=$R/bin/bananads-difftest
LIST=$R/switches.txt
KNOWNF=$R/known.txt   # the findings recorded so far: "<game> <line> [=<part>]"
RTC=rtc.fixed=2026-01-01T12:00:00
PLAYER="render.renderer=gengis render.scale=2"   # run-bananads's (none of the default games has a timing of its own)

usage() {
    echo "usage: device-check.sh quick|full [--switches <a,b,...>] [--games <a,b,...>] [--ref <binary>] [--frames N]" >&2
    exit 2
}
[ $# -ge 1 ] || usage
MODE=$1
shift
case $MODE in quick|full) ;; *) usage ;; esac
SW="" GAMES="" REF="" FRAMES=1800
while [ $# -gt 0 ]; do
    [ $# -ge 2 ] || usage
    case $1 in
        --switches) SW=$(echo "$2" | tr ',' ' ') ;;
        --games) GAMES=$(echo "$2" | tr ',' ' ') ;;
        --ref) REF=$2 ;;
        --frames) FRAMES=$2 ;;
        *) usage ;;
    esac
    shift 2
done
case $FRAMES in ''|*[!0-9]*) usage ;; esac
[ "$FRAMES" -ge 30 ] || usage
for f in "$BIN" "$DT"; do
    [ -x "$f" ] || { echo "device-check.sh: no $f (deploy-device.sh puts it there)" >&2; exit 2; }
done
[ -f "$LIST" ] || { echo "device-check.sh: no $LIST (deploy-device.sh puts it there)" >&2; exit 2; }
[ -f "$KNOWNF" ] || { echo "device-check.sh: no $KNOWNF (deploy-device.sh puts it there)" >&2; exit 2; }
[ -z "$REF" ] || [ -x "$REF" ] || { echo "device-check.sh: no binary $REF" >&2; exit 2; }

# switches.txt: "<name> <quick y|n> <off side...>", # comments
lines() { sed -e 's/#.*//' "$LIST" | awk 'NF'; }
bad=$(lines | awk 'NF < 3 || ($2 != "y" && $2 != "n") { print NR ": " $0; exit }')
[ -z "$bad" ] || { echo "device-check.sh: $LIST: not \"<name> <y|n> <settings...>\": $bad" >&2; exit 2; }
# known.txt: "<game> <line> [=<part>]", # comments; every line and part must be a line of switches.txt
knowns() { sed -e 's/#.*//' "$KNOWNF" | awk 'NF'; }
bad=$(knowns | awk 'NF < 2 || NF > 3 || (NF == 3 && $3 !~ /^=./) { print $0; exit }')
[ -z "$bad" ] || { echo "device-check.sh: $KNOWNF: not \"<game> <line> [=<part>]\": $bad" >&2; exit 2; }
for k in $(knowns | awk '{ print $2; if (NF == 3) print substr($3, 2) }'); do
    lines | awk -v n="$k" '$1 "" == n "" { f = 1 } END { exit !f }' ||
        { echo "device-check.sh: $KNOWNF names $k, which isn't a line of $LIST" >&2; exit 2; }
done
# known_of <game> <line>: prints "-" (listed) or the part (listed as =<part>); exit 1 when not listed
known_of() {
    knowns | awk -v g="$1" -v n="$2" '$1 "" == g "" && $2 "" == n "" { print (NF == 3 ? substr($3, 2) : "-"); f = 1; exit }
        END { exit !f }'
}
if [ -n "$SW" ]; then
    for s in $SW; do
        lines | awk -v n="$s" '$1 "" == n "" { f = 1 } END { exit !f }' ||
            { echo "device-check.sh: no switch $s in $LIST" >&2; exit 2; }
    done
elif [ "$MODE" = quick ]; then
    SW=$(lines | awk '$2 == "y" { print $1 }' | tr '\n' ' ')
else
    SW=$(lines | awk '{ print $1 }' | tr '\n' ' ')
fi
if [ -z "$GAMES" ]; then
    if [ "$MODE" = quick ]; then GAMES="st b2"; else GAMES="plat st b2 twewy mkds"; fi
fi
# the library's zip for each short name (unpacked into $R/roms when its .nds isn't there)
zip_of() {
    case $1 in
        plat) echo "Pokemon - Platinum Version (USA).zip" ;;
        st) echo "The Legend of Zelda - Spirit Tracks (USA) (En,Fr,Es) (Rev 1).zip" ;;
        b2) echo "Pokemon - Black Version 2 (USA, Europe) (NDSi Enhanced).zip" ;;
        twewy) echo "The World Ends With You (USA).zip" ;;
        mkds) echo "Mario Kart DS (USA).zip" ;;
        sm64) echo "Super Mario 64 DS (Europe) (En,Fr,De,Es,It).zip" ;;
    esac
}
rom_of() {
    case $1 in
        */*) echo "$1" ;;
        *.nds) echo "$R/roms/$1" ;;
        *) echo "$R/roms/$1.nds" ;;
    esac
}

# first: the player's game running means no run at all, and the clocks and awake.pid left as they are
if pidof bananads drastic >/dev/null; then
    echo "device-check.sh: an emulator is running (the player's game): nothing done" >&2
    exit 2
fi
[ -e /run/banana/awake.pid ] || { echo $$ > /run/banana/awake.pid; AWAKE=1; }
trap 'banana-perf ui >/dev/null 2>&1; [ -n "${AWAKE:-}" ] && rm -f /run/banana/awake.pid' EXIT
trap 'exit 130' INT TERM HUP
# a dropped ssh without a terminal (dropbear) sends no HUP: the next write to the closed output would kill the shell
# with SIGPIPE, past the EXIT trap, leaving the clocks at superdrastic and a dead pid in awake.pid. Ignored, the
# check runs to its end and writes its report; the lost lines went to the log too.
trap '' PIPE
# the environment of the shell it was started from stays out: an exported BANANADS_<KEY> is a setting, and a
# MELONDS_* a switch, for every run
for v in $(env | sed -n 's/^\(BANANADS_[A-Za-z0-9_]*\)=.*/\1/p; s/^\(MELONDS_[A-Za-z0-9_]*\)=.*/\1/p'); do
    unset "$v"
done

STAMP=$(date +%Y%m%d-%H%M%S)
O=$R/out/check-$STAMP
W=$O/work
REPORT=$R/out/check-$STAMP.md
mkdir -p "$O" "$W/d" "$W/saves" "$W/states" "$R/roms"
: > "$W/d/none.conf"
LOG=$O/log.txt
T0=$(date +%s)
FAILS=0 CHECKS=0 KNOWNS=0
TZ0=/sys/class/thermal/thermal_zone0/temp

say() { echo "$*"; echo "$*" >> "$LOG"; }
md() { echo "$*" >> "$REPORT"; }
temp() { awk '{ printf "%.1f", $1 / 1000 }' "$TZ0" 2>/dev/null; }
# row <game> <check> <PASS|KNOWN|FAIL> <detail> <seconds>: KNOWN, a failure known.txt lists (and as it lists it),
# doesn't count against the exit code
row() {
    CHECKS=$((CHECKS + 1))
    case $3 in
        PASS) md "| $1 | $2 | PASS | $4 | $5 |" ;;
        KNOWN) KNOWNS=$((KNOWNS + 1)); md "| $1 | $2 | KNOWN | $4 | $5 |" ;;
        *) FAILS=$((FAILS + 1)); md "| $1 | $2 | **$3** | $4 | $5 |" ;;
    esac
    say "$3 $1 $2: $4 (${5} s)"
}
# /data outside /data/.research: names, sizes, mtimes, depth 3
ls_data() { find /data -maxdepth 3 -path /data/.research -prune -o -exec stat -c '%Y %s %n' {} \; 2>/dev/null | sort; }

# split_line <name>: a switches.txt line's off side, its environment variables in LW_ENVS, its settings in LW_SETS
split_line() {
    lw=$(lines | awk -v n="$1" '$1 "" == n "" { for (i = 3; i <= NF; i++) print $i; exit }')
    LW_ENVS=$(echo "$lw" | grep -E '^[A-Z][A-Z0-9_]*=')
    LW_SETS=$(echo "$lw" | grep -vE '^[A-Z][A-Z0-9_]*=')
}
# hashrun <file> <rom> <environment words> <setting words>: one process of difftest, run A only, its hashes to <file>
# (the player's configuration, the clock fixed, then the words: later settings win); difftest's exit code. (ash has
# no local variables: the names here are hashrun's own, apart from the callers' loops)
hashrun() {
    hr_a=""
    for hr_s in $PLAYER $RTC save.dir=$W/saves $4; do hr_a="$hr_a --a $hr_s"; done
    rm -f "$1"
    # a data folder of its own: a game's first WFC connection saves wfcsettings.bin there, and the next run, which
    # loads it, is another game from then on (Black 2, frame 42)
    rm -rf "$W/hd"; mkdir -p "$W/hd"
    # shellcheck disable=SC2086
    (
        for hr_e in $3; do export "${hr_e?}"; done
        BANANADS_DATA=$W/hd exec "$DT" --every --regs --timing --vram --audio --fresh-save --frames "$FRAMES" $hr_a \
            --hashes "$1" "$2"
    ) > "$1.txt" 2>&1
}
# runok <exit code> <file>: the run exited 0 and hashed every frame (else WHY says what went wrong)
runok() {
    [ "$1" = 0 ] || { WHY="bananads-difftest exit $1: $(grep -v 'ROM entry not found' "$2.txt" | tail -n 1)"; return 1; }
    n=$(awk 'END { print NR }' "$2" 2>/dev/null)
    [ "${n:-0}" = "$FRAMES" ] || { WHY="${n:-0} of $FRAMES frames hashed"; return 1; }
}
# hcmp <a> <b>: 0 the same; 1 different, WHY the first frame that differs and the parts that did. As text: awk
# compares two fields that look like numbers as numbers (a hash like 5e49545539184363 is infinite to it, and busybox
# awk calls two infinities different; docs/superpowers/results/2026-12-repeat.md)
hcmp() {
    cmp -s "$1" "$2" && return 0
    WHY=$(awk -v B="$2" 'BEGIN { split("frame ram regs timing vram audio", n, " ") }
        {
            if ((getline l < B) <= 0) { print "frame " $1 ": in one run only"; done = 1; exit }
            if (($0 "") != (l "")) {
                split(l, b, " "); s = ""
                for (i = 2; i <= 6; i++) if (($i "") != (b[i] "")) s = s (s == "" ? "" : ", ") n[i]
                print "frame " $1 ": " (s == "" ? "frame numbers" : s); done = 1; exit
            }
        }
        END { if (!done) print "one run has more frames" }' "$1")
    return 1
}
secs() { echo $(($(date +%s) - $1)); }

say "device check $MODE: $STAMP; games: $GAMES; switches: $SW${REF:+; reference $REF}"
ls_data > "$O/data-before.txt"
banana-perf superdrastic >/dev/null

md "# BananaDS device check: $MODE, $STAMP"
md ""
md "| | |"
md "|---|---|"
md "| Device | $(tr -d '\0' < /sys/firmware/devicetree/base/model 2>/dev/null) |"
md "| System | $(sed -n 's/^PRETTY_NAME=//p' /etc/os-release 2>/dev/null | tr -d '"'), kernel $(uname -r) |"
md "| Build | \`$BIN\`: $("$BIN" --version 2>&1 | head -n 1), md5 $(md5sum "$BIN" | cut -c1-12); difftest md5 $(md5sum "$DT" | cut -c1-12) |"
[ -z "$REF" ] || md "| Reference | \`$REF\`: $("$REF" --version 2>&1 | head -n 1), md5 $(md5sum "$REF" | cut -c1-12) |"
md "| Configuration | $PLAYER $RTC, headless, $FRAMES frames |"
md "| Games | $GAMES |"
md "| Switches | $SW |"
md "| Known findings | $(knowns | awk '{ printf "%s%s %s%s", (NR > 1 ? ", " : ""), $1, $2, (NF == 3 ? " " $3 : "") }') (\`$KNOWNF\`) |"
md "| Temperature at the start | $(temp) °C |"
md ""
md "Each check is two processes of \`bananads-difftest --every --regs --timing --vram --audio --fresh-save --hashes\`"
md "compared frame by frame (main RAM, registers, geometry timing, VRAM, sound); a switch's line is its off side"
md "(\`switches.txt\`) against the player's run."
md ""
md "| Game | Check | Result | | s |"
md "|---|---|---|---|---|"

# --- each game: repeat, then each switch off against on ---
for g in $GAMES; do
    rom=$(rom_of "$g")
    name=$(basename "$rom" .nds)
    z=""
    if [ ! -s "$rom" ] && [ "$rom" = "$R/roms/$name.nds" ]; then
        z=$(zip_of "$name")
        if [ -n "$z" ] && [ -f "/data/roms/nds/$z" ]; then
            say "unpacking $z"
            if unzip -p "/data/roms/nds/$z" '*.nds' > "$rom.part" && [ -s "$rom.part" ]; then mv "$rom.part" "$rom"
            else rm -f "$rom.part"; fi
        fi
    fi
    if [ ! -s "$rom" ]; then
        row "$name" "the ROM" FAIL "no $rom${z:+ (and /data/roms/nds/$z did not unpack)}" 0
        continue
    fi
    t=$(date +%s)
    hashrun "$O/$name-on.h" "$rom" "" ""
    if ! runok $? "$O/$name-on.h"; then
        row "$name" "the player's configuration" FAIL "$WHY" "$(secs "$t")"
        continue
    fi
    hashrun "$O/$name-on2.h" "$rom" "" ""
    if ! runok $? "$O/$name-on2.h"; then
        row "$name" "repeat (two processes)" FAIL "$WHY" "$(secs "$t")"
        continue
    fi
    if ! hcmp "$O/$name-on.h" "$O/$name-on2.h"; then
        row "$name" "repeat (two processes)" FAIL "$WHY: no switch can be judged" "$(secs "$t")"
        continue
    fi
    row "$name" "repeat (two processes)" PASS "same, $FRAMES frames" "$(secs "$t")"
    differed=""   # this game's switches that differed so far
    for s in $SW; do
        t=$(date +%s)
        kn=$(known_of "$name" "$s")
        listed=$?
        split_line "$s"
        hashrun "$O/$name-$s.h" "$rom" "$LW_ENVS" "$LW_SETS"
        if ! runok $? "$O/$name-$s.h"; then
            row "$name" "$s" FAIL "$WHY" "$(secs "$t")"
        elif hcmp "$O/$name-on.h" "$O/$name-$s.h"; then
            if [ $listed = 0 ]; then row "$name" "$s" PASS "same as the player's: known, now exact (known.txt)" "$(secs "$t")"
            else row "$name" "$s" PASS "same as the player's" "$(secs "$t")"; fi
        else
            d=$WHY rep=0
            hashrun "$O/$name-$s-2.h" "$rom" "$LW_ENVS" "$LW_SETS"
            if ! runok $? "$O/$name-$s-2.h"; then d="$d; its second run failed: $WHY"
            elif hcmp "$O/$name-$s.h" "$O/$name-$s-2.h"; then d="$d; the off side repeats: not exact"; rep=1
            else d="$d; the off side doesn't repeat ($WHY)"; fi
            # a group that differs only by a part already found (a line of that part earlier in switches.txt) gives
            # that part's run frame for frame: said, so the group's other parts are seen to be exact
            for p in $differed; do
                cmp -s "$O/$name-$p.h" "$O/$name-$s.h" && { d="$d; the same run as $p's off side"; break; }
            done
            differed="$differed $s"
            # known.txt: KNOWN only when the off side repeats, and for "=<part>" when its run is that part's off
            # side's byte for byte (the part run here if this check didn't run it); never by frame numbers, which
            # move whenever the JIT's cycles do
            res=FAIL
            if [ $listed = 0 ] && [ $rep = 0 ]; then
                d="$d; known.txt lists it, but a known finding must repeat"
            elif [ $listed = 0 ] && [ "$kn" = - ]; then
                res=KNOWN d="$d; known (known.txt)"
            elif [ $listed = 0 ]; then
                if [ ! -f "$O/$name-$kn.h" ]; then
                    split_line "$kn"
                    hashrun "$O/$name-$kn.h" "$rom" "$LW_ENVS" "$LW_SETS"
                    runok $? "$O/$name-$kn.h" || rm -f "$O/$name-$kn.h"
                fi
                if [ -f "$O/$name-$kn.h" ] && cmp -s "$O/$name-$kn.h" "$O/$name-$s.h"; then
                    res=KNOWN d="$d; known (known.txt: the same run as $kn's off side)"
                else
                    d="$d; known.txt lists it as =$kn, but its run isn't $kn's off side"
                fi
            fi
            row "$name" "$s" $res "$d" "$(secs "$t")"
        fi
    done
done

# --- the stress ROMs: the interpreter against the JIT, on the result block ---
for v in arm thumb; do
    for l in 1 5 10; do
        t=$(date +%s)
        rom=$R/stress/$v/dsstress-L$l.nds
        reg=$(cat "$R/stress/$v/region" 2>/dev/null)
        if [ ! -f "$rom" ] || [ -z "$reg" ]; then
            row "stress L$l ($v)" "interpreter = JIT" FAIL "no $rom or its region (deploy-device.sh)" 0
            continue
        fi
        out=$O/stress-$v-L$l.txt
        BANANADS_DATA=$W/d "$DT" --fresh-save --frames 600 --region "$reg" --dump "$reg" --a "$RTC" --b "$RTC" \
            --a save.dir="$W/saves" --b save.dir="$W/saves" --a jit=off --b jit=on "$rom" > "$out" 2>&1
        rc=$?
        first=$(grep -m1 -E '^(SAME|DIFFERENT)' "$out")
        if [ $rc = 0 ] && grep '^run A at' "$out" | grep -q ': 44 4f 4e 45'; then
            row "stress L$l ($v)" "interpreter = JIT" PASS "$first, result block $reg done" "$(secs "$t")"
        elif [ $rc = 0 ]; then
            row "stress L$l ($v)" "interpreter = JIT" FAIL "the result block isn't done after 600 frames" "$(secs "$t")"
        elif [ $rc = 1 ]; then
            row "stress L$l ($v)" "interpreter = JIT" FAIL "$first" "$(secs "$t")"
        else
            row "stress L$l ($v)" "interpreter = JIT" FAIL "bananads-difftest exit $rc" "$(secs "$t")"
        fi
    done
done

# --- speed: headless fps, the player's configuration ---
FF=$FRAMES MF=$((FRAMES / 3))
PS=""
for s in $PLAYER $RTC; do PS="$PS --set $s"; done
# (the speed table goes after the checks' table, in the report's end)
SPEED=$O/speed.md
smd() { echo "$*" >> "$SPEED"; }
# fpsrun <binary> <rom> <name>: FPS from frame MF on (empty when the run failed); bananads's exit code
fpsrun() {
    rm -rf "$W/saves" "$W/states"
    mkdir -p "$W/saves" "$W/states"
    # shellcheck disable=SC2086
    BANANADS_DATA=$W/d "$1" --config "$W/d/none.conf" --frontend headless --set save.dir="$W/saves" \
        --set state.dir="$W/states" --set resume.on_start=off --set resume.on_quit=off --set wifi.dns=off \
        $PS --set log.file="$O/$3.log" \
        --set headless.frames="$FF" --set headless.measure_from="$MF" "$2" > "$O/$3.out" 2>&1
    rc=$?
    FPS=$(sed -n "s/^\[headless\] frames $MF-$FF: \([0-9.]*\) fps.*/\1/p" "$O/$3.log" 2>/dev/null)
    return $rc
}
# cool <milli-degrees>: 30 s idle, then until the SoC is back at that temperature (180 s at most)
cool() {
    sleep 30
    w=30
    while [ "$(cat "$TZ0")" -gt "$1" ] && [ $w -lt 180 ]; do sleep 5; w=$((w + 5)); done
}
median() { printf '%s\n' "$@" | sort -n | sed -n 2p; }
smd "## Speed"
smd ""
smd "Headless fps from frame $MF to $FF, three rounds, 30 s idle before each run (and until thermal_zone0 is back at"
smd "the round's starting temperature, 180 s at most)."
if [ -n "$REF" ]; then
    smd "The order rotated: this build, the reference; the reference, this build; this build, the reference. Within"
    smd "noise: the medians within 1.5% (\`docs/superpowers/results/2026-12-baseline.md\`)."
fi
smd "Reported, never failed: a change may cost speed on purpose."
smd ""
if [ -n "$REF" ]; then
    smd "| Game | This build (median) | Reference (median) | Gap |"
    smd "|---|---|---|---|"
else
    smd "| Game | This build (median) |"
    smd "|---|---|"
fi
for g in $GAMES; do
    rom=$(rom_of "$g")
    name=$(basename "$rom" .nds)
    [ -s "$rom" ] || continue
    TA="" TB="" bad=""
    for i in 1 2 3; do
        if [ -z "$REF" ]; then order="test"
        elif [ $i = 2 ]; then order="ref test"
        else order="test ref"; fi
        t0=$(cat "$TZ0")
        for b in $order; do
            if [ $b = test ]; then exe=$BIN; else exe=$REF; fi
            cool "$t0"
            fpsrun "$exe" "$rom" "fps-$name-$b-$i"
            rc=$?
            say "fps $name $b round $i: ${FPS:-?} (exit $rc)"
            if [ $rc != 0 ] || [ -z "$FPS" ]; then bad="$bad $b-$i (exit $rc)"; FPS=0; fi
            if [ $b = test ]; then TA="$TA $FPS"; else TB="$TB $FPS"; fi
        done
    done
    [ -z "$bad" ] || row "$name" "fps runs" FAIL "a run failed:$bad" 0
    # shellcheck disable=SC2086
    ma=$(median $TA)
    if [ -n "$REF" ]; then
        # shellcheck disable=SC2086
        mb=$(median $TB)
        gap=$(awk -v a="$ma" -v b="$mb" 'BEGIN {
            if (b <= 0) { print "?"; exit }
            g = (a - b) * 100 / b; printf "%+.1f%%%s", g, (g < -1.5 ? " (slower beyond noise)" : "") }')
        smd "| $name |$TA ($ma) |$TB ($mb) | $gap |"
    else
        smd "| $name |$TA ($ma) |"
    fi
done

# --- nothing written outside /data/.research ---
ls_data > "$O/data-after.txt"
diff "$O/data-before.txt" "$O/data-after.txt" | grep '^[-+][0-9]' > "$O/data-diff.txt"
if [ ! -s "$O/data-diff.txt" ] && [ -s "$O/data-before.txt" ]; then
    row "/data" "outside /data/.research" PASS "names, sizes and mtimes unchanged (depth 3)" 0
else
    row "/data" "outside /data/.research" FAIL "$(wc -l < "$O/data-diff.txt") lines changed (below)" 0
fi

md ""
if [ -s "$O/data-diff.txt" ]; then
    md "/data outside /data/.research, before (-) and after (+): mtime, size, name"
    md ""
    md "\`\`\`"
    head -n 40 "$O/data-diff.txt" >> "$REPORT"
    md "\`\`\`"
    md ""
fi
cat "$SPEED" >> "$REPORT"
md ""
md "Temperature at the end: $(temp) °C; $(( ($(date +%s) - T0) / 60 )) minutes. The runs' files: \`$O\`."
md ""
K=""
[ $KNOWNS = 0 ] || K="; $KNOWNS known findings (known.txt), as recorded"
if [ $FAILS = 0 ]; then md "**Nothing failed beyond the known findings: $CHECKS checks$K.**"
else md "**$FAILS of $CHECKS checks failed$K.**"; fi
say "report: $REPORT ($FAILS of $CHECKS failed, $KNOWNS known, $(( ($(date +%s) - T0) / 60 )) min)"
[ $FAILS = 0 ]
