#!/bin/sh
# Live device checks on the QEMU WD90C24 model. Keep going so QEMU still exits.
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

echo WD24-LIVE-640
# Desktop P0: trial=0, s6d_bind=0. d4aec57 accepts trial=0 on the
# live load path. Fallback stays only so a leftover refuse cannot
# abort the rest of the proof.
"$LOAD" /wd24/wd24adv.ko dryrun=0 live=1 mode=640x480-8 trial=0 s6d=1 \
	s6d_fbcon=1 s6d_bind=0
rc640=$?
echo WD24-LIVE-640-RC=$rc640
if [ "$rc640" != "0" ]; then
	echo WD24-TRIAL0-REFUSED
	dmesg | grep -E 'trial|wd24adv' || true
	"$LOAD" /wd24/wd24adv.ko dryrun=0 live=1 mode=640x480-8 trial=600 s6d=1 \
		s6d_fbcon=1 s6d_bind=0
	echo WD24-LIVE-640-FALLBACK-RC=$?
fi
dmesg | grep wd24adv || true
if [ -d /proc/wd24adv ]; then
	echo WD24-PROC-640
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
if [ -x /wd24/desktop_scan ]; then
	echo WD24-DESKTOP-SCAN
	/wd24/desktop_scan || echo WD24-DESKTOP-RC=$?
fi
if [ -x /wd24/wd24_fbtest ]; then
	echo WD24-FBTEST
	# Live backend is --device (this binary has no --live flag).
	/wd24/wd24_fbtest --device /dev/fb0 --cmap || echo WD24-FBTEST-RC=$?
fi
if [ -x /wd24/poll3da ]; then
	echo WD24-POLL-640
	/wd24/poll3da 8 || true
fi
echo WD24-SHOT-640
echo WD24-RMMOD-640
rmmod wd24adv
echo WD24-RMMOD-640-RC=$?
dmesg | grep wd24adv || true

echo WD24-LIVE-13H
"$LOAD" /wd24/wd24adv.ko dryrun=0 live=1 mode=320x200-8 trial=180 s6d=1 \
	s6d_fbcon=1 s6d_bind=0 present_mode=13h
echo WD24-LIVE-13H-RC=$?
dmesg | grep wd24adv || true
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

echo WD24-PARTIAL-FAKE-2
WD24_PARTIAL_FAKE=1 WD24_PARTIAL_PAGES=2 /wd24/wd24-partial \
	|| echo WD24-PARTIAL-FAKE-2-RC=$?
echo WD24-PARTIAL-FAKE-3
WD24_PARTIAL_FAKE=1 WD24_PARTIAL_PAGES=3 /wd24/wd24-partial \
	|| echo WD24-PARTIAL-FAKE-3-RC=$?
echo WD24-PARTIAL-DEVICE
if [ -x /wd24/wd24-partial ]; then
	/wd24/wd24-partial || echo WD24-PARTIAL-DEVICE-RC=$?
fi
if [ -x /wd24/poll3da ]; then
	echo WD24-POLL-PARTIAL
	/wd24/poll3da 8 || true
fi
echo WD24-SHOT-PARTIAL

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

DOOM=
for b in /wd24/wd24x-doom /wd24/wd24x-doom.s; do
	if [ -x "$b" ]; then
		DOOM=$b
		break
	fi
done
# Read-only ISA IDE (isapc 0x1f0). The WAD stays on the disk so the
# RAM disk does not hold 28 MiB. doomgeneric still mallocs it.
if [ ! -d /mnt/wad ]; then
	mkdir -p /mnt/wad
fi
echo WD24-WAD-WAIT
echo WD24-PROC-PARTITIONS
cat /proc/partitions 2>/dev/null || true
echo WD24-DEV-DISK
ls /dev/sda /dev/sda1 /dev/hda /dev/hda1 2>/dev/null || true
# Busybox ash here has no $((arith)). Disk is already probed.
mounted=
for d in /dev/sda1 /dev/sda /dev/hda1 /dev/hda /dev/hdb1 /dev/hdb; do
	if [ -e "$d" ]; then
		echo WD24-WAD-DISK $d
		if mount -t ext2 -o ro "$d" /mnt/wad 2>/dev/null || \
			mount -o ro "$d" /mnt/wad 2>/dev/null; then
			echo WD24-WAD-MOUNT $d
			mounted=1
			break
		fi
		echo WD24-WAD-MOUNT-FAIL $d
	fi
done
if [ -z "$mounted" ]; then
	sleep 1
	if [ -e /dev/sda ] && mount -t ext2 -o ro /dev/sda /mnt/wad; then
		echo WD24-WAD-MOUNT /dev/sda
		mounted=1
	fi
fi
WAD=
for w in /mnt/wad/wad/freedoom1.wad /mnt/wad/freedoom1.wad \
	/mnt/wad/freedoom.wad /wd24/freedoom1.wad /wd24/freedoom.wad; do
	if [ -f "$w" ]; then
		WAD=$w
		break
	fi
done
if [ -n "$WAD" ]; then
	echo WD24-WAD $WAD
else
	echo WD24-WAD-MISSING
	ls /mnt/wad 2>/dev/null || true
fi

run_doom() {
	flip=$1
	echo WD24-DOOM-FLIP=$flip
	if [ -z "$DOOM" ] || [ -z "$WAD" ]; then
		echo WD24-DOOM-SKIP no-binary-or-wad
		return 0
	fi
	WD24X_DOOM_FLIP=$flip \
	WD24X_DOOM_PRESENT=13h \
	WD24X_DOOM_FB=aperture \
	WD24X_DOOM_PALETTE=put \
	WD24X_DOOM_IWAD=$WAD \
	WD24X_DOOM_FRAMESTATS=1 \
	WD24X_DOOM_FRAMES="${WD24X_DOOM_FRAMES:-48}" \
		"$DOOM" -iwad "$WAD" -skill 3 -warp 1 1 -nosound -nogui \
		&& echo WD24-DOOM-OK flip=$flip \
		|| echo WD24-DOOM-RC=$?
	if [ -d /proc/wd24adv ]; then
		echo WD24-PROC-DOOM
		for f in /proc/wd24adv/*; do
			echo "--- $f ---"
			cat "$f" 2>/dev/null || true
		done
	fi
}

run_sprite 1
run_sprite 0
# 3-page flip + PAGE_AGE is the live Freedoom proof. FLIP=0 would
# reload the 28 MiB IWAD a second time on TCG.
run_doom 1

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
