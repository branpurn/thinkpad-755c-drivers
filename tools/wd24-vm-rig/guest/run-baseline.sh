#!/bin/sh
# Live device checks on the QEMU WD90C24 model. The insmod line is the
# 13h session from docs/WD24ADV-INSTALL.txt. Keep going so QEMU still exits.
set -u
export PATH=/bin:/sbin:/usr/bin:/usr/sbin:/wd24:$PATH
echo WD24-BASELINE-START
dmesg -c >/dev/null 2>&1
if [ -x /wd24/poll3da ]; then
	echo WD24-POLL-TEXT
	/wd24/poll3da 4 || true
fi

LOAD=/wd24/loadmod
if [ ! -x "$LOAD" ]; then
	LOAD=insmod
fi
echo WD24-DRYRUN
"$LOAD" /wd24/wd24adv.ko
echo WD24-DRYRUN-RC=$?
dmesg | grep wd24adv || true
rmmod wd24adv 2>/dev/null || true

echo WD24-LIVE
# docs/WD24ADV-INSTALL.txt
"$LOAD" /wd24/wd24adv.ko dryrun=0 live=1 mode=320x200-8 trial=180 s6d=1 \
	s6d_fbcon=1 s6d_bind=0 present_mode=13h
echo WD24-LIVE-RC=$?
dmesg | grep wd24adv || true
if [ -d /proc/wd24adv ]; then
	echo WD24-PROC
	ls /proc/wd24adv || true
	for f in /proc/wd24adv/*; do
		echo "--- $f ---"
		cat "$f" 2>/dev/null || true
	done
fi
if [ -e /proc/fb ]; then
	echo WD24-PROC-FB
	cat /proc/fb
fi
if [ -x /wd24/poll3da ]; then
	echo WD24-POLL-13H
	/wd24/poll3da 4 || true
fi

echo WD24-DEVICE
if [ -x /wd24/wd24_run ]; then
	/wd24/wd24_run --device
	echo WD24-DEVICE-RC=$?
else
	echo WD24-DEVICE-SKIP no-binary
fi

DOOM=
for b in /wd24/wd24x-doom /wd24/wd24x-doom.s; do
	if [ -x "$b" ]; then
		DOOM=$b
		break
	fi
done
WAD=
for w in /wd24/freedoom1.wad /wd24/freedoom.wad; do
	if [ -f "$w" ]; then
		WAD=$w
		break
	fi
done

run_doom() {
	flip=$1
	echo WD24-DOOM-FLIP=$flip
	if [ -z "$DOOM" ] || [ -z "$WAD" ]; then
		echo WD24-DOOM-SKIP no-binary-or-wad
		return 0
	fi
	# Cap frames so TCG finishes. Flip 1 then 0 settles whether
	# see-through sprites exist off-hardware (docs/vm-rig.md).
	WD24X_DOOM_FLIP=$flip \
	WD24X_DOOM_PRESENT=13h \
	WD24X_DOOM_FB=aperture \
	WD24X_DOOM_IWAD=$WAD \
	WD24X_DOOM_FRAMES="${WD24X_DOOM_FRAMES:-8}" \
		"$DOOM" -iwad "$WAD" -timedemo demo1 -nosound -nogui \
		|| echo WD24-DOOM-RC=$?
}

run_sprite() {
	flip=$1
	echo WD24-SPRITE-FLIP=$flip
	if [ ! -x /wd24/sprite_fixture ]; then
		echo WD24-SPRITE-SKIP no-binary
		return 0
	fi
	/wd24/sprite_fixture "$flip" "${WD24X_SPRITE_FRAMES:-8}" \
		|| echo WD24-SPRITE-RC=$?
	if [ -x /wd24/poll3da ]; then
		/wd24/poll3da 4 || true
	fi
}

# 36 MB guest: Freedoom 28 MiB is omitted from initramfs. The sprite
# fixture uses the same mmap/flip ioctl. Doom runs only if an IWAD is
# present.
run_sprite 1
run_sprite 0
run_doom 1
run_doom 0

echo WD24-RMMOD
if [ -e /sys/class/vtconsole/vtcon1/bind ]; then
	echo 0 > /sys/class/vtconsole/vtcon1/bind
fi
rmmod wd24adv
echo WD24-RMMOD-RC=$?
echo WD24-CONSOLE-AFTER
dmesg | grep wd24adv || true
if [ -x /wd24/poll3da ]; then
	/wd24/poll3da 8 || true
fi
sleep 1
echo WD24-BASELINE-END
poweroff -f 2>/dev/null || reboot -f
