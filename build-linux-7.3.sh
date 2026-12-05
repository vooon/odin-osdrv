#!/bin/bash
# Build the video modules against mainline Linux (run inside the build
# container). Usage: build-linux-7.3.sh [-k] [module ...]
#   KERNEL_DIR   kernel build directory (default /work/output/k73-a53)
#   CROSS_COMPILE toolchain prefix
#   CHIP         cv181x (default) or cv180x
# -k keeps going after errors and turns unresolved symbols into warnings
# (census mode); logs are left in build-<module>.log.
HERE=$(cd "$(dirname "$0")" && pwd)
: "${KERNEL_DIR:=/work/output/k73-a53}"
: "${CROSS_COMPILE:=/opt/toolchains/aarch64-linux-musl-gcc16/bin/aarch64-buildroot-linux-musl-}"
: "${ARCH:=arm64}"
: "${CHIP:=cv181x}"
CHIP_U=$(echo "$CHIP" | tr a-z A-Z)
KEEP=
if [ "$1" = "-k" ]; then KEEP="-k KBUILD_MODPOST_WARN=1"; shift; fi
# In dependency order; this is also the order to load them.
MODS=${*:-ion sys base cif snsr_i2c vi vpss dwa rgn tpu vcodec jpeg cvi_vc_drv}
rc=0
for m in $MODS; do
	d=$HERE/interdrv/$m
	make -C "$d" PWD="$d" KERNEL_DIR="$KERNEL_DIR" ARCH="$ARCH" CROSS_COMPILE="$CROSS_COMPILE" \
		CVIARCH="$CHIP_U" CVIARCH_L="$CHIP" CHIP_ARCH="$CHIP_U" CHIP_ARCH_L="$CHIP" \
		INTRERDRV_FLAGS= $KEEP -j"$(nproc)" all > "$HERE/build-$m.log" 2>&1
	r=$?
	echo "$m: rc=$r errors=$(grep -c ' error: ' "$HERE/build-$m.log") warnings=$(grep -c ' warning: ' "$HERE/build-$m.log") undefined=$(grep -c 'undefined!' "$HERE/build-$m.log") ko=$(find "$d" -name '*.ko' | tr '\n' ' ')"
	if [ $r -ne 0 ]; then rc=1; [ -n "$KEEP" ] || exit 1; fi
done
exit $rc
