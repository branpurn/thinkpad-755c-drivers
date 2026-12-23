#!/usr/bin/env python3
"""Clean Mode 13h first field, and text console after rmmod.

First field: playfield must be one colour (no font snow). After rmmod:
the image must not be a 320x200 doubled game frame; a text console is
mostly a repeating 8x16 (or 9x16) cell grid.
"""
import argparse
import json
import sys
from pathlib import Path

from classify_fields import classify
from ppmutil import PLAY_Y0, PLAY_Y1, PANEL_W, load_ppm, pixel


def unique_colors(raw, w, y0, y1, cap=8):
    seen = set()
    for y in range(y0, y1, 2):
        for x in range(w):
            seen.add(pixel(raw, w, x, y))
            if len(seen) > cap:
                return seen
    return seen


def cell_period_score(raw, w, h, period):
    """How often row y equals row y+period in the first 160 rows."""
    same = 0
    tot = 0
    lim = min(h - period, 160)
    for y in range(lim):
        a = raw[y * w * 3 : (y + 1) * w * 3]
        b = raw[(y + period) * w * 3 : (y + period + 1) * w * 3]
        tot += 1
        if a == b:
            same += 1
    return same / tot if tot else 0.0


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("first_field")
    ap.add_argument("after_rmmod")
    args = ap.parse_args()
    w, h, first = load_ppm(Path(args.first_field))
    colors = unique_colors(first, w, PLAY_Y0, PLAY_Y1, cap=16)
    first_kind = classify(first, w, h)
    first_ok = len(colors) == 1 and first_kind in ("13h-solid", "13h")
    wr, hr, after = load_ppm(Path(args.after_rmmod))
    period8 = cell_period_score(after, wr, hr, 16)
    period200 = cell_period_score(after, wr, hr, 2)
    after_kind = classify(after, wr, hr)
    # Text restore is not a leftover 13h frame. 8x16 cells repeat;
    # a leftover doubled 13h picture classifies as 13h / 13h-solid.
    after_ok = after_kind in ("text", "blank")
    report = {
        "first_field": str(args.first_field),
        "first_playfield_colors": len(colors),
        "first_kind": first_kind,
        "first_ok": first_ok,
        "after_rmmod": str(args.after_rmmod),
        "after_kind": after_kind,
        "period16": round(period8, 4),
        "period2": round(period200, 4),
        "after_ok": after_ok,
    }
    print(json.dumps(report, indent=2))
    Path("console_check.json").write_text(json.dumps(report, indent=2) + "\n")
    if Path(args.after_rmmod).parent.is_dir():
        (Path(args.after_rmmod).parent / "console_check.json").write_text(
            json.dumps(report, indent=2) + "\n"
        )
    if first_ok and after_ok:
        print("CONSOLE PASS")
        return 0
    print("CONSOLE FAIL")
    return 1


if __name__ == "__main__":
    sys.exit(main())
