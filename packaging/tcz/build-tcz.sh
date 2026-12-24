#!/bin/sh
# Reproducible Tiny Core 32-bit .tcz builder for wd24adv.
#
#   sh packaging/tcz/build-tcz.sh
#   sh packaging/tcz/build-tcz.sh --ko PATH --kver KVER --out DIR
#   sh packaging/tcz/build-tcz.sh --stub          # layout fixture, not loadable
#   sh packaging/tcz/build-tcz.sh --module-only
#   sh packaging/tcz/build-tcz.sh --tools-only
#
# Produces:
#   wd24adv-<kver>.tcz          kernel module + tce.installed (depmod -a)
#   wd24adv-tools.tcz           validation/userland tools (+ libwd24 if present)
# plus .dep .info .list .md5.txt next to each archive.
#
# Never stages, copies, or names wd90c24fb. The stable framebuffer
# driver stays in fb-wd90c24.tcz.
set -eu

HERE=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)

OUT=${OUT:-$HERE/out}
SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-1767225600}
STUB=${STUB:-0}
MODULE_ONLY=0
TOOLS_ONLY=0
KO=${KO:-}
KVER=${KVER:-}

usage() {
	sed -n '2,16p' "$0" | sed 's/^# \?//'
	exit "${1:-0}"
}

while [ $# -gt 0 ]; do
	case "$1" in
	-h|--help) usage 0 ;;
	--ko) KO=$2; shift 2 ;;
	--kver) KVER=$2; shift 2 ;;
	--out) OUT=$2; shift 2 ;;
	--stub) STUB=1; shift ;;
	--module-only) MODULE_ONLY=1; shift ;;
	--tools-only) TOOLS_ONLY=1; shift ;;
	*) printf 'build-tcz: unknown arg: %s\n' "$1" >&2; usage 1 ;;
	esac
done

log() { printf 'build-tcz: %s\n' "$*" >&2; }
die() { printf 'build-tcz: %s\n' "$*" >&2; exit 1; }

command -v mksquashfs >/dev/null 2>&1 || die "mksquashfs missing (apt install squashfs-tools)"

# Refuse to ship the stable driver from this pipeline.
forbid_wd90() {
	p=$1
	case "$p" in
	*wd90c24fb*|*wd90c24_hw*|*fb-wd90c24*)
		die "refusing path that names wd90c24fb: $p"
		;;
	esac
}

sanitize_kver() {
	printf '%s' "$1" | tr -cd 'A-Za-z0-9._-'
}

human_size() {
	awk -v b="$1" 'BEGIN {
		if (b < 1024) printf "%dB\n", b
		else if (b < 1048576) printf "%.1fK\n", b/1024
		else printf "%.1fM\n", b/1048576
	}'
}

vermagic_of() {
	ko=$1
	if command -v modinfo >/dev/null 2>&1; then
		got=$(modinfo -F vermagic "$ko" 2>/dev/null | head -n 1 || true)
		if [ -n "$got" ]; then
			printf '%s\n' "$got"
			return 0
		fi
	fi
	# ELF .modinfo fallback when the host has no kmod.
	if command -v strings >/dev/null 2>&1; then
		strings "$ko" | sed -n 's/^vermagic=//p' | head -n 1
	fi
}

is_elf() {
	[ -f "$1" ] || return 1
	od -An -N4 -tx1 "$1" 2>/dev/null | grep -q '7f 45 4c 46'
}

touch_repro() {
	find "$1" -exec touch -h -d "@$SOURCE_DATE_EPOCH" {} +
}

squash() {
	stage=$1
	tcz=$2
	touch_repro "$stage"
	rm -f "$tcz"
	# squashfs-tools 4.6+ refuses SOURCE_DATE_EPOCH together with
	# -mkfs-time. Pass the epoch on the command line only.
	env -u SOURCE_DATE_EPOCH mksquashfs "$stage" "$tcz" \
		-comp xz -b 128k -Xdict-size 100% \
		-noappend -all-root -no-xattrs -no-exports \
		-mkfs-time "$SOURCE_DATE_EPOCH" -all-time "$SOURCE_DATE_EPOCH" \
		-quiet >/dev/null
}

