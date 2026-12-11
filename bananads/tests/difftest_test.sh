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

[ "$fails" -eq 0 ] || { echo "$fails of 4 checks failed"; exit 1; }
echo "4 checks passed"
