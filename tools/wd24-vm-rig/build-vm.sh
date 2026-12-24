#!/bin/sh
# Build the i486 kernel, wd24adv.ko, busybox initramfs, and guest tools.
# QEMU itself is tools/wd24-vm-rig/qemu/build-qemu.sh.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
HERE=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
# shellcheck disable=SC1091
. "$HERE/qemu/pins.env"
DL=${WD24X_DL:-$ROOT/dl}
BUILD=${WD24X_BUILD:-$ROOT/build/wd24-vm-rig}
JOBS=${JOBS:-$(nproc 2>/dev/null || echo 2)}
mkdir -p "$DL" "$BUILD"

fetch() {
	url=$1 sum=$2 dest=$3
	if [ ! -f "$dest" ]; then
		curl -fL --retry 3 -o "$dest.part" "$url"
		mv "$dest.part" "$dest"
	fi
	echo "$sum  $dest" | sha256sum -c --quiet -
}

# glibc static objects use CMOV. The guest CPU is 486 (no CMOV).
mc=$DL/i486-linux-musl-cross.tgz
fetch "$MUSL_CROSS_URL" "$MUSL_CROSS_SHA256" "$mc"
if [ ! -x "$BUILD/i486-linux-musl-cross/bin/i486-linux-musl-gcc" ]; then
	tar -C "$BUILD" -xzf "$mc"
fi
GUEST_CC=${WD24X_GUEST_CC:-$BUILD/i486-linux-musl-cross/bin/i486-linux-musl-gcc}
GUEST_STRIP=${WD24X_GUEST_STRIP:-$BUILD/i486-linux-musl-cross/bin/i486-linux-musl-strip}
GUEST_CFLAGS="-static -march=i486 -mtune=i486 -O2"

# --- Linux ---
kl=$DL/linux-$LINUX_VER.tar.xz
fetch "$LINUX_URL" "$LINUX_SHA256" "$kl"
KSRC=$BUILD/linux-$LINUX_VER
if [ ! -f "$KSRC/Makefile" ]; then
	tar -C "$BUILD" -xf "$kl"
fi
KOBJ=$BUILD/kernel-obj
mkdir -p "$KOBJ"
FRAG=$HERE/kernel/tiny-i486.fragment
need_kcfg=0
if [ ! -f "$KOBJ/.config" ]; then
	need_kcfg=1
elif [ "$FRAG" -nt "$KOBJ/.config" ]; then
	need_kcfg=1
fi
if [ "$need_kcfg" = 1 ]; then
	make -C "$KSRC" O="$KOBJ" ARCH=i386 tinyconfig
	KCONFIG_CONFIG="$KOBJ/.config" "$KSRC/scripts/kconfig/merge_config.sh" \
		-m -O "$KOBJ" "$KOBJ/.config" "$FRAG" \
		>/dev/null
	make -C "$KSRC" O="$KOBJ" ARCH=i386 olddefconfig
	rm -f "$KOBJ/arch/x86/boot/bzImage" "$KOBJ/Module.symvers"
fi
if [ ! -f "$KOBJ/arch/x86/boot/bzImage" ]; then
	make -C "$KSRC" O="$KOBJ" ARCH=i386 -j"$JOBS" \
		KBUILD_BUILD_USER=builder KBUILD_BUILD_HOST=wd24vm bzImage
fi
cp -f "$KOBJ/arch/x86/boot/bzImage" "$BUILD/bzImage"

# --- wd24adv.ko ---
if [ ! -f "$KOBJ/Module.symvers" ]; then
	make -C "$KSRC" O="$KOBJ" ARCH=i386 -j"$JOBS" \
		KBUILD_BUILD_USER=builder KBUILD_BUILD_HOST=wd24vm modules
fi
make -C "$KOBJ" ARCH=i386 M="$ROOT/modules/wd24adv" -j"$JOBS" modules
cp -f "$ROOT/modules/wd24adv/wd24adv.ko" "$BUILD/wd24adv.ko"

# --- busybox ---
bb=$DL/busybox-$BUSYBOX_VER.tar.bz2
fetch "$BUSYBOX_URL" "$BUSYBOX_SHA256" "$bb"
BBSRC=$BUILD/busybox-$BUSYBOX_VER
if [ ! -f "$BBSRC/Makefile" ]; then
	tar -C "$BUILD" -xjf "$bb"