write_info() {
	info=$1
	title=$2
	desc=$3
	version=$4
	size=$5
	comments=$6
	{
		printf 'Title:          %s\n' "$title"
		printf 'Description:    %s\n' "$desc"
		printf 'Version:        %s\n' "$version"
		printf 'Author:         wd24adv contributors\n'
		printf 'Original-site:  https://github.com/branpurn/thinkpad-755c-drivers\n'
		printf 'Copying-policy: GPL v2\n'
		printf 'Size:           %s\n' "$size"
		printf 'Extension_by:   wd24adv\n'
		printf 'Tags:           framebuffer video i486 tinycore wd24adv\n'
		printf 'Comments:       %s\n' "$comments"
		printf 'Change-log:     2026/01/01 First reproducible packaging pipeline\n'
		printf 'Current:        2026/01/01 First reproducible packaging pipeline\n'
	} > "$info"
}

finish_meta() {
	name=$1
	stage=$2
	desc=$3
	version=$4
	comments=$5
	dep=$6
	tcz="$OUT/$name.tcz"
	squash "$stage" "$tcz"
	(cd "$stage" && find . ! -type d | sed 's|^\./|/|' | sort) > "$OUT/$name.tcz.list"
	(cd "$OUT" && md5sum "$name.tcz" > "$name.tcz.md5.txt")
	printf '%s\n' "$dep" | sed '/^$/d' > "$OUT/$name.tcz.dep"
	write_info "$OUT/$name.tcz.info" "$name.tcz" "$desc" "$version" \
		"$(human_size "$(stat -c %s "$tcz")")" "$comments"
	log "$name.tcz $(stat -c %s "$tcz") bytes"
}

find_ko() {
	if [ -n "$KO" ]; then
		[ -f "$KO" ] || die "--ko is not a file: $KO"
		forbid_wd90 "$KO"
		printf '%s\n' "$KO"
		return
	fi
	for c in \
		"$ROOT/modules/wd24adv/wd24adv.ko" \
		"$ROOT/out/modules/lib/modules/"*/extra/wd24adv.ko
	do
		if [ -f "$c" ]; then
			forbid_wd90 "$c"
			printf '%s\n' "$c"
			return
		fi
	done
	return 1
}

resolve_kver() {
	ko=$1
	if [ -n "$KVER" ]; then
		sanitize_kver "$KVER"
		return
	fi
	if [ "$STUB" = 1 ]; then
		printf '%s\n' "6.18.57-tc755x"
		return
	fi
	vm=$(vermagic_of "$ko" || true)
	if [ -n "$vm" ]; then
		# First field of vermagic is the release string.
		printf '%s\n' "$vm" | awk '{print $1}'
		return
	fi
	printf '%s\n' "6.18.57-tc755x"
}

compile_tool() {
	src=$1
	dst=$2
	shift 2
	cc=${CC:-}
	if [ -z "$cc" ]; then
		if command -v gcc-14 >/dev/null 2>&1; then
			cc=gcc-14
		else
			cc=gcc
		fi
	fi
	cflags="-O2 -Wall -I$ROOT/modules/wd24adv -I$ROOT/tools/libwd24"
	# Prefer a 32-bit i486 binary. Static if the host has the libs.
	if $cc -m32 -march=i486 -static -o "$dst" $cflags "$src" "$@" 2>/tmp/wd24-tcz-cc.err; then
		:
	elif $cc -m32 -march=i486 -o "$dst" $cflags "$src" "$@" 2>/tmp/wd24-tcz-cc.err; then
		log "tool $(basename "$dst"): i486 (dynamic)"
	elif $cc -o "$dst" $cflags "$src" "$@" 2>/tmp/wd24-tcz-cc.err; then
		log "tool $(basename "$dst"): host compiler (not an i486 CF binary)"
	else
		die "failed to compile $src ($(cat /tmp/wd24-tcz-cc.err))"
	fi
	if command -v strip >/dev/null 2>&1; then
		strip --strip-unneeded "$dst" 2>/dev/null || true
	fi
}

compile_lib() {
	src=$1
	dst=$2
	cc=${CC:-}
	if [ -z "$cc" ]; then
		if command -v gcc-14 >/dev/null 2>&1; then
			cc=gcc-14
		else
			cc=gcc
		fi
	fi
	cflags="-O2 -Wall -I$ROOT/modules/wd24adv -I$ROOT/tools/libwd24"
	tmpd=$(mktemp -d)
	o="$tmpd/$(basename "$src" .c).o"
	if $cc -m32 -march=i486 -c -o "$o" $cflags "$src" 2>/tmp/wd24-tcz-cc.err; then
		:
	elif $cc -c -o "$o" $cflags "$src" 2>/tmp/wd24-tcz-cc.err; then
		log "lib $(basename "$dst"): host compiler (not an i486 archive)"
	else
		rm -rf "$tmpd"
		die "failed to compile $src ($(cat /tmp/wd24-tcz-cc.err))"
	fi
	ar rcs "$dst" "$o"
	rm -rf "$tmpd"
}

