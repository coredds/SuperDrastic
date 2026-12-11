#!/bin/sh
# Puts build-device.sh's binaries on the handheld, in its scratch folder /data/.research/bin (the shipped
# /usr/bin/bananads, the player's saves and settings are never touched), and checks that they start there.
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
BIN=/data/.research/bin
set -- -o BatchMode=yes
[ -n "${BANANADS_SSH_KEY:-}" ] && set -- "$@" -i "$BANANADS_SSH_KEY"
for f in bananads bananads-difftest; do
    [ -f "$OUT/$f" ] || { echo "deploy-device.sh: no $OUT/$f (build-device.sh makes it)" >&2; exit 1; }
done
ssh "$@" "$HOST" "mkdir -p $BIN"
# copied beside, then renamed over: scp onto a binary that is running fails ("text file busy")
scp -q "$@" "$OUT/bananads" "$HOST:$BIN/bananads.new"
scp -q "$@" "$OUT/bananads-difftest" "$HOST:$BIN/bananads-difftest.new"
ssh "$@" "$HOST" "cd $BIN && chmod +x bananads.new bananads-difftest.new && mv -f bananads.new bananads &&
    mv -f bananads-difftest.new bananads-difftest && ./bananads --version"
