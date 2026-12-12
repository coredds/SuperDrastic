#!/bin/sh
# melonDS #2813's checks on the stress ROM (BananaLinux #270): bananads-thunkcheck (the ARM64 JIT's register jumps
# against JumpTo) or bananads-jitcycles (its compiled blocks' cycles against the interpreter's) must find no mismatch.
#   jit_checks_test.sh <check> <stress ROM> <qemu-aarch64> <its -L prefix>
#   jit_checks_test.sh <check> <stress ROM> native -
# The stress ROM is stressrom/build.py's out/dsstress-L5.nds. Exits 77 (skipped) without it, or without qemu-aarch64
# when cross-compiled.
set -u
BIN=$1
ROM=$2
QEMU=$3
PREFIX=$4
if [ ! -f "$ROM" ]; then
    echo "no stress ROM at $ROM (python3 stressrom/build.py): skipped"
    exit 77
fi
if [ "$QEMU" != native ] && [ ! -x "$QEMU" ]; then
    echo "no qemu-aarch64 to run the aarch64 check: skipped"
    exit 77
fi
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
set -- --frames 60 --set "save.dir=$T" --set rtc.fixed=2026-01-01T12:00:00 "$ROM"
if [ "$QEMU" = native ]; then
    "$BIN" "$@" > "$T/out" 2>&1
else
    "$QEMU" -L "$PREFIX" "$BIN" "$@" > "$T/out" 2>&1
fi
rc=$?
grep 'mismatches' "$T/out"
if [ "$rc" -ne 0 ] || grep 'mismatches' "$T/out" | grep -qv 'mismatches 0 / [1-9]'; then
    echo "FAIL: exit $rc"
    head -n 60 "$T/out"
    exit 1
fi
echo "ok: no mismatch"
