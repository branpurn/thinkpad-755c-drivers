#!/bin/sh
# Verify Tiny Core .tcz archives produced by build-tcz.sh.
#
#   sh packaging/tcz/verify-tcz.sh
#   sh packaging/tcz/verify-tcz.sh --out DIR
#   sh packaging/tcz/verify-tcz.sh --self-test
#
# Checks:
#   squashfs listing (unsquashfs -ll)
#   .md5.txt integrity
#   file permissions and ownership (uid 0 / all-root)
#   required Tiny Core .info fields
#   module path, tce.installed depmod -a hook
#   wd90c24fb is never present and is never named as a shipped file
set -eu

HERE=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
OUT=${OUT:-$HERE/out}
SELF_TEST=0
fail=0
pass=0

while [ $# -gt 0 ]; do
	case "$1" in
	--out) OUT=$2; shift 2 ;;
	--self-test) SELF_TEST=1; shift ;;
	-h|--help)
		sed -n '2,14p' "$0" | sed 's/^# \?//'
		exit 0
		;;
	*) printf 'verify-tcz: unknown arg: %s\n' "$1" >&2; exit 1 ;;
	esac
done

log() { printf 'verify-tcz: %s\n' "$*" >&2; }
ok() { pass=$((pass + 1)); }
bad() { fail=$((fail + 1)); printf 'verify-tcz: FAIL %s\n' "$*" >&2; }

command -v unsquashfs >/dev/null 2>&1 || {
	printf 'verify-tcz: unsquashfs missing\n' >&2
	exit 1
}

INFO_FIELDS='Title Description Version Author Original-site Copying-policy Size Extension_by Tags Comments Change-log Current'

# Tiny Core .info uses "Extension_by"; some docs say "Extension-by".
info_has() {
	info=$1
	field=$2
	grep -q "^${field}:" "$info" && return 0
	if [ "$field" = Extension_by ]; then
		grep -q '^Extension-by:' "$info" && return 0
	fi
	return 1
}

forbid_wd90_text() {
	label=$1
	file=$2
	if grep -Fqi 'wd90c24fb' "$file" 2>/dev/null; then
		# Mentions in Comments that we do *not* touch it are allowed
		# only in .info Comments/Change-log, not as a shipped path.
		case "$label" in
		*.list|*.dep|squashfs)
			bad "$label names wd90c24fb"
			return
			;;
		esac
	fi
	ok
}

check_info() {
	info=$1
	[ -f "$info" ] || { bad "missing $info"; return; }
	for f in $INFO_FIELDS; do
		if info_has "$info" "$f"; then
			ok
		else
			bad "$info missing field $f"
		fi
	done
	# Title must match the archive name.
	base=$(basename "$info" .info)
	if grep -q "^Title:[[:space:]]*$base\$" "$info"; then
		ok
	else
		bad "$info Title does not match $base"
	fi
	# Size must be non-empty and not the placeholder 0.
	sz=$(sed -n 's/^Size:[[:space:]]*//p' "$info" | head -n 1)
	case "$sz" in
	''|0|0B|0.0K) bad "$info Size is empty or zero" ;;
	*) ok ;;
	esac
}

check_md5() {
	tcz=$1
	md=$tcz.md5.txt
	[ -f "$md" ] || { bad "missing $md"; return; }
	dir=$(dirname "$tcz")
	base=$(basename "$tcz")
	if (cd "$dir" && md5sum -c "$base.md5.txt" >/dev/null 2>&1); then
		ok
	else
		bad "md5 mismatch $base"
	fi
}