stage_libwd24() {
	stage=$1
	bindir=$2
	found=0
	srcdir="$ROOT/tools/libwd24"
	if [ -f "$srcdir/wd24.h" ] && [ -f "$srcdir/wd24.c" ]; then
		forbid_wd90 "$srcdir"
		mkdir -p "$stage/usr/local/lib" "$stage/usr/local/include/libwd24"
		cp "$srcdir/wd24.h" "$stage/usr/local/include/libwd24/wd24.h"
		chmod 644 "$stage/usr/local/include/libwd24/wd24.h"
		compile_lib "$srcdir/wd24.c" "$stage/usr/local/lib/libwd24.a"
		chmod 644 "$stage/usr/local/lib/libwd24.a"
		found=1
		if [ -n "$bindir" ] && [ -f "$srcdir/wd24_partial.c" ]; then
			compile_tool "$srcdir/wd24_partial.c" "$bindir/wd24-partial" \
				"$srcdir/wd24.c"
			chmod 755 "$bindir/wd24-partial"
		fi
		log "staged libwd24 (header + static lib)"
	fi
	for d in "$ROOT/libwd24" "$ROOT/modules/wd24adv/libwd24"; do
		[ -d "$d" ] || continue
		forbid_wd90 "$d"
		mkdir -p "$stage/usr/local/lib" "$stage/usr/local/include/libwd24"
		if find "$d" -maxdepth 1 -name '*.h' | grep -q .; then
			cp "$d"/*.h "$stage/usr/local/include/libwd24/"
		fi
		if find "$d" -maxdepth 1 \( -name '*.a' -o -name '*.so' -o -name '*.so.*' \) | grep -q .; then
			cp "$d"/*.a "$d"/*.so "$d"/*.so.* "$stage/usr/local/lib/" 2>/dev/null || true
		fi
		found=1
	done
	if [ "$found" = 0 ]; then
		log "libwd24 not present; tools tcz has validation binaries only"
	fi
}

build_module_tcz() {
	ko=$1
	kver=$2
	name="wd24adv-$kver"
	stage="$HERE/stage/$name"
	rm -rf "$stage"
	moddir="$stage/usr/local/lib/modules/$kver/kernel/drivers/video/fbdev"
	instdir="$stage/usr/local/tce.installed"
	mkdir -p "$moddir" "$instdir"
	dest="$moddir/wd24adv.ko"
	forbid_wd90 "$ko"
	cp "$ko" "$dest"
	if is_elf "$dest" && command -v strip >/dev/null 2>&1; then
		strip --strip-debug "$dest" 2>/dev/null || true
	fi
	chmod 644 "$dest"
	# Hook name must match the extension file without .tcz.
	inst="$instdir/$name"
	cat > "$inst" << EOF
#!/bin/sh
# Refresh modules.dep after this extension is mounted.
# Does not load the module. Does not touch wd90c24fb.
PACKAGED_KVER='$kver'
PATH=/usr/local/sbin:/sbin:/usr/local/bin:/bin:\$PATH
command -v depmod >/dev/null 2>&1 || exit 0
if [ -d /usr/local/lib/modules/"\$PACKAGED_KVER" ]; then
	depmod -a -b /usr/local "\$PACKAGED_KVER"
fi
depmod -a
EOF
	chmod 755 "$inst"
	chmod 775 "$instdir"
	comments="Kernel module for the WD90C24 experimental driver. Load modutils.tcz first. The tce.installed hook runs depmod -a only; it does not insmod and it does not touch wd90c24fb. Do not load together with fb-wd90c24.tcz. A loadable module needs vermagic 6.18.57-tc755x mod_unload 486."
	if [ "$STUB" = 1 ]; then
		comments="$comments This archive was built with --stub and must not be loaded."
	fi
	finish_meta "$name" "$stage" \
		"WD90C24 experimental fbdev (wd24adv) for kernel $kver" \
		"$kver" \
		"$comments" \
		"modutils.tcz"
}

build_tools_tcz() {
	name=wd24adv-tools
	stage="$HERE/stage/$name"
	rm -rf "$stage"
	bindir="$stage/usr/local/bin"
	sharedir="$stage/usr/local/share/wd24adv"
	instdir="$stage/usr/local/tce.installed"
	mkdir -p "$bindir" "$sharedir" "$instdir"

	# Userland C tools from tools/wd24-validate (copied, not modified).
	if [ -f "$ROOT/tools/wd24-validate/wd24_probe.c" ]; then
		compile_tool "$ROOT/tools/wd24-validate/wd24_probe.c" "$bindir/wd24-probe"
		chmod 755 "$bindir/wd24-probe"
	fi
	if [ -f "$ROOT/tools/wd24-validate/wd24_run.c" ] \
		&& [ -f "$ROOT/tools/wd24-validate/wd24_chip.c" ]; then
		compile_tool "$ROOT/tools/wd24-validate/wd24_run.c" "$bindir/wd24-run" \
			"$ROOT/tools/wd24-validate/wd24_chip.c"
		chmod 755 "$bindir/wd24-run"
	fi

	# Scripts and data. Wrappers point the originals at packaged bins.
	for f in probe.sh validate.sh check_log.py check_footage.py thresholds.conf; do
		src="$ROOT/tools/wd24-validate/$f"
		[ -f "$src" ] || continue
		forbid_wd90 "$src"
		cp "$src" "$sharedir/$f"
		chmod 644 "$sharedir/$f"
	done
	[ -f "$sharedir/probe.sh" ] && chmod 755 "$sharedir/probe.sh"
	[ -f "$sharedir/validate.sh" ] && chmod 755 "$sharedir/validate.sh"
	[ -f "$sharedir/check_log.py" ] && chmod 755 "$sharedir/check_log.py"
	[ -f "$sharedir/check_footage.py" ] && chmod 755 "$sharedir/check_footage.py"

	cat > "$bindir/wd24-validate" << 'EOF'
#!/bin/sh
# Launch the packaged validate.sh with the packaged wd24-run.
SHARE=/usr/local/share/wd24adv
BIN=/usr/local/bin/wd24-run
if [ -x "$BIN" ]; then
	WD24X_VALIDATE_BIN=$BIN
	export WD24X_VALIDATE_BIN
fi
exec /bin/sh "$SHARE/validate.sh" "$@"
EOF
	cat > "$bindir/wd24-probe-run" << 'EOF'
#!/bin/sh
SHARE=/usr/local/share/wd24adv
BIN=/usr/local/bin/wd24-probe
if [ -x "$BIN" ]; then
	WD24X_PROBE_BIN=$BIN
	export WD24X_PROBE_BIN
fi
exec /bin/sh "$SHARE/probe.sh" "$@"
EOF
	chmod 755 "$bindir/wd24-validate" "$bindir/wd24-probe-run"

	stage_libwd24 "$stage" "$bindir"

	inst="$instdir/$name"
	cat > "$inst" << 'EOF'
#!/bin/sh
# Userland tools only. No kernel module. Does not touch wd90c24fb.
exit 0
EOF
	chmod 755 "$inst"
	chmod 775 "$instdir"

	finish_meta "$name" "$stage" \
		"wd24adv validation and userland tools (optional libwd24)" \
		"1.0" \
		"Userland helpers for wd24adv. Independent of fb-wd90c24.tcz. Does not overwrite any kernel module. libwd24 is included when present in the source tree." \
		""
}

mkdir -p "$OUT"
# Drop leftover module archives (e.g. a previous --stub kver) so verify
# only sees the build we just produced.
if [ "$TOOLS_ONLY" != 1 ]; then
	find "$OUT" -maxdepth 1 -name 'wd24adv-*.tcz*' ! -name 'wd24adv-tools.tcz*' -delete 2>/dev/null || true
fi

if [ "$TOOLS_ONLY" != 1 ]; then
	if ! ko=$(find_ko); then
		if [ "$STUB" = 1 ]; then
			stubdir=$(mktemp -d)
			ko="$stubdir/wd24adv.ko"
			printf '%s\n' "not a module" > "$ko"
			log "stub ko at $ko (not loadable)"
		else
			die "no wd24adv.ko (pass --ko, build the module, or use --stub)"
		fi
	fi
	kver=$(resolve_kver "$ko")
	[ -n "$kver" ] || die "empty kver"
	build_module_tcz "$ko" "$kver"
fi

if [ "$MODULE_ONLY" != 1 ]; then
	build_tools_tcz
fi

log "done $OUT"
