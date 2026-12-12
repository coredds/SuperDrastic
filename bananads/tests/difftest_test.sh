#!/bin/sh
# bananads-difftest's own check (BananaLinux #270): the same settings on both sides give the same run, a change of
# timing shows, and a single byte of VRAM or a single sound sample changed in run B is found and named. Without the
# last two, an A=B comparison that hashes nothing of VRAM or sound would still say SAME.
#   difftest_test.sh <bananads-difftest> <stress ROM>
# The stress ROM is stressrom/build.py's out/dsstress-L5.nds (as package-device.sh builds it). Exits 77 (skipped)
# without it.
set -u
BIN=$1
ROM=$2
if [ ! -f "$ROM" ]; then
    echo "no stress ROM at $ROM (python3 stressrom/build.py): skipped"
    exit 77
fi
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
COMMON="--every --regs --timing --vram --audio --fresh-save --frames 300"
fails=0

# check <name> <expected exit> <expected first line or ""> <difftest arguments>...
check() {
    name=$1 want=$2 line=$3
    shift 3
    "$BIN" "$@" "$ROM" > "$T/out" 2>&1
    rc=$?
    first=$(grep -m1 -E '^(SAME|DIFFERENT)' "$T/out")
    if [ "$rc" -ne "$want" ]; then
        echo "FAIL $name: exit $rc, wanted $want"
        sed 's/^/    /' "$T/out" | head -n 20
        fails=$((fails + 1))
    elif [ -n "$line" ] && [ "$first" != "$line" ]; then
        echo "FAIL $name: \"$first\", wanted \"$line\""
        sed 's/^/    /' "$T/out" | head -n 20
        fails=$((fails + 1))
    else
        echo "ok   $name: $first"
    fi
}

# shellcheck disable=SC2086
check "the same settings twice" 0 "" --a jit=off --b jit=off $COMMON
# shellcheck disable=SC2086
check "ARM9 at 133 MHz in run B" 1 "" --a jit=off --b jit=off --b core.arm9_mhz=133 $COMMON
# the pokes change nothing of RAM, registers or timing at frame 100 itself, so the first difference is that frame's
# and names VRAM (or sound) alone
# shellcheck disable=SC2086
check "a byte of VRAM bank A flipped" 1 "DIFFERENT after frame 100: vram" \
    --a jit=off --b jit=off --b test.vram_poke=1 $COMMON
# shellcheck disable=SC2086
check "a sound sample changed" 1 "DIFFERENT after frame 100: audio" \
    --a jit=off --b jit=off --b test.audio_poke=1 $COMMON

# a flag-only difference: the top bit of a register word (the ARM7's N flag), then two such bits in two words, which
# cancel in a hash whose high bits never reach its low ones (FNV's multiply carries only upward)
# shellcheck disable=SC2086
check "the ARM7's N flag flipped" 1 "DIFFERENT after frame 100: regs" \
    --a jit=off --b jit=off --b test.regs_poke=1 $COMMON
# shellcheck disable=SC2086
check "two registers' top bits flipped" 1 "DIFFERENT after frame 100: regs" \
    --a jit=off --b jit=off --b test.regs_poke=2 $COMMON

# --hashes: run A alone, its hashes to a file, so that two processes compare (tools/device-check.sh). Two processes
# with the same settings write the same file, a line per frame; the ARM9 at 133 MHz in the second makes it differ.
# hashes <file> <difftest arguments>...: the file written and the exit code 0
hashes() {
    f=$1
    shift
    "$BIN" "$@" --hashes "$f" "$ROM" > "$T/out" 2>&1 || { echo "    exit $?: $(head -n 3 "$T/out")"; return 1; }
    [ "$(wc -l < "$f")" -eq 300 ] || { echo "    $(wc -l < "$f") lines in $f, wanted 300"; return 1; }
}
# shellcheck disable=SC2086
if hashes "$T/h1" --a jit=off $COMMON && hashes "$T/h2" --a jit=off $COMMON && cmp -s "$T/h1" "$T/h2"; then
    echo "ok   --hashes, the same settings in two processes: the same file"
else
    echo "FAIL --hashes, the same settings in two processes: files differ or missing"
    fails=$((fails + 1))
fi
# shellcheck disable=SC2086
if hashes "$T/h3" --a jit=off --a core.arm9_mhz=133 $COMMON && ! cmp -s "$T/h1" "$T/h3"; then
    echo "ok   --hashes, ARM9 at 133 MHz in the second process: the files differ"
else
    echo "FAIL --hashes, ARM9 at 133 MHz in the second process: the same file, or missing"
    fails=$((fails + 1))
fi

[ "$fails" -eq 0 ] || { echo "$fails of 8 checks failed"; exit 1; }
echo "8 checks passed"
