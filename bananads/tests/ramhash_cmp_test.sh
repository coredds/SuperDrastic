#!/bin/sh
# tools/ramhash-cmp.sh's own check (BananaLinux #270): two headless.ram_hash files are compared hash by hash as text.
# The baseline compared them with awk's `a[$1] != $2`, a numeric comparison when both look like numbers, and a hash
# such as 5e49545539184363 is one (5 x 10^49545539184363, infinite): busybox awk on the handheld says inf != inf, so
# identical runs "parted" at every frame whose hash looked like that (Platinum 279, Black 2 385, TWEWY 940, Super
# Mario 64 DS 707), and gawk would call two different hashes equal when they are the same number (0e1... and 0e2...
# are both 0; 9007199254740993 rounds to 9007199254740992).
#   ramhash_cmp_test.sh [ramhash-cmp.sh]
# Run with the system's awk, and with busybox's when there is a busybox (the handheld's awk).
set -u
TOOL=${1:-$(dirname "$0")/../tools/ramhash-cmp.sh}
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fails=0 n=0

# check <name> <awk> <expected exit> <expected output> <file A> <file B>
check() {
    name=$1 awk=$2 want=$3 line=$4
    n=$((n + 1))
    out=$(AWK=$awk sh "$TOOL" "$5" "$6" 2>&1)
    rc=$?
    if [ "$rc" -ne "$want" ] || [ "$out" != "$line" ]; then
        echo "FAIL $name ($awk): exit $rc, \"$out\"; wanted exit $want, \"$line\""
        fails=$((fails + 1))
    else
        echo "ok   $name ($awk)"
    fi
}

# hashes from the handheld's runs (2026-12-11) that read as infinite numbers, between ordinary ones
printf '%s\n' "1 8c3e1f0a5b2d4e61" "279 5e49545539184363" "385 25044404e6125920" "707 939166028683e534" \
    "940 30737870e0592739" "941 0e30683411008798" "942 9007199254740993" > "$T/a"
cp "$T/a" "$T/same"
sed 's/^941 .*/941 0e11111111111111/' "$T/a" > "$T/zero"           # 0e3... and 0e1...: both the number 0
sed 's/^942 .*/942 9007199254740992/' "$T/a" > "$T/round"          # the same double as ...993
sed 's/^279 .*/279 5e49545539184364/' "$T/a" > "$T/inf"            # both infinite
sed 's/^707 .*/707 7f00aa00bb00cc00/' "$T/a" > "$T/plain"
head -n 4 "$T/a" > "$T/short"                                        # run B stopped after frame 707
: > "$T/empty"

AWKS="awk"
command -v busybox >/dev/null 2>&1 && busybox awk 'BEGIN { exit 0 }' 2>/dev/null && AWKS="awk busybox_awk"
printf '#!/bin/sh\nexec busybox awk "$@"\n' > "$T/busybox_awk"
chmod +x "$T/busybox_awk"
for a in $AWKS; do
    [ "$a" = busybox_awk ] && a=$T/busybox_awk
    check "identical files" "$a" 0 "" "$T/a" "$T/same"
    check "0e30683411008798 against 0e11111111111111" "$a" 1 "941" "$T/a" "$T/zero"
    check "9007199254740993 against 9007199254740992" "$a" 1 "942" "$T/a" "$T/round"
    check "5e49545539184363 against 5e49545539184364" "$a" 1 "279" "$T/a" "$T/inf"
    check "an ordinary difference" "$a" 1 "707" "$T/a" "$T/plain"
    check "run B shorter" "$a" 1 "940" "$T/a" "$T/short"
    check "run A shorter" "$a" 1 "940" "$T/short" "$T/a"
    check "a file missing" "$a" 2 "ramhash-cmp.sh: can't read $T/none" "$T/a" "$T/none"
    # a run that stopped before its first frame: an empty file (awk's NR == FNR would read B as A and say "same")
    check "A empty" "$a" 2 "ramhash-cmp.sh: $T/empty is empty" "$T/empty" "$T/a"
    check "B empty" "$a" 2 "ramhash-cmp.sh: $T/empty is empty" "$T/a" "$T/empty"
    check "both empty" "$a" 2 "ramhash-cmp.sh: $T/empty is empty" "$T/empty" "$T/empty"
done

[ "$fails" -eq 0 ] || { echo "$fails of $n checks failed"; exit 1; }
echo "$n checks passed"
