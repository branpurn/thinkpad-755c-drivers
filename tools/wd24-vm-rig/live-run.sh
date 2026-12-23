#!/bin/sh
# Boot the guest, classify captured fields, run analyzers, copy proof images.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
HERE=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
BUILD=${WD24X_BUILD:-$ROOT/build/wd24-vm-rig}
ART=${WD24X_ART:-/opt/cursor/artifacts}
CAPTURE=${WD24X_CAPTURE:-$BUILD/capture}
SERIAL_LOG=${WD24X_SERIAL:-$BUILD/serial.log}
TIMEOUT_S=${WD24X_TIMEOUT:-420}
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

json_get() {
	python3 -c "import json,sys; p=json.load(open(sys.argv[1])); v=p.get(sys.argv[2]) or ''; print(v)" "$1" "$2"
}

first=$(json_get "$CAPTURE/classify.json" first_13h)
sample=$(json_get "$CAPTURE/classify.json" sample_13h)
last=$(json_get "$CAPTURE/classify.json" last_text)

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
	python3 "$HERE/analyze/plot_summary.py" "$CAPTURE" \
		"$ART/wd24-vm-rig-summary.ppm" \
		"$CAPTURE/$first" "$samp" "$after" || true
	cp -f "$CAPTURE/$first" "$ART/wd24-first-13h.ppm"
	cp -f "$samp" "$ART/wd24-sample-doom.ppm"
	cp -f "$after" "$ART/wd24-console-after-rmmod.ppm"
fi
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
