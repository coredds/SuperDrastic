#!/bin/sh
# Run on an AArch64 host, or with the Debian cross compiler and qemu-user.
set -eu
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
src=../../../src/rast
case $(uname -m) in
    aarch64) cc=${CC:-cc}; set -- ;;
    *) cc=${CC:-aarch64-linux-gnu-gcc}; set -- qemu-aarch64 -L "${QEMU_LD_PREFIX:-/usr/aarch64-linux-gnu}" ;;
esac
"$cc" -O2 -ffp-contract=off -ffunction-sections -fdata-sections -Wl,--gc-sections \
    -I"$src" t_fused.c "$src/fused_asm.c" "$src/fused_neon.c" "$src/rast_kern.S" -o "$out/test" -lm
"$@" "$out/test"
