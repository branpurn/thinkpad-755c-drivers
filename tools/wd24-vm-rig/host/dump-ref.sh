#!/bin/sh
# Synthetic 640x480 reference fields matching the wd24_run colour cards:
# solid colour, 2x pixel double, 40-line letterbox. No copyrighted WAD.
set -eu
OUT=${1:-.}
mkdir -p "$OUT"
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
python3 - "$OUT" "$ROOT/analyze" <<'PY'
import sys
from pathlib import Path
sys.path.insert(0, sys.argv[2])
from ppmutil import PANEL_H, PANEL_W, LETTER_Y, blit, solid, write_ppm

out = Path(sys.argv[1])
cards = [
    (0, (255, 0, 0)),
    (1, (0, 255, 0)),
    (2, (0, 0, 255)),
]
for n, rgb in cards:
    buf = bytearray(solid(PANEL_W, PANEL_H, (0, 0, 0)))
    blit(buf, PANEL_W, 0, LETTER_Y, PANEL_W, 400, rgb)
    write_ppm(out / f"f{n:05d}.ppm", PANEL_W, PANEL_H, bytes(buf))
print(f"wrote 3 synthetic refs in {out}")
PY