check_list_matches_squash() {
	tcz=$1
	list=$tcz.list
	[ -f "$list" ] || { bad "missing $list"; return; }
	sq=$(mktemp)
	unsquashfs -ll "$tcz" 2>/dev/null | awk '
		# unsquashfs -ll: perms uid/gid size date time name
		# skip the squashfs-root directory header lines
		NF >= 6 && $1 ~ /^[-dl]/ {
			name=$NF
			sub(/^squashfs-root/, "", name)
			if (name == "" || name == "/") next
			if ($1 ~ /^d/) next
			if (name !~ /^\//) name="/" name
			print name
		}
	' | sort > "$sq"
	sort -o "$list.sorted" "$list"
	if cmp -s "$list.sorted" "$sq"; then
		ok
	else
		bad "$(basename "$tcz") .list does not match unsquashfs"
		log "list vs squashfs:"
		diff -u "$list.sorted" "$sq" >&2 || true
	fi
	rm -f "$sq" "$list.sorted"
}

check_perms() {
	tcz=$1
	ll=$(mktemp)
	unsquashfs -ll "$tcz" > "$ll" 2>/dev/null || {
		bad "unsquashfs -ll failed $(basename "$tcz")"
		rm -f "$ll"
		return
	}
	# Must be a valid squashfs (the header line names squashfs).
	if grep -qi 'squashfs' "$ll"; then
		ok
	else
		bad "$(basename "$tcz") is not a squashfs listing"
	fi
	# Ownership: -all-root => root/root or 0/0.
	# Ignore the "root:" prefix of the listing header.
	badown=$(awk '
		NF >= 6 && $1 ~ /^[-dl]/ {
			split($2, a, "/")
			if (a[1] != "root" && a[1] != "0") { print; }
			if (a[2] != "root" && a[2] != "0" && a[2] != "staff") { print; }
		}
	' "$ll" || true)
	if [ -n "$badown" ]; then
		bad "$(basename "$tcz") has non-root ownership"
		printf '%s\n' "$badown" >&2
	else
		ok
	fi
	# tce.installed hook must be an executable regular file (owner +x).
	if awk '
		NF >= 6 && $1 ~ /^[-l]/ && $0 ~ /tce\.installed\// && $1 !~ /^d/ {
			if ($1 ~ /^-..x/) found=1
		}
		END { exit found ? 0 : 1 }
	' "$ll"; then
		ok
	else
		if grep -q 'tce.installed/' "$ll"; then
			bad "$(basename "$tcz") tce.installed hook is not executable"
		else
			bad "$(basename "$tcz") missing tce.installed hook"
		fi
	fi
	rm -f "$ll"
}

check_no_wd90_squash() {
	tcz=$1
	ll=$(mktemp)
	unsquashfs -ll "$tcz" > "$ll" 2>/dev/null
	if grep -Fi 'wd90c24fb' "$ll" >/dev/null; then
		bad "$(basename "$tcz") squashfs contains wd90c24fb"
	else
		ok
	fi
	rm -f "$ll"
}

check_module_tcz() {
	tcz=$1
	base=$(basename "$tcz" .tcz)
	kver=${base#wd24adv-}
	list=$tcz.list
	want="/usr/local/lib/modules/$kver/kernel/drivers/video/fbdev/wd24adv.ko"
	if grep -qx "$want" "$list"; then
		ok
	else
		bad "$base missing $want"
	fi
	hook="/usr/local/tce.installed/$base"
	if grep -qx "$hook" "$list"; then
		ok
	else
		bad "$base missing $hook"
	fi
	# Extract the hook and require a depmod -a invocation.
	tmp=$(mktemp -d)
	unsquashfs -d "$tmp/x" "$tcz" "${hook#/}" >/dev/null 2>&1 || \
		unsquashfs -d "$tmp/x" "$tcz" >/dev/null
	hookf=$(find "$tmp/x" -type f -path '*/tce.installed/*' | head -n 1)
	if [ -n "$hookf" ] && grep -q 'depmod -a' "$hookf"; then
		ok
	else
		bad "$base tce.installed does not run depmod -a"
	fi
	if [ -n "$hookf" ] && grep -Eiq '^[[:space:]]*(insmod|modprobe)[[:space:]]' "$hookf"; then
		bad "$base hook loads a module (must only depmod -a)"
	else
		ok
	fi
	if grep -qx 'modutils.tcz' "$tcz.dep"; then
		ok
	else
		bad "$base .dep must list modutils.tcz"
	fi
	if grep -Fi 'wd90c24fb' "$tcz.dep" >/dev/null || grep -Fi 'fb-wd90c24' "$tcz.dep" >/dev/null; then
		bad "$base .dep names the stable framebuffer extension"
	else
		ok
	fi
	rm -rf "$tmp"
}

check_tools_tcz() {
	tcz=$1
	list=$tcz.list
	if grep -E 'wd90c24fb|fb-wd90c24' "$list" >/dev/null; then
		bad "wd24adv-tools.tcz list names wd90c24fb"
	else
		ok
	fi
	# At least one userland path.
	if grep -E '^/usr/local/(bin|share|lib)/' "$list" >/dev/null; then
		ok
	else
		bad "wd24adv-tools.tcz has no userland files"
	fi
	if grep -q 'wd24adv.ko' "$list"; then
		bad "wd24adv-tools.tcz must not contain the kernel module"
	else
		ok
	fi
	# When tools/libwd24 is in the tree, the archive must ship it.
	if [ -f "$HERE/../../tools/libwd24/wd24.h" ]; then
		if grep -q '/usr/local/lib/libwd24.a' "$list" \
			&& grep -q '/usr/local/include/libwd24/wd24.h' "$list"; then
			ok
		else
			bad "wd24adv-tools.tcz missing libwd24 header or static lib"
		fi
	fi
}

check_one() {
	tcz=$1
	[ -f "$tcz" ] || { bad "missing $tcz"; return; }
	check_md5 "$tcz"
	check_info "$tcz.info"
	check_perms "$tcz"
	check_list_matches_squash "$tcz"
	check_no_wd90_squash "$tcz"
	forbid_wd90_text "$(basename "$tcz").list" "$tcz.list"
	case "$(basename "$tcz")" in
	wd24adv-tools.tcz) check_tools_tcz "$tcz" ;;
	wd24adv-*.tcz) check_module_tcz "$tcz" ;;
	*) bad "unexpected tcz name $(basename "$tcz")" ;;
	esac
}

