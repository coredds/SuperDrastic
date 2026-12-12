#!/bin/sh
# Builds BananaDS as BananaOS's image ships it, for the RG DS / RG DS Plus, from an x86-64 Ubuntu 24.04 PC (WSL's
# will do): <outdir>/bananads, <outdir>/bananads-difftest, <outdir>/bananads-thunkcheck and
# <outdir>/bananads-jitcycles, aarch64, stripped. deploy-device.sh puts them on the handheld. The options and flags
# are BananaLinux's (buildroot/package/bananads/bananads.mk, its defconfigs); the compiler is the image's, Bootlin's GCC 14.3, when BANANADS_BOOTLIN names the unpacked toolchain (else Ubuntu's
# aarch64-linux-gnu-g++, a slower build: see below).
#   --bananalinux <path>   apply a BananaLinux checkout's patches to BananaDS (buildroot/patches/bananads/*.patch,
#                          in name order), as its image does: without them the build is not the shipped one
#   --melonds <dir>        build against this melonDS tree instead of the pinned one (BANANADS_MELONDS_DIR); BananaDS's
#                          patches go on a copy of it, already-applied ones (the series as commits) left as they are
# Needs: g++-aarch64-linux-gnu, cmake, ninja-build, and the arm64 dev packages libdrm-dev, libasound2-dev, zlib1g-dev
# (docs/DEVICE-TEST.md, "Building"). The working tree is built, uncommitted changes included.
#   BANANADS_BOOTLIN=<dir> [BANANADS_BUILD_ID=<id>] sh bananads/tools/build-device.sh [--bananalinux <path>] [--melonds <dir>] <outdir>
set -eu
export LC_ALL=C   # the patches' name order in globs
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
BL=""; MELONDS=""
while [ $# -gt 1 ]; do
    case $1 in
        --bananalinux) BL=$(cd "$2" && pwd); shift 2 ;;
        --melonds) MELONDS=$(cd "$2" && pwd); shift 2 ;;
        *) break ;;
    esac
