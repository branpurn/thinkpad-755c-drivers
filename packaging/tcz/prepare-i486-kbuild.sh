#!/bin/sh
# Prepare a pinned Linux 6.18.57 i486 out-of-tree build tree (ARCH=x86,
# 32-bit) and optionally compile modules/wd24adv.ko against it.
#
# This is a compile check for missing prototypes and bad exports. The
# resulting vermagic is NOT the floppy kernel (6.18.57-tc755x). A
# loadable .tcz still needs a module built on that tree.
#
#   sh packaging/tcz/prepare-i486-kbuild.sh prepare
#   sh packaging/tcz/prepare-i486-kbuild.sh compile
#
# Env: DL_DIR, LINUX_TARBALL, LINUX_SRC, KBUILD_DIR, CC, JOBS
set -eu

HERE=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)

LINUX_VER=${LINUX_VER:-6.18.57}
LINUX_SHA256=${LINUX_SHA256:-5bd9acdc82ec5efc3790ae840e5aaa40dfde7efff261cf6dde902dc570acf98c}
LINUX_URL=${LINUX_URL:-https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-${LINUX_VER}.tar.xz}

DL_DIR=${DL_DIR:-${LINUX_DL_DIR:-$HERE/.kbuild/dl}}
KBUILD_DIR=${KBUILD_DIR:-${KDIR:-$HERE/.kbuild/kbuild}}
LINUX_SRC=${LINUX_SRC:-$HERE/.kbuild/linux-$LINUX_VER}
JOBS=${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)}

if command -v gcc-14 >/dev/null 2>&1; then
	CC=${CC:-gcc-14}
else
	CC=${CC:-gcc}
fi

# ARCH=x86 is the user-facing name. Make still understands i386 as the
# 32-bit alias that selects SRCARCH=x86. We try x86 first, then i386.
ARCH=${ARCH:-x86}

log() { printf 'i486-kbuild: %s\n' "$*" >&2; }
die() { printf 'i486-kbuild: %s\n' "$*" >&2; exit 1; }

ensure_cc_i486() {
	t=$(mktemp /tmp/wd24-i486-XXXXXX.c)
	echo 'int f(void){return 0;}' > "$t"
	if ! "$CC" -Werror=frame-larger-than=1280 -c "$t" -o "$t.o" 2>/dev/null; then
		rm -f "$t" "$t.o"
		die "$CC does not accept -Werror=frame-larger-than=1280"
	fi
	rm -f "$t" "$t.o"
}

fetch_tarball() {
	if [ -n "${LINUX_TARBALL:-}" ]; then
		[ -f "$LINUX_TARBALL" ] || die "LINUX_TARBALL not a file: $LINUX_TARBALL"
		echo "$LINUX_SHA256  $LINUX_TARBALL" | sha256sum -c --quiet - \
			|| die "checksum mismatch: $LINUX_TARBALL"
		echo "$LINUX_TARBALL"
		return
	fi
	mkdir -p "$DL_DIR"
	tb="$DL_DIR/linux-$LINUX_VER.tar.xz"
	if [ ! -f "$tb" ]; then
		log "downloading $LINUX_URL"
		curl -fL --retry 4 --retry-delay 4 -o "$tb.part" "$LINUX_URL"
		mv "$tb.part" "$tb"
	fi
	echo "$LINUX_SHA256  $tb" | sha256sum -c --quiet - || die "checksum mismatch: $tb"
	echo "$tb"
}

unpack_src() {
	tb=$(fetch_tarball)
	if [ ! -f "$LINUX_SRC/Makefile" ]; then
		mkdir -p "$(dirname "$LINUX_SRC")"
		parent=$(dirname "$LINUX_SRC")
		log "extracting $(basename "$tb")"
		tar -C "$parent" -xf "$tb"
		# Tarball directory is linux-$LINUX_VER. If LINUX_SRC is a
		# different path, move it.
		if [ ! -f "$LINUX_SRC/Makefile" ]; then
			if [ -d "$parent/linux-$LINUX_VER" ]; then
				mv "$parent/linux-$LINUX_VER" "$LINUX_SRC"
			else
				die "unpack did not produce $LINUX_SRC"
			fi
		fi
	fi
	[ -f "$LINUX_SRC/Makefile" ] || die "no kernel Makefile in $LINUX_SRC"
}

merge_kconfig() {
	src=$1
	kdir=$2
	arch=$3
	rm -rf "$kdir"
	mkdir -p "$kdir"
	log "tinyconfig ARCH=$arch"
	make -s -C "$src" O="$kdir" ARCH="$arch" tinyconfig
	frags="$HERE/kconfig-i486.fragment"
	if [ -f "$ROOT/config/wd24adv-ci.fragment" ]; then
		frags="$ROOT/config/wd24adv-ci.fragment $frags"
	fi
	KCONFIG_CONFIG="$kdir/.config" "$src/scripts/kconfig/merge_config.sh" \
		-m -O "$kdir" "$kdir/.config" $frags >/dev/null
	make -s -C "$src" O="$kdir" ARCH="$arch" olddefconfig
}