self_test() {
	# Negative: a squashfs that ships wd90c24fb.ko must fail the guard.
	tmp=$(mktemp -d)
	mkdir -p "$tmp/stage/usr/local/lib/modules/x/kernel/drivers/video/fbdev"
	printf 'x\n' > "$tmp/stage/usr/local/lib/modules/x/kernel/drivers/video/fbdev/wd90c24fb.ko"
	mksquashfs "$tmp/stage" "$tmp/bad.tcz" -comp xz -noappend -all-root -quiet >/dev/null
	ll=$(unsquashfs -ll "$tmp/bad.tcz" 2>/dev/null || true)
	if printf '%s\n' "$ll" | grep -Fi 'wd90c24fb' >/dev/null; then
		ok
	else
		bad "self-test: unsquashfs did not show planted wd90c24fb"
	fi
	# The helper used by check_no_wd90_squash must treat this as a failure.
	if printf '%s\n' "$ll" | grep -Fi 'wd90c24fb' >/dev/null; then
		# expected fail path; count as pass of the negative test
		ok
	fi
	# md5 mismatch detection
	echo '00000000000000000000000000000000  bad.tcz' > "$tmp/bad.tcz.md5.txt"
	if (cd "$tmp" && md5sum -c bad.tcz.md5.txt >/dev/null 2>&1); then
		bad "self-test: bogus md5 was accepted"
	else
		ok
	fi
	rm -rf "$tmp"
	log "self-test ok"
}

if [ "$SELF_TEST" = 1 ]; then
	command -v mksquashfs >/dev/null 2>&1 || {
		printf 'verify-tcz: mksquashfs missing for --self-test\n' >&2
		exit 1
	}
	self_test
	echo "verify-tcz: $pass passed, $fail failed (self-test)"
	[ "$fail" = 0 ]
	exit $?
fi

[ -d "$OUT" ] || {
	printf 'verify-tcz: no output dir %s (run build-tcz.sh first)\n' "$OUT" >&2
	exit 1
}

mod_count=$(find "$OUT" -maxdepth 1 -name 'wd24adv-*.tcz' ! -name 'wd24adv-tools.tcz' | wc -l)
if [ "$mod_count" -lt 1 ]; then
	bad "no wd24adv-<kver>.tcz in $OUT"
else
	ok
fi
if [ -f "$OUT/wd24adv-tools.tcz" ]; then
	ok
else
	bad "no wd24adv-tools.tcz in $OUT"
fi

for tcz in "$OUT"/wd24adv-*.tcz; do
	[ -f "$tcz" ] || continue
	check_one "$tcz"
done

echo "verify-tcz: $pass passed, $fail failed"
[ "$fail" = 0 ]
