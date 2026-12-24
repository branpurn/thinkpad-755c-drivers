#!/bin/sh
# Build QEMU 9.2.4 with the WD90C24 ISA device. Does not modify the
# kernel driver tree. Pins and hashes are in pins.env.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../../.." && pwd)
HERE=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
# shellcheck disable=SC1091
. "$HERE/pins.env"
DL=${WD24X_DL:-$ROOT/dl}
BUILD=${WD24X_BUILD:-$ROOT/build/wd24-vm-rig}
PREFIX=${WD24X_QEMU_PREFIX:-$BUILD/qemu-prefix}
JOBS=${JOBS:-$(nproc 2>/dev/null || echo 2)}
mkdir -p "$DL" "$BUILD"
tb=$DL/qemu-$QEMU_VER.tar.xz
if [ ! -f "$tb" ]; then
	curl -fL --retry 3 -o "$tb.part" "$QEMU_URL"
	mv "$tb.part" "$tb"
fi
echo "$QEMU_SHA256  $tb" | sha256sum -c --quiet -
src=$BUILD/qemu-$QEMU_VER
if [ ! -f "$src/meson.build" ]; then
	tar -C "$BUILD" -xf "$tb"
fi
cp -f "$HERE/wd90c24.c" "$HERE/wd90c24-model.c" "$HERE/wd90c24-model.h" \
	"$src/hw/display/"
if ! grep -q wd90c24.c "$src/hw/display/meson.build"; then
	if ! patch -d "$src" -p1 < "$HERE/meson-wd90c24.diff"; then
		# Fallback if meson.build drifted inside 9.2.x
		awk '{
			print
			if ($0 ~ /files\('\''vga-isa.c'\''\)/ && !done) {
				print "system_ss.add(when: '\''CONFIG_VGA_ISA'\'', if_true: files('\''wd90c24.c'\'', '\''wd90c24-model.c'\''))"
				done=1
			}
		}' "$src/hw/display/meson.build" > "$src/hw/display/meson.build.new"
		mv "$src/hw/display/meson.build.new" "$src/hw/display/meson.build"
	fi
fi
if [ ! -f "$src/build/build.ninja" ]; then
	cd "$src"
	./configure --target-list=i386-softmmu --prefix="$PREFIX" \
		--disable-docs --disable-gtk --disable-sdl --disable-vnc \
		--disable-spice --disable-guest-agent --disable-werror \
		--disable-xen --disable-kvm --enable-tcg \
		--audio-drv-list=
fi
ninja -C "$src/build" -j"$JOBS" qemu-system-i386
ninja -C "$src/build" install
echo "$PREFIX/bin/qemu-system-i386"