config_is_i486() {
	kdir=$1
	grep -q '^CONFIG_64BIT=y' "$kdir/.config" && return 1
	grep -q '^CONFIG_M486=y' "$kdir/.config" || return 1
	grep -q '^CONFIG_MODULES=y' "$kdir/.config" || return 1
	return 0
}

prepare() {
	ensure_cc_i486
	unpack_src
	mkdir -p "$KBUILD_DIR"
	if [ -f "$KBUILD_DIR/include/config/kernel.release" ] \
		&& [ -x "$KBUILD_DIR/scripts/mod/modpost" ] \
		&& [ -f "$KBUILD_DIR/.config" ] \
		&& config_is_i486 "$KBUILD_DIR"; then
		log "reusing $KBUILD_DIR ($(cat "$KBUILD_DIR/include/config/kernel.release"))"
		return 0
	fi
	arch=$ARCH
	merge_kconfig "$LINUX_SRC" "$KBUILD_DIR" "$arch"
	if ! config_is_i486 "$KBUILD_DIR"; then
		log "ARCH=$arch stayed 64-bit or not M486; retrying ARCH=i386"
		arch=i386
		merge_kconfig "$LINUX_SRC" "$KBUILD_DIR" "$arch"
	fi
	config_is_i486 "$KBUILD_DIR" || die "failed to produce a 32-bit i486 .config"
	log "modules_prepare ARCH=$arch CC=$CC"
	make -s -C "$LINUX_SRC" O="$KBUILD_DIR" ARCH="$arch" CC="$CC" \
		-j"$JOBS" modules_prepare
	# Record the Make ARCH that actually produced this tree.
	printf '%s\n' "$arch" > "$KBUILD_DIR/.wd24-arch"
	kver=$(cat "$KBUILD_DIR/include/config/kernel.release")
	log "ready kver=$kver arch=$arch"
}

module_arch() {
	if [ -f "$KBUILD_DIR/.wd24-arch" ]; then
		cat "$KBUILD_DIR/.wd24-arch"
	else
		echo "$ARCH"
	fi
}

# modules_prepare does not emit a real Module.symvers. Seed one from
# the floppy export allowlist so modpost still rejects unknown imports.
ensure_symvers() {
	sv="$KBUILD_DIR/Module.symvers"
	list="$ROOT/modules/wd24adv/floppy-exports.txt"
	[ -f "$list" ] || die "no floppy allowlist $list"
	# Keep a kernel-generated table (non-zero CRCs). Always refresh
	# our 0x00000000 seed so allowlist additions are not dropped.
	if [ -s "$sv" ] && grep -q 'EXPORT_SYMBOL' "$sv" \
		&& grep -Eq '^0x[1-9a-fA-F]' "$sv"; then
		return 0
	fi
	log "seeding Module.symvers from floppy-exports.txt"
	: > "$sv"
	while IFS= read -r s; do
		[ -n "$s" ] || continue
		case "$s" in \#*) continue ;; esac
		# CRC unused without CONFIG_MODVERSIONS; namespace empty.
		printf '0x00000000\t%s\tvmlinux\tEXPORT_SYMBOL\t\n' "$s" >> "$sv"
	done < "$list"
}

compile() {
	prepare
	ensure_symvers
	m="$ROOT/modules/wd24adv"
	[ -f "$m/Kbuild" ] || die "no wd24adv Kbuild at $m"
	arch=$(module_arch)
	log "compile wd24adv ARCH=$arch CC=$CC M=$m"
	make -C "$KBUILD_DIR" ARCH="$arch" M="$m" CC="$CC" -j"$JOBS" modules
	ko="$m/wd24adv.ko"
	[ -f "$ko" ] || die "compile produced no $ko"
	if command -v nm >/dev/null 2>&1; then
		if nm -u "$ko" | grep -q '__kmalloc_large_noprof'; then
			die "module imports __kmalloc_large_noprof"
		fi
	fi
	if [ -x "$ROOT/scripts/check-ko-exports.sh" ]; then
		sh "$ROOT/scripts/check-ko-exports.sh" "$ko"
	fi
	log "ko $(stat -c '%s' "$ko") bytes $ko"
	printf '%s\n' "$ko"
}

cmd=${1:-prepare}
case "$cmd" in
prepare) prepare ;;
compile) compile ;;
seed-symvers)
	mkdir -p "$KBUILD_DIR"
	ensure_symvers
	log "Module.symvers $(wc -l < "$KBUILD_DIR/Module.symvers") symbols"
	;;
*)
	die "usage: $0 prepare|compile|seed-symvers"
	;;
esac
