#!/bin/sh
# Compares two headless.ram_hash files (a line per frame: the frame's number and a hash of main RAM after it) and
# prints the first frame where they differ, or where one run has a frame the other hasn't; nothing when they are the
# same. Exit 0 the same, 1 different, 2 a file missing or empty. Runs on the handheld (busybox ash and awk) and on a PC.
#   ramhash-cmp.sh <A.hash> <B.hash>
# The hashes are compared as text (`$2 ""`): awk compares two fields that look like numbers as numbers, and a hash
# such as 5e49545539184363 is one (infinite). busybox awk says inf != inf, so the baseline's `a[$1] != $2` had two
# identical runs part at every frame with such a hash (Platinum 279, Black 2 385, TWEWY 940, Super Mario 64 DS 707:
# BananaLinux #270, docs/superpowers/results/2026-12-repeat.md); gawk calls 0e1... and 0e2... equal (both 0).
# AWK names another awk (tests/ramhash_cmp_test.sh runs busybox's on a PC).
[ $# -eq 2 ] || { echo "usage: ramhash-cmp.sh <A.hash> <B.hash>" >&2; exit 2; }
for f in "$1" "$2"; do
    [ -r "$f" ] || { echo "ramhash-cmp.sh: can't read $f" >&2; exit 2; }
    # (a run that stopped before its first frame; and awk's NR == FNR below is A's lines only when A has some: with
    # A empty, B's lines were read as A's and nothing compared, and two empty files were "the same")
    [ -s "$f" ] || { echo "ramhash-cmp.sh: $f is empty" >&2; exit 2; }
done
${AWK:-awk} '
    NR == FNR { a[$1 ""] = $2 ""; order[++na] = $1 ""; next }
    { k = $1 ""; seen[k] = 1 }
    !(k in a) || a[k] != $2 "" { print k; found = 1; exit 1 }
    END {
        if (found) exit 1
        for (i = 1; i <= na; i++)
            if (!(order[i] in seen)) { print order[i]; exit 1 }
    }' "$1" "$2"