fi
# Guest is i486. glibc -m32 still emits CMOV; use musl.
BBCC=${WD24X_BB_CC:-$GUEST_CC}
if [ ! -x "$BUILD/busybox" ]; then
	make -C "$BBSRC" allnoconfig
	cat >> "$BBSRC/.config" <<'EOF'
CONFIG_STATIC=y
CONFIG_LFS=y
CONFIG_ASH=y
CONFIG_ASH_ECHO=y
CONFIG_ASH_PRINTF=y
CONFIG_ASH_TEST=y
CONFIG_FEATURE_SH_IS_ASH=y
CONFIG_SH_IS_ASH=y
CONFIG_ECHO=y
CONFIG_CAT=y
CONFIG_LS=y
CONFIG_MKDIR=y
CONFIG_MOUNT=y
CONFIG_UMOUNT=y
CONFIG_INSMOD=y
CONFIG_RMMOD=y
CONFIG_LSMOD=y
CONFIG_DMESG=y
CONFIG_SLEEP=y
CONFIG_GREP=y
CONFIG_HEAD=y
CONFIG_TAIL=y
CONFIG_WC=y
CONFIG_TRUE=y
CONFIG_FALSE=y
CONFIG_REBOOT=y
CONFIG_HALT=y
CONFIG_POWEROFF=y
CONFIG_STTY=y
CONFIG_CTTYHACK=y
CONFIG_SYNC=y
EOF
	yes '' | make -C "$BBSRC" oldconfig
	make -C "$BBSRC" -j"$JOBS" CC="$BBCC" EXTRA_CFLAGS="$GUEST_CFLAGS" \
		LDFLAGS="-static" busybox
	cp -f "$BBSRC/busybox" "$BUILD/busybox"
	file "$BUILD/busybox" | grep -q '32-bit' || {
		echo "busybox is not 32-bit" >&2
		exit 1
	}
fi

# --- guest tools (always rebuilt from this tree) ---
$GUEST_CC $GUEST_CFLAGS -std=gnu11 -o "$BUILD/wd24_run" \
	"$ROOT/tools/wd24-validate/wd24_run.c" \
	"$ROOT/tools/wd24-validate/wd24_chip.c"
file "$BUILD/wd24_run" | grep -q '32-bit' || {
	echo "wd24_run is not 32-bit" >&2
	exit 1
}
$GUEST_CC $GUEST_CFLAGS -std=gnu11 -o "$BUILD/poll3da" \
	"$HERE/guest/poll3da.c"
$GUEST_CC $GUEST_CFLAGS -std=gnu11 -o "$BUILD/sprite_fixture" \
	"$HERE/guest/sprite_fixture.c"
$GUEST_CC $GUEST_CFLAGS -std=gnu11 -o "$BUILD/loadmod" \
	"$HERE/guest/loadmod.c"
$GUEST_CC $GUEST_CFLAGS -std=gnu11 -o "$BUILD/desktop_scan" \
	"$HERE/guest/desktop_scan.c"
$GUEST_CC $GUEST_CFLAGS -std=gnu11 -o "$BUILD/desktop_stress" \
	"$HERE/guest/desktop_stress.c"
$GUEST_CC $GUEST_CFLAGS -std=gnu11 -I"$ROOT/tools/libwd24" \
	-o "$BUILD/wd24-partial" \
	"$ROOT/tools/libwd24/wd24_partial.c" \
	"$ROOT/tools/libwd24/wd24.c"

# Optional wd24_fbtest from a sibling branch, never committed here.
# Live proof uses origin/cursor/wd24-fbtest-desktop-pm-1e9e (c020672):
# volatile stores at the 64 KiB bank boundary so gcc -O2 does not
# merge p[0xffff]/p[0x10000] into one unaligned 16-bit write, and a
# LETTER2X/DIRECT PRESENT fill so mapped PRESENT hits -EBUSY.
FBTEST_SRC=${WD24X_FBTEST_SRC:-}
if [ -z "$FBTEST_SRC" ] && [ -d /tmp/wd24-fbtest/tools/wd24-fbtest ]; then
	FBTEST_SRC=/tmp/wd24-fbtest/tools/wd24-fbtest
