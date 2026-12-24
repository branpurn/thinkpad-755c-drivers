#!/bin/sh
# Busybox init for the WD90C24 QEMU rig. Serial only.
/bin/busybox mkdir -p /proc /sys /dev /tmp /wd24 /mnt /mnt/wad
/bin/busybox mount -t proc proc /proc
/bin/busybox mount -t sysfs sysfs /sys
/bin/busybox mount -t devtmpfs devtmpfs /dev 2>/dev/null
if [ ! -e /dev/ttyS0 ]; then
	/bin/busybox mknod /dev/ttyS0 c 4 64 2>/dev/null
fi
if [ ! -e /dev/console ]; then
	/bin/busybox mknod /dev/console c 5 1 2>/dev/null
fi
if [ ! -e /dev/port ]; then
	/bin/busybox mknod /dev/port c 1 4 2>/dev/null
fi
if [ -e /dev/ttyS0 ]; then
	exec </dev/ttyS0 >/dev/ttyS0 2>&1
fi
export PATH=/bin:/sbin:/usr/bin:/usr/sbin:/wd24
export PS1='# '
echo WD24-VM-UP
if [ -x /wd24/run-baseline.sh ]; then
	/bin/busybox sh /wd24/run-baseline.sh
	echo WD24-BASELINE-DONE
fi
/bin/busybox poweroff -f
exec /bin/busybox sh
