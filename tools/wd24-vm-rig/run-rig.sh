#!/bin/sh
# Host-side: unit tests, synthetic fields, optional QEMU boot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
HERE=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
BUILD=${WD24X_BUILD:-$ROOT/build/wd24-vm-rig}
ART=${WD24X_ART:-/opt/cursor/artifacts}
mkdir -p "$BUILD" "$ART" "$BUILD/ref" "$BUILD/soft-fields"

cc -O2 -std=gnu11 -o "$BUILD/test_model" \
	"$HERE/qemu/test_model.c" "$HERE/qemu/wd90c24-model.c"
"$BUILD/test_model"

python3 "$HERE/analyze/test_analyze.py"

sh "$HERE/host/dump-ref.sh" "$BUILD/ref"
cc -O2 -std=gnu11 -I"$HERE/qemu" -o "$BUILD/emit_fields" \
	"$HERE/host/emit_fields.c" "$HERE/qemu/wd90c24-model.c"
"$BUILD/emit_fields" "$BUILD/soft-fields"

python3 "$HERE/analyze/ref_check.py" "$BUILD/soft-fields" "$BUILD/ref"
python3 "$HERE/analyze/sprite_check.py" "$BUILD/soft-fields"
python3 "$HERE/analyze/console_check.py" \
	"$BUILD/soft-fields/f00000.ppm" "$BUILD/soft-fields/f00000.ppm" || true
python3 "$HERE/analyze/classify_fields.py" "$BUILD/soft-fields"
python3 "$HERE/analyze/plot_summary.py" "$BUILD/soft-fields" \
	"$ART/wd24-host-summary.ppm"

cp -f "$BUILD/soft-fields"/f0000*.ppm "$ART/" 2>/dev/null || true
cp -f "$BUILD/soft-fields"/sprite_check.json "$ART/wd24-host-sprite_check.json" 2>/dev/null || true
echo "rig host tests done"

if [ "${WD24X_LIVE:-0}" = "1" ]; then
	sh "$HERE/live-run.sh"
fi