fi
if [ -n "$FBTEST_SRC" ] && [ -f "$FBTEST_SRC/wd24_fbtest.c" ]; then
	FBTEST_BUILD=$BUILD/fbtest-src
	rm -rf "$FBTEST_BUILD"
	mkdir -p "$FBTEST_BUILD"
	cp -a "$FBTEST_SRC"/. "$FBTEST_BUILD"/
	if $GUEST_CC $GUEST_CFLAGS -std=gnu11 -I"$FBTEST_BUILD" \
		-I"$ROOT/modules/wd24adv" \
		-o "$BUILD/wd24_fbtest" \
		"$FBTEST_BUILD/wd24_fbtest.c" \
		"$FBTEST_BUILD/wd24_fb_live.c" \
		"$FBTEST_BUILD/wd24_fb_cases.c" \
		"$FBTEST_BUILD/wd24_fb_mock.c" 2>"$BUILD/wd24_fbtest.err"; then
		echo "wd24_fbtest: built from $FBTEST_SRC"
	else
		echo "wd24_fbtest: skip (compile failed)" >&2
		cat "$BUILD/wd24_fbtest.err" >&2 || true
		rm -f "$BUILD/wd24_fbtest"
	fi
fi

# --- wd24x-doom (legal Freedoom IWAD only). Engine pin is DOOMGENERIC_PIN.
# tools/wd24-doom/build.sh is not modified; this wrapper points it at a
# gcc -m32 toolchain when the musl cross is absent. ---
need_doom=0
if [ ! -x "$BUILD/wd24x-doom" ]; then
	need_doom=1
elif readelf -p .comment "$BUILD/wd24x-doom" 2>/dev/null | grep -q Ubuntu; then
	# Host gcc -m32 emits CMOV; the guest CPU is 486.
	echo "wd24x-doom: rebuilding (host glibc/CMOV binary)"
	need_doom=1
fi
if [ "$need_doom" = 1 ]; then
	DG=$BUILD/doomgeneric
	if [ ! -d "$DG/.git" ]; then
		git clone "$DOOMGENERIC_URL" "$DG"
		git -C "$DG" checkout "$DOOMGENERIC_PIN"
	fi
	WD24X_DOOM_CC=$GUEST_CC
	WD24X_DOOM_STRIP=$GUEST_STRIP
	export WD24X_DOOM_CC WD24X_DOOM_STRIP
	export WD24X_DOOM_SRC="$DG/doomgeneric"
	export WD24X_DOOM_OUT="$BUILD/wd24x-doom"
	# FAST empty keeps the pin's i_video.c / r_draw.c unmodified.
	WD24X_DOOM_FAST= sh "$ROOT/tools/wd24-doom/build.sh"
	cp -f "$BUILD/wd24x-doom" "$BUILD/wd24x-doom.bin" 2>/dev/null || true
	if [ -x "$BUILD/wd24x-doom.s" ]; then
		cp -f "$BUILD/wd24x-doom.s" "$BUILD/wd24x-doom"
	fi
fi
if [ -x "$BUILD/wd24x-doom" ]; then
	NM=${WD24X_GUEST_NM:-$BUILD/i486-linux-musl-cross/bin/i486-linux-musl-nm}
	if [ -x "$NM" ] && "$NM" -P "$BUILD/wd24x-doom" 2>/dev/null | grep -q 'wd24_begin_frame'; then
		echo "wd24x-doom: libwd24 linked (wd24_begin_frame)"
	elif strings "$BUILD/wd24x-doom" | grep -q 'WD24X-DOOM flip cr0c'; then
		echo "wd24x-doom: libwd24 flip path present"
	else
		echo "wd24x-doom: warning: libwd24 flip path not found" >&2
	fi
fi

# --- Freedoom IWAD (legal) ---
fd=$DL/freedoom-$FREEDOOM_VER.zip
fetch "$FREEDOOM_URL" "$FREEDOOM_SHA256" "$fd"
if [ ! -f "$BUILD/freedoom1.wad" ]; then
	mkdir -p "$BUILD/freedoom"
	unzip -qo "$fd" -d "$BUILD/freedoom"
	cp -f "$BUILD/freedoom/freedoom-$FREEDOOM_VER/freedoom1.wad" \
		"$BUILD/freedoom1.wad"
fi
# Tiny Core-shaped .tcz (live vermagic) plus extracted /usr/local tree.
sh "$HERE/host/pack-tcz.sh"