done
[ $# -eq 1 ] || { echo "usage: build-device.sh [--bananalinux <path>] [--melonds <dir>] <outdir>" >&2; exit 2; }
mkdir -p "$1"
OUT=$(cd "$1" && pwd)
case $OUT/ in "$ROOT"/*) echo "build-device.sh: <outdir> must be outside the checkout" >&2; exit 2 ;; esac
SRC=$OUT/src B=$OUT/build MEL=$OUT/melonds LOG=$OUT/build.log
# git apply run inside another checkout skips every file outside its own folder, silently (bananads.mk says the
# same of CI's): nothing above <outdir> may count as a repository for the patches applied here and by CMake
export GIT_CEILING_DIRECTORIES=$OUT
# a fresh copy and build folder each time: CMake applies melonDS's patches once to the tree it fetched, so a
# patch changed since then would not reach an old one
rm -rf "$SRC" "$B" "$MEL" "$OUT/bananads" "$OUT/bananads-difftest" "$OUT/bananads-thunkcheck" "$OUT/bananads-jitcycles"
mkdir -p "$SRC"

# BananaDS and what its CMakeLists.txt reaches outside bananads/ (rcheevos); git's list, so build folders and
# other ignored files stay behind (a file deleted in the working tree is listed but missing: skipped)
git -C "$ROOT" -c safe.directory="$ROOT" ls-files -co --exclude-standard -- bananads src/third_party/rcheevos |
    while IFS= read -r f; do [ -e "$ROOT/$f" ] && printf '%s\n' "$f"; done |
    tar -C "$ROOT" -cf - -T - | tar -C "$SRC" -xmf -
if [ -n "$BL" ]; then
    for p in "$BL"/buildroot/patches/bananads/*.patch; do
        # (core.fileMode off: files copied from a Windows drive in WSL all look executable, and git warned for each)
        (cd "$SRC" && git -c core.fileMode=false apply "$p")
        echo "applied $p"
    done
fi
MELOPT=""
if [ -n "$MELONDS" ]; then
    mkdir -p "$MEL"
    (cd "$MELONDS" && tar --exclude=./.git -cf - .) | tar -C "$MEL" -xmf -
    MELOPT=-DBANANADS_MELONDS_DIR=$MEL
fi

# The compiler. The image's is Bootlin's GCC 14.3 (cmake/bootlin-a55.cmake: it also carries Buildroot's flags), and
# the PGO profiles in pgo/ are its: GCC 13 refuses them ("is version 'B43*', expected version 'B33*'"), and that
# build ran 5-7% slower than the shipped one on the handheld (docs/superpowers/results/2026-12-baseline.md). So with
# BANANADS_BOOTLIN (the unpacked toolchain) the build is the shipped one; without, Ubuntu's g++ with the same flags.
# Buildroot's TARGET_CFLAGS (bootlin-a55.cmake's BR_TARGET_CFLAGS):
CFLAGS="-D_LARGEFILE_SOURCE -D_LARGEFILE64_SOURCE -D_FILE_OFFSET_BITS=64 -O2 -g0 -D_FORTIFY_SOURCE=1"
if [ -n "${BANANADS_BOOTLIN:-}" ]; then
    S=$BANANADS_BOOTLIN/aarch64-buildroot-linux-gnu/sysroot
    # Bootlin's sysroot has no libdrm or alsa-lib (Buildroot builds them into its own copy): Ubuntu's arm64 ones
    # go in, once, headers and libraries only (the handheld's own are what run)
    if [ ! -f "$S/usr/lib/pkgconfig/libdrm.pc" ] || [ ! -f "$S/usr/lib/pkgconfig/alsa.pc" ]; then
        U=/usr/lib/aarch64-linux-gnu
        mkdir -p "$S/usr/include/sys" "$S/usr/lib/pkgconfig"
        cp -a /usr/include/libdrm /usr/include/xf86drm.h /usr/include/xf86drmMode.h /usr/include/alsa \
            /usr/include/asoundlib.h "$S/usr/include/"
        cp -a /usr/include/sys/asoundlib.h "$S/usr/include/sys/"
        cp -a "$U"/libdrm.so "$U"/libdrm.so.2* "$U"/libasound.so "$U"/libasound.so.2* "$S/usr/lib/"
        for pc in libdrm alsa; do sed 's|/lib/aarch64-linux-gnu|/lib|' "$U/pkgconfig/$pc.pc" > "$S/usr/lib/pkgconfig/$pc.pc"; done
    fi
    export PKG_CONFIG_LIBDIR="$S/usr/lib/pkgconfig" PKG_CONFIG_SYSROOT_DIR="$S"
    # the toolchain file's flags plus PIE: the shipped /usr/bin/bananads is a PIE executable (Buildroot's wrapper
    # adds -fPIE and -pie, BR2_PIC_PIE being on by default), which that file leaves out
    set -- -DCMAKE_TOOLCHAIN_FILE="$SRC/bananads/cmake/bootlin-a55.cmake" -DBUILD_SHARED_LIBS=ON \
        -DCMAKE_C_FLAGS="$CFLAGS -fPIE" -DCMAKE_CXX_FLAGS="$CFLAGS -fPIE" -DCMAKE_ASM_FLAGS="$CFLAGS -fPIE" \
        -DCMAKE_EXE_LINKER_FLAGS="-mcpu=cortex-a55 -Wl,-z,relro -pie"
    STRIP=$BANANADS_BOOTLIN/bin/aarch64-linux-strip
else
    echo "build-device.sh: no BANANADS_BOOTLIN: Ubuntu's g++, without the PGO profiles (slower than the shipped build)" >&2
    # Buildroot's Release: the type's own flags emptied and its TARGET_CFLAGS instead (-O2, not CMake's -O3);
    # gcc-ar and gcc-ranlib for the LTO objects in the static libraries, as bananads.mk passes
    export PKG_CONFIG_LIBDIR=/usr/lib/aarch64-linux-gnu/pkgconfig
    set -- -DCMAKE_TOOLCHAIN_FILE="$SRC/bananads/cmake/aarch64-linux-gnu.cmake" \
        -DCMAKE_C_FLAGS_RELEASE=-DNDEBUG -DCMAKE_CXX_FLAGS_RELEASE=-DNDEBUG \
        -DCMAKE_C_FLAGS="$CFLAGS" -DCMAKE_CXX_FLAGS="$CFLAGS" -DCMAKE_ASM_FLAGS="$CFLAGS" \
        -DCMAKE_AR=/usr/bin/aarch64-linux-gnu-gcc-ar -DCMAKE_RANLIB=/usr/bin/aarch64-linux-gnu-gcc-ranlib
    STRIP=aarch64-linux-gnu-strip
fi
# the commit as the build id on --version's line and the log's first line ("BananaDS 0.1.0 (d6b25ad)"): the shipped
# build says "BananaDS 0.1.0" too, and the logs from a run with this one in its place have to say which ran
# (BananaLinux #270); --exclude='*' keeps SuperDrastic's own tags out of it. "-untracked" when the copy above took
# files git doesn't track (the commit doesn't name them), and with --melonds that tree's commit after "-melonds-".
# BANANADS_BUILD_ID=<id> replaces all of it, for a tree that is no commit's own: the pre-#2813 build was a commit
# with patches 0450-0454 taken out, "<commit>-pre2813" (docs/superpowers/results/2026-12-2813-owner-runs.md)
if [ -n "${BANANADS_BUILD_ID:-}" ]; then
    ID=$BANANADS_BUILD_ID
else
    ID=$(git -C "$ROOT" -c safe.directory="$ROOT" describe --always --dirty --exclude='*' 2>/dev/null || echo unknown)
    if git -C "$ROOT" -c safe.directory="$ROOT" status --porcelain --untracked-files=all -- bananads src/third_party/rcheevos |
        grep -q '^??'; then
        ID=$ID-untracked
    fi
    if [ -n "$MELONDS" ]; then
        ID=$ID-melonds-$(git -C "$MELONDS" -c safe.directory="$MELONDS" describe --always --dirty --exclude='*' 2>/dev/null || echo unknown)
    fi
fi
# bananads.mk's options
cmake -S "$SRC/bananads" -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release "$@" $MELOPT -DBANANADS_BUILD_ID="$ID" \
    -DBANANADS_JIT=melonds -DBANANADS_SDL=OFF -DBANANADS_ALSA=ON -DBANANADS_KMS=ON -DBANANADS_LAN=OFF \
    -DBANANADS_CPU=cortex-a55 -DBANANADS_LTO=ON > "$LOG" 2>&1 || { tail -n 30 "$LOG"; exit 1; }
cmake --build "$B" --target bananads bananads-difftest bananads-thunkcheck bananads-jitcycles >> "$LOG" 2>&1 || { tail -n 30 "$LOG"; exit 1; }
if grep -q "expected version" "$LOG"; then
    echo "build-device.sh: the compiler refused the PGO profiles (build.log: \"expected version\")" >&2
fi
"$STRIP" -o "$OUT/bananads" "$B/bananads"
grep -qaF " ($ID)" "$OUT/bananads" || { echo "build-device.sh: the build id ($ID) is not in $OUT/bananads" >&2; exit 1; }
"$STRIP" -o "$OUT/bananads-difftest" "$B/bananads-difftest"
"$STRIP" -o "$OUT/bananads-thunkcheck" "$B/bananads-thunkcheck"
"$STRIP" -o "$OUT/bananads-jitcycles" "$B/bananads-jitcycles"
echo "BananaDS $ID${BL:+ + $(ls "$BL"/buildroot/patches/bananads/*.patch | wc -l) BananaLinux patches}${MELONDS:+ on $MELONDS}${BANANADS_BOOTLIN:+, Bootlin GCC}"
echo "$OUT/bananads"
echo "$OUT/bananads-difftest"
echo "$OUT/bananads-thunkcheck"
echo "$OUT/bananads-jitcycles"
