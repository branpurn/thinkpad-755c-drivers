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

dump_s6d() {
	tag=$1
	if [ -d /proc/wd24adv ]; then
		echo "WD24-PROC-$tag"
		ls /proc/wd24adv || true
		for f in /proc/wd24adv/*; do
			echo "--- $f ---"
			cat "$f" 2>/dev/null || true
		done
	fi
}

# Tiny Core layout on the ISA IDE disk: squashfs .tcz files plus the
# extracted /usr/local tree. Bind it so insmod uses the documented path.
if [ ! -d /mnt/wad ]; then
	mkdir -p /mnt/wad
fi
mkdir -p /usr/local
echo WD24-WAD-WAIT
echo WD24-PROC-PARTITIONS
cat /proc/partitions 2>/dev/null || true
echo WD24-DEV-DISK
ls /dev/sda /dev/sda1 /dev/hda /dev/hda1 2>/dev/null || true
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
if [ -d /mnt/wad/usr/local ]; then
	if mount -o bind /mnt/wad/usr/local /usr/local; then
		echo WD24-TCZ-BIND /usr/local
		export PATH=/usr/local/bin:$PATH
	else
		echo WD24-TCZ-BIND-FAIL
	fi
fi
if [ -d /mnt/wad/tcz ]; then
	echo WD24-TCZ-DIR
	ls -l /mnt/wad/tcz || true
	if [ -f /mnt/wad/tcz/wd24adv-6.18.57.tcz.list ]; then
		echo WD24-TCZ-LIST
		cat /mnt/wad/tcz/wd24adv-6.18.57.tcz.list
	fi
fi
KVER=$(cat /proc/sys/kernel/osrelease 2>/dev/null || echo unknown)
echo WD24-KVER $KVER
KO_TCZ=/usr/local/lib/modules/$KVER/kernel/drivers/video/fbdev/wd24adv.ko
if [ ! -f "$KO_TCZ" ]; then
	KO_TCZ=/mnt/wad/usr/local/lib/modules/$KVER/kernel/drivers/video/fbdev/wd24adv.ko
fi
if [ -f "$KO_TCZ" ]; then
	KO=$KO_TCZ
	echo WD24-TCZ-KO $KO
else
	KO=/wd24/wd24adv.ko
	echo WD24-TCZ-KO-MISSING using $KO
fi
if [ -x /usr/local/bin/wd24-partial ]; then
	echo WD24-TCZ-TOOLS /usr/local/bin
	ls /usr/local/bin || true
fi

echo WD24-DRYRUN
"$LOAD" "$KO"
echo WD24-DRYRUN-RC=$?
dmesg | grep wd24adv || true
rmmod wd24adv 2>/dev/null || true

echo WD24-LIVE-640
# Desktop P0: trial=0, s6d_bind=0. d4aec57 accepts trial=0 on the
# live load path. Fallback stays only so a leftover refuse cannot
# abort the rest of the proof. insmod is from the Tiny Core path.
"$LOAD" "$KO" dryrun=0 live=1 mode=640x480-8 trial=0 s6d=1 \
	s6d_fbcon=1 s6d_bind=0
rc640=$?
echo WD24-LIVE-640-RC=$rc640
if [ "$rc640" != "0" ]; then
	echo WD24-TRIAL0-REFUSED
	dmesg | grep -E 'trial|wd24adv' || true
	"$LOAD" "$KO" dryrun=0 live=1 mode=640x480-8 trial=600 s6d=1 \
		s6d_fbcon=1 s6d_bind=0
	echo WD24-LIVE-640-FALLBACK-RC=$?
fi
dmesg | grep wd24adv || true
dump_s6d 640
if [ -e /proc/fb ]; then
	echo WD24-PROC-FB
	cat /proc/fb
fi
if [ -x /wd24/desktop_stress ]; then
	echo WD24-DESKTOP-STRESS
	/wd24/desktop_stress stress || echo WD24-STRESS-RC=$?
fi
if [ -x /wd24/desktop_scan ]; then
	echo WD24-DESKTOP-SCAN
	/wd24/desktop_scan || echo WD24-DESKTOP-RC=$?
fi
if [ -x /wd24/desktop_stress ]; then
	echo WD24-MODE-PROBE
	/wd24/desktop_stress probe || echo WD24-MODE-PROBE-RC=$?
fi
dump_s6d STRESS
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
"$LOAD" "$KO" dryrun=0 live=1 mode=320x200-8 trial=180 s6d=1 \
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
for b in /usr/local/bin/wd24x-doom /wd24/wd24x-doom /wd24/wd24x-doom.s; do
	if [ -x "$b" ]; then
		DOOM=$b
		break
	fi
done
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
	# DEMO1 is a Freedoom IWAD lump (v1.9, E1M6). -timedemo runs as
	# fast as TCG will go; WD24X_DOOM_FRAMES caps the capture.
	# D_AddFile prints "couldn't open demo1.lmp" then falls back to
	# the lump name — that line is not a failure.
	WD24X_DOOM_FLIP=$flip \
	WD24X_DOOM_PRESENT=13h \
	WD24X_DOOM_FB=aperture \
	WD24X_DOOM_PALETTE=put \
	WD24X_DOOM_IWAD=$WAD \
	WD24X_DOOM_FRAMESTATS=1 \
	WD24X_DOOM_FRAMES="${WD24X_DOOM_FRAMES:-220}" \
		"$DOOM" -iwad "$WAD" -timedemo demo1 -nosound -nogui \
		&& echo WD24-DOOM-OK flip=$flip \
		|| echo WD24-DOOM-RC=$?
	dump_s6d DOOM
}

run_sprite 1
run_sprite 0
# 3-page flip + PAGE_AGE is the live Freedoom proof. FLIP=0 would
# reload the 28 MiB IWAD a second time on TCG.
run_doom 1

echo WD24-RMMOD-13H
if [ -e /sys/class/vtconsole/vtcon1/bind ]; then
	echo 0 > /sys/class/vtconsole/vtcon1/bind
fi
rmmod wd24adv
echo WD24-RMMOD-13H-RC=$?

echo WD24-LIVE-640-AFTER
"$LOAD" "$KO" dryrun=0 live=1 mode=640x480-8 trial=0 s6d=1 \
	s6d_fbcon=1 s6d_bind=0
echo WD24-LIVE-640-AFTER-RC=$?
if [ -x /wd24/desktop_stress ]; then
	echo WD24-DESKTOP-AFTER-DOOM
	/wd24/desktop_stress repaint || echo WD24-AFTER-RC=$?
fi
dump_s6d AFTER
# FBIOBLANK while /dev/fb0 is still healthy. wd24_fbtest --vt then
# leaves the next open at -EIO (wd24s6b_begin); that is a driver
# follow-up, not something this script papers over.
if [ -x /wd24/desktop_stress ]; then
	echo WD24-PM-BLANK
	/wd24/desktop_stress pm || echo WD24-PM-RC=$?
	echo WD24-DESKTOP-AFTER-PM
	/wd24/desktop_stress repaint || echo WD24-AFTER-PM-RC=$?
fi
dump_s6d PM
if [ -x /wd24/wd24_fbtest ]; then
	echo WD24-FBTEST
	if [ ! -e /dev/tty0 ]; then
		/bin/busybox mknod /dev/tty0 c 4 0 2>/dev/null || true
	fi
	/wd24/wd24_fbtest --device /dev/fb0 --cmap --vt /dev/tty0 \
		|| echo WD24-FBTEST-RC=$?
	echo WD24-FBTEST-REOPEN
	/wd24/desktop_stress repaint || echo WD24-FBTEST-REOPEN-RC=$?
fi
if [ -x /wd24/poll3da ]; then
	/wd24/poll3da 4 || true
fi
echo WD24-SHOT-AFTER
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