# Partitionless ext2 image on the isapc ISA IDE bus. Never committed.
# Holds the IWAD, the .tcz squashfs files, and the extracted TC layout.
if [ -f "$BUILD/freedoom1.wad" ]; then
	STAGE=$BUILD/iwad-root
	rm -rf "$STAGE"
	mkdir -p "$STAGE/wad" "$STAGE/tcz"
	cp -f "$BUILD/freedoom1.wad" "$STAGE/wad/freedoom1.wad"
	if [ -d "$BUILD/tcz" ]; then
		cp -f "$BUILD/tcz/"*.tcz "$STAGE/tcz/" 2>/dev/null || true
		cp -f "$BUILD/tcz/"*.tcz.list "$STAGE/tcz/" 2>/dev/null || true
		cp -f "$BUILD/tcz/"*.tcz.info "$STAGE/tcz/" 2>/dev/null || true
		if [ -d "$BUILD/tcz/extracted/usr" ]; then
			cp -a "$BUILD/tcz/extracted/usr" "$STAGE/usr"
		fi
	fi
	# 40 MiB: 28.8 MiB wad + tcz/extracted tree + ext2 metadata.
	dd if=/dev/zero of="$BUILD/freedoom.img" bs=1M count=40 status=none
	/usr/sbin/mkfs.ext2 -F -m 0 -L FREEDOOM -d "$STAGE" \
		"$BUILD/freedoom.img"
	echo "freedoom.img: $(stat -c%s "$BUILD/freedoom.img") bytes"
fi

# --- initramfs ---
ST=$BUILD/initroot
rm -rf "$ST"
mkdir -p "$ST/bin" "$ST/sbin" "$ST/proc" "$ST/sys" "$ST/dev" "$ST/tmp" \
	"$ST/wd24" "$ST/lib"
cp -f "$BUILD/busybox" "$ST/bin/busybox"
for a in sh ash echo cat ls mkdir mount umount insmod rmmod lsmod dmesg \
	sleep grep head tail wc true false reboot halt poweroff stty sync; do
	ln -sf busybox "$ST/bin/$a"
done
cp -f "$BUILD/wd24adv.ko" "$ST/wd24/wd24adv.ko"
cp -f "$BUILD/wd24_run" "$ST/wd24/wd24_run"
cp -f "$BUILD/poll3da" "$ST/wd24/poll3da"
cp -f "$BUILD/sprite_fixture" "$ST/wd24/sprite_fixture"
cp -f "$BUILD/loadmod" "$ST/wd24/loadmod"
cp -f "$BUILD/desktop_scan" "$ST/wd24/desktop_scan"
cp -f "$BUILD/desktop_stress" "$ST/wd24/desktop_stress"
cp -f "$BUILD/wd24-partial" "$ST/wd24/wd24-partial"
if [ -x "$BUILD/wd24_fbtest" ]; then
	cp -f "$BUILD/wd24_fbtest" "$ST/wd24/wd24_fbtest"
fi
# Freedoom 0.13.0 is 28 MiB. The 755C-sized guest is 36 MiB, so the
# IWAD is omitted unless WD24X_INCLUDE_IWAD=1. The sprite fixture
# covers FLIP=0/1. The wad is still fetched for host-side reference.
if [ "${WD24X_INCLUDE_IWAD:-0}" = "1" ] && [ -f "$BUILD/freedoom1.wad" ]; then
	cp -f "$BUILD/freedoom1.wad" "$ST/wd24/freedoom1.wad"
fi
if [ -x "$BUILD/wd24x-doom" ]; then
	cp -f "$BUILD/wd24x-doom" "$ST/wd24/wd24x-doom"
fi
cp -f "$HERE/guest/init.sh" "$ST/init"
cp -f "$HERE/guest/run-baseline.sh" "$ST/wd24/run-baseline.sh"
chmod 755 "$ST/init" "$ST/wd24/run-baseline.sh" "$ST/wd24/wd24_run" \
	"$ST/wd24/poll3da" "$ST/wd24/sprite_fixture" "$ST/wd24/loadmod" \
	"$ST/wd24/desktop_scan" "$ST/wd24/desktop_stress" "$ST/wd24/wd24-partial"
if [ -x "$ST/wd24/wd24_fbtest" ]; then
	chmod 755 "$ST/wd24/wd24_fbtest"
fi
( cd "$ST" && find . | cpio -H newc -o ) | gzip -9 > "$BUILD/initramfs.cpio.gz"
echo "$BUILD/bzImage"
echo "$BUILD/initramfs.cpio.gz"
