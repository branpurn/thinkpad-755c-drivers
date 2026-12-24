#!/bin/sh
# Stage Tiny Core-shaped squashfs extensions from the live vm-rig .ko.
# Production scripts/wd24adv-tcz.sh pins vermagic 6.18.57-tc755x; this
# copy uses the ko that was just built against 6.18.57-wd24vm so the
# guest can insmod from the documented /usr/local/lib/modules path.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../../.." && pwd)
HERE=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
BUILD=${WD24X_BUILD:-$ROOT/build/wd24-vm-rig}
KO=${WD24X_KO:-$BUILD/wd24adv.ko}
OUT=${WD24X_TCZ_OUT:-$BUILD/tcz}
if [ ! -f "$KO" ]; then
	echo "pack-tcz: missing $KO" >&2
	exit 1
fi
vermagic_of() {
	if command -v modinfo >/dev/null 2>&1; then
		modinfo -F vermagic "$1" | head -n 1
		return
	fi
	# Tiny images often lack kmod. The .modinfo section is a
	# NUL-separated blob; vermagic= is the guest release string.
	python3 - "$1" <<'PY'
import sys
from pathlib import Path
data = Path(sys.argv[1]).read_bytes()
key = b"vermagic="
i = data.find(key)
if i < 0:
    sys.exit(0)
j = data.find(b"\0", i)
print(data[i + len(key) : j].decode("ascii", "replace"))
PY
}
got=$(vermagic_of "$KO")
kver=${got%% *}
if [ -z "$kver" ]; then
	echo "pack-tcz: no vermagic" >&2
	exit 1
fi
echo "pack-tcz: vermagic $got"

stage=$OUT/stage-adv
tools=$OUT/stage-tools
rm -rf "$stage" "$tools" "$OUT"
mkdir -p "$stage" "$tools" "$OUT"

moddir=$stage/usr/local/lib/modules/$kver/kernel/drivers/video/fbdev
mkdir -p "$moddir" "$stage/usr/local/tce.installed"
cp -f "$KO" "$moddir/wd24adv.ko"
cat > "$stage/usr/local/tce.installed/wd24adv" << EOF
#!/bin/sh
insmod /usr/local/lib/modules/$kver/kernel/drivers/video/fbdev/wd24adv.ko dryrun=1
EOF
chmod 755 "$stage/usr/local/tce.installed/wd24adv"

mkdir -p "$tools/usr/local/bin" "$tools/usr/local/tce.installed"
for b in wd24-partial wd24x-doom wd24_fbtest desktop_scan desktop_stress \
	sprite_fixture; do
	if [ -x "$BUILD/$b" ]; then
		cp -f "$BUILD/$b" "$tools/usr/local/bin/$b"
	fi
done
cat > "$tools/usr/local/tce.installed/wd24adv-tools" << 'EOF'
#!/bin/sh
# Tools are already under /usr/local/bin after the extension mounts.
true
EOF
chmod 755 "$tools/usr/local/tce.installed/wd24adv-tools"

list_of() {
	( cd "$1" && find . ! -type d | sed 's|^\./|/|' | sort )
}

list_of "$stage" > "$OUT/wd24adv-6.18.57.tcz.list"
list_of "$tools" > "$OUT/wd24adv-tools.tcz.list"
{
	echo "Title:          wd24adv-6.18.57.tcz"
	echo "Description:    WD90C24 fbdev (vm-rig vermagic $kver)"
	echo "Version:        $kver"
	echo "Copying-policy: GPL v2"
} > "$OUT/wd24adv-6.18.57.tcz.info"
{
	echo "Title:          wd24adv-tools.tcz"
	echo "Description:    wd24-partial, wd24x-doom, wd24_fbtest"
	echo "Version:        $kver"
	echo "Copying-policy: GPL v2"
} > "$OUT/wd24adv-tools.tcz.info"

if ! command -v mksquashfs >/dev/null 2>&1; then
	echo "pack-tcz: mksquashfs missing; tree only" >&2
	exit 2
fi
mksquashfs "$stage" "$OUT/wd24adv-6.18.57.tcz" -comp xz -noappend -all-root \
	>/dev/null
mksquashfs "$tools" "$OUT/wd24adv-tools.tcz" -comp xz -noappend -all-root \
	>/dev/null
# Extracted trees go on the guest ext2 so insmod uses the TC path
# even without CONFIG_SQUASHFS in the tiny kernel.
mkdir -p "$OUT/extracted"
cp -a "$stage/." "$OUT/extracted/"
cp -a "$tools/." "$OUT/extracted/"
echo "pack-tcz: $(stat -c%s "$OUT/wd24adv-6.18.57.tcz") $(stat -c%s "$OUT/wd24adv-tools.tcz")"
# Confirm the documented ko path is inside both the list and the squashfs.
want=/usr/local/lib/modules/$kver/kernel/drivers/video/fbdev/wd24adv.ko
grep -qx "$want" "$OUT/wd24adv-6.18.57.tcz.list" || {
	echo "pack-tcz: list missing $want" >&2
	exit 1
}
if command -v unsquashfs >/dev/null 2>&1; then
	unsquashfs -l "$OUT/wd24adv-6.18.57.tcz" | grep -q "wd24adv.ko" || {
		echo "pack-tcz: squashfs missing ko" >&2
		exit 1
	}
fi
echo "WD24X-TCZ-VM done $want"
