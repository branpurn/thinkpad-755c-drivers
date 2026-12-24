#!/bin/sh
# Boot the i486 guest on the patched WD90C24 device.
# CPU: -cpu 486 has no TSC. -icount shift=4 is 16 ns of virtual time
# per retired instruction (docs/validation-harness.md). RAM is 36 MB.
# -vga none: isapc would otherwise add isa-vga, which is not this chip.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../../.." && pwd)
BUILD=${WD24X_BUILD:-$ROOT/build/wd24-vm-rig}
QEMU=${WD24X_QEMU:-$BUILD/qemu-prefix/bin/qemu-system-i386}
DATADIR=${WD24X_QEMU_DATADIR:-}
KERNEL=${WD24X_VMLINUZ:-$BUILD/bzImage}
INITRD=${WD24X_INITRD:-$BUILD/initramfs.cpio.gz}
CAPTURE=${WD24X_CAPTURE:-$BUILD/capture}
APPEND=${WD24X_APPEND:-console=ttyS0,9600n8 earlyprintk=serial,ttyS0,9600 loglevel=7 rdinit=/init}
SERIAL_LOG=${WD24X_SERIAL:-$BUILD/serial.log}
mkdir -p "$CAPTURE"
if [ ! -x "$QEMU" ]; then
	echo "qemu-system-i386 is not built; run tools/wd24-vm-rig/qemu/build-qemu.sh" >&2
	exit 1
fi
if [ ! -f "$KERNEL" ] || [ ! -f "$INITRD" ]; then
	echo "kernel/initrd missing; run tools/wd24-vm-rig/build-vm.sh" >&2
	exit 1
fi
# Virtual clock tracks wall time so 3DA bit 3 is ~70.086 Hz (datasheet
# 15.8 + std_13h). Optional WD24X_ICOUNT=shift=N for a deterministic
# replay; it is off for the live baseline so sleep() in wd24_run is
# not millions of TCG instructions.
ICOUNT_ARGS=
if [ -n "${WD24X_ICOUNT:-}" ]; then
	ICOUNT_ARGS="-icount $WD24X_ICOUNT"
fi
L_ARGS=
if [ -n "$DATADIR" ]; then
	L_ARGS="-L $DATADIR"
fi
# -vga none: isapc would otherwise add isa-vga, which is not this chip.
# No -no-shutdown: guest poweroff must exit QEMU so the capture dir is complete.
MEM=${WD24X_MEM:-36}
IWAD_IMG=${WD24X_IWAD_IMG:-}
if [ -z "$IWAD_IMG" ] && [ -f "$BUILD/freedoom.img" ]; then
	IWAD_IMG=$BUILD/freedoom.img
fi
DRIVE_ARGS=
if [ -n "$IWAD_IMG" ] && [ -f "$IWAD_IMG" ]; then
	# isapc already creates isa-ide at 0x1f0/irq14. A second
	# -device isa-ide would conflict. QEMU 9.2 ide-hd refuses a
	# read-only block node ("Block node is read-only"); the guest
	# mounts -o ro instead. The IWAD stays off the RAM disk.
	DRIVE_ARGS="-drive file=$IWAD_IMG,format=raw,if=none,id=wad -device ide-hd,drive=wad,bus=ide.0"
fi
# shellcheck disable=SC2086
exec "$QEMU" -machine isapc -cpu 486 -m "$MEM" -accel tcg \
	$ICOUNT_ARGS $L_ARGS $DRIVE_ARGS \
	-vga none -device wd90c24,vgamem_mb=1,capture-dir="$CAPTURE",capture-max="${WD24X_CAPTURE_MAX:-2000}" \
	-kernel "$KERNEL" -initrd "$INITRD" \
	-append "$APPEND" \
	-serial "file:$SERIAL_LOG" -display none -no-reboot
