#!/bin/sh
# Boot the guest, classify captured fields, run analyzers, copy proof images.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
HERE=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
BUILD=${WD24X_BUILD:-$ROOT/build/wd24-vm-rig}
ART=${WD24X_ART:-/opt/cursor/artifacts}
CAPTURE=${WD24X_CAPTURE:-$BUILD/capture}
SERIAL_LOG=${WD24X_SERIAL:-$BUILD/serial.log}
TIMEOUT_S=${WD24X_TIMEOUT:-1200}
# doomgeneric mallocs the 28 MiB IWAD; 36 MiB is not enough once the
# kernel, initramfs, and zone heap are in RAM. 64 MiB is the doom proof.
export WD24X_MEM=${WD24X_MEM:-64}
export WD24X_CAPTURE_MAX=${WD24X_CAPTURE_MAX:-2000}
export WD24X_BUILD WD24X_CAPTURE="$CAPTURE" WD24X_SERIAL="$SERIAL_LOG"
mkdir -p "$ART" "$CAPTURE"

sh "$HERE/qemu/run-qemu.sh" &
qpid=$!
i=0
while kill -0 "$qpid" 2>/dev/null; do
	i=$((i + 1))
	if grep -q WD24-BASELINE-END "$SERIAL_LOG" 2>/dev/null; then
		sleep 2
		kill "$qpid" 2>/dev/null || true
		sleep 1
		kill -9 "$qpid" 2>/dev/null || true
		break
	fi
	if [ "$i" -gt "$TIMEOUT_S" ]; then
		echo "WD24-LIVE-TIMEOUT ${TIMEOUT_S}s" | tee -a "$SERIAL_LOG"
		kill "$qpid" 2>/dev/null || true
		sleep 2
		kill -9 "$qpid" 2>/dev/null || true
		break
	fi
	sleep 1
done
wait "$qpid" || true

python3 "$HERE/analyze/classify_fields.py" "$CAPTURE" | tee "$BUILD/classify.txt"
python3 "$HERE/analyze/sprite_check.py" "$CAPTURE" | tee "$BUILD/sprite_check.txt"
python3 "$HERE/analyze/pick_milestones.py" "$CAPTURE" "$ART" \
	> "$BUILD/milestones.txt"
pick_rc=$?
cat "$BUILD/milestones.txt"
if [ "$pick_rc" -ne 0 ]; then
	echo "DOOM-HUD FAIL: pick_milestones rc=$pick_rc"
	exit "$pick_rc"
fi
set +e
python3 "$HERE/analyze/doom_demo_audit.py" "$CAPTURE" "$ART" \
	> "$BUILD/doom_demo_audit.txt"
audit_rc=$?
set -e
cat "$BUILD/doom_demo_audit.txt"
if [ "$audit_rc" -ne 0 ]; then
	echo "DOOM-DEMO FAIL: doom_demo_audit rc=$audit_rc"
	exit "$audit_rc"
fi

json_get() {
	python3 -c "import json,sys; p=json.load(open(sys.argv[1])); v=p.get(sys.argv[2]) or ''; print(v)" "$1" "$2"
}

first=$(json_get "$CAPTURE/classify.json" first_13h)
sample=$(json_get "$CAPTURE/classify.json" sample_13h)
last=$(json_get "$CAPTURE/classify.json" last_text)
desk=$(json_get "$ART/milestones.json" desktop)
desk_after=$(json_get "$ART/milestones.json" desktop_after)
desk_vt=$(json_get "$ART/milestones.json" desktop_after_vt)
part=$(json_get "$ART/milestones.json" partial)
spr=$(json_get "$ART/milestones.json" sprite)
doom=$(json_get "$ART/milestones.json" doom)

REF=$BUILD/ref
mkdir -p "$REF"
sh "$HERE/host/dump-ref.sh" "$REF"

if [ -n "$first" ] && [ -f "$CAPTURE/$first" ]; then
	after=$CAPTURE/$first
	if [ -n "$last" ] && [ -f "$CAPTURE/$last" ]; then
		after=$CAPTURE/$last
	fi
	samp=$CAPTURE/$first
	if [ -n "$sample" ] && [ -f "$CAPTURE/$sample" ]; then
		samp=$CAPTURE/$sample
	fi
	python3 "$HERE/analyze/console_check.py" "$CAPTURE/$first" "$after" \
		| tee "$BUILD/console_check.txt" || true
	# Synthetic refs are the three colour cards only. Sprite/Doom
	# fields are compared by sprite_check, not this table.
	python3 "$HERE/analyze/ref_check.py" "$CAPTURE" "$REF" --every 1 --allow-diff \
		| tee "$BUILD/ref_check.txt" || true
	mont1=$CAPTURE/$first
	mont2=$samp
	mont3=$after
	if [ -n "$desk" ] && [ -f "$CAPTURE/$desk" ]; then
		mont1=$CAPTURE/$desk
	fi
	if [ -n "$part" ] && [ -f "$CAPTURE/$part" ]; then
		mont2=$CAPTURE/$part
	fi
	if [ -n "$spr" ] && [ -f "$CAPTURE/$spr" ]; then
		mont3=$CAPTURE/$spr
	fi
	if [ -n "$doom" ] && [ -f "$CAPTURE/$doom" ]; then
		mont3=$CAPTURE/$doom
	fi
	python3 "$HERE/analyze/plot_summary.py" "$CAPTURE" \
		"$ART/wd24-live-summary.ppm" \
		"$mont1" "$mont2" "$mont3" || true
	cp -f "$CAPTURE/$first" "$ART/wd24-first-13h.ppm"
	cp -f "$samp" "$ART/wd24-sample-doom.ppm"
	cp -f "$after" "$ART/wd24-console-after-rmmod.ppm"
	if [ -n "$last" ] && [ -f "$CAPTURE/$last" ]; then
		cp -f "$CAPTURE/$last" "$ART/wd24-live-console-after.ppm"
	fi
	if [ -n "$desk_after" ] && [ -f "$CAPTURE/$desk_after" ]; then
		cp -f "$CAPTURE/$desk_after" "$ART/wd24-live-desktop-after-doom.ppm"
	fi
	if [ -n "$desk_vt" ] && [ -f "$CAPTURE/$desk_vt" ]; then
		cp -f "$CAPTURE/$desk_vt" "$ART/wd24-live-desktop-after-vt.ppm"
	fi
	cp -f "$ART/wd24-live-summary.ppm" "$ART/wd24-vm-rig-summary.ppm" 2>/dev/null || true
fi
python3 -c "
from pathlib import Path
import sys
sys.path.insert(0, '$HERE/analyze')
from ppmutil import load_ppm, write_png
art = Path('$ART')
for p in art.glob('*.ppm'):
    try:
        w,h,raw = load_ppm(p)
        write_png(p.with_suffix('.png'), w, h, raw)
    except Exception as e:
        print('png skip', p, e)
" || true
cp -f "$CAPTURE"/sprite_check.json "$ART/" 2>/dev/null || true
cp -f "$CAPTURE"/classify.json "$ART/" 2>/dev/null || true
cp -f "$CAPTURE"/console_check.json "$ART/" 2>/dev/null || true
cp -f "$CAPTURE"/ref_check.json "$ART/" 2>/dev/null || true
if [ -f "$SERIAL_LOG" ]; then
	# Drop compiler-user and host tokens from the kernel banner.
	sed -e 's/([^)]*@[^)]*)/(builder@wd24vm)/g' "$SERIAL_LOG" \
		> "$ART/wd24-serial.log"
fi
echo "live-run complete; artifacts in $ART"
