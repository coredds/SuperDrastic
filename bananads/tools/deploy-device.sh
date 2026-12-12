#!/bin/sh
# Puts build-device.sh's binaries on the handheld, in its scratch folder /data/.research/bin (the shipped
# /usr/bin/bananads, the player's saves and settings are never touched), and checks that they start there; with them
# the device check (device-check.sh, switches.txt and known.txt, in /data/.research) and the stress ROMs it runs
# (/data/.research/stress/{arm,thumb}: L1, L5, L10 and the address of their result block, built here by
# stressrom/build.py, which needs clang, lld and llvm).
#   sh bananads/tools/deploy-device.sh <outdir> [host]
# host: user@address, root@192.168.1.16 (the RG DS Plus these were written for) when not given. BANANADS_SSH_KEY
# names an ssh key to use (else ssh's own choice).
# A script that runs them there keeps the handheld awake and puts its clocks back at the end, Ctrl-C or a dropped ssh
# included: bananad's idle sleep counts only input (headless runs aren't), and skips while /run/banana/awake.pid
# holds a live pid (BananaLinux's bananad.c), so the script writes its own pid there when the file isn't there yet
# (never over another's), the one write allowed outside /data/.research and /tmp, and takes it away on exit:
#   pidof bananads drastic >/dev/null && exit 1   # (first: the player's game running, nothing touched)
#   [ -e /run/banana/awake.pid ] || { echo $$ > /run/banana/awake.pid; AWAKE=1; }
#   trap 'banana-perf ui; [ -n "${AWAKE:-}" ] && rm -f /run/banana/awake.pid' EXIT
#   trap 'exit 130' INT TERM HUP
#   banana-perf superdrastic
set -eu
[ $# -ge 1 ] || { echo "usage: deploy-device.sh <outdir> [host]" >&2; exit 2; }
OUT=$1
HOST=${2:-root@192.168.1.16}
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
R=/data/.research
BIN=$R/bin
set -- -o BatchMode=yes
[ -n "${BANANADS_SSH_KEY:-}" ] && set -- "$@" -i "$BANANADS_SSH_KEY"
for f in bananads bananads-difftest bananads-thunkcheck bananads-jitcycles; do
    [ -f "$OUT/$f" ] || { echo "deploy-device.sh: no $OUT/$f (build-device.sh makes it)" >&2; exit 1; }
done

# the stress ROMs, ARM and Thumb, and where each build put its result block (stressrom/main9.c's stress_result,
# 16 bytes): the check compares the interpreter and the JIT there
S=$(mktemp -d)
trap 'rm -rf "$S"' EXIT
for v in arm thumb; do
    if [ $v = arm ]; then d=out; else d=out-thumb; fi
    STRESS_THUMB=$([ $v = thumb ] && echo 1 || echo 0) python3 "$ROOT/stressrom/build.py" > /dev/null
    mkdir -p "$S/stress/$v"
    for l in 1 5 10; do cp "$ROOT/stressrom/$d/dsstress-L$l.nds" "$S/stress/$v/"; done
    llvm-nm "$ROOT/stressrom/$d/arm9.elf" | awk '$3 == "stress_result" { print "0x" $1 ":0x10"; f = 1 } END { exit !f }' \
        > "$S/stress/$v/region" || { echo "deploy-device.sh: no stress_result in $d/arm9.elf" >&2; exit 1; }
done
# LF only: busybox ash on the handheld reads a CR as part of the line
for f in device-check.sh switches.txt known.txt; do tr -d '\r' < "$ROOT/bananads/tools/$f" > "$S/$f"; done

ssh "$@" "$HOST" "mkdir -p $BIN $R/stress"
# copied beside, then renamed over: scp onto a binary that is running fails ("text file busy")
scp -q "$@" "$OUT/bananads" "$HOST:$BIN/bananads.new"
scp -q "$@" "$OUT/bananads-difftest" "$HOST:$BIN/bananads-difftest.new"
scp -q "$@" "$OUT/bananads-thunkcheck" "$HOST:$BIN/bananads-thunkcheck.new"
scp -q "$@" "$OUT/bananads-jitcycles" "$HOST:$BIN/bananads-jitcycles.new"
scp -q -r "$@" "$S/stress" "$S/device-check.sh" "$S/switches.txt" "$S/known.txt" "$HOST:$R/"
ssh "$@" "$HOST" "cd $BIN && chmod +x bananads.new bananads-difftest.new bananads-thunkcheck.new bananads-jitcycles.new &&
    mv -f bananads.new bananads && mv -f bananads-difftest.new bananads-difftest &&
    mv -f bananads-thunkcheck.new bananads-thunkcheck && mv -f bananads-jitcycles.new bananads-jitcycles &&
    ./bananads --version &&
    cat $R/stress/arm/region $R/stress/thumb/region"
