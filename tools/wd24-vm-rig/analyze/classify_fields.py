#!/usr/bin/env python3
"""Classify captured 640x480 fields as text, mode 13h, or blank.

13h: 40-line letterbox and horizontal 2x doubling (AR10 bit 6).
Text: not doubled; used for the console-after-rmmod check.
"""
import json
import sys
from pathlib import Path

from ppmutil import LETTER_Y, PANEL_H, PANEL_W, load_ppm, pixel


def row_is_black(raw, w, y, slack=8):
    o = y * w * 3
    n = 0
    for x in range(0, w, 4):
        i = o + x * 3
        if raw[i] > slack or raw[i + 1] > slack or raw[i + 2] > slack:
            n += 1
            if n > 8:
                return False
    return True


def doubled_score(raw, w, y0, y1):
    same = 0
    tot = 0
    for y in range(y0, y1, 8):
        for x in range(0, w, 8):
            tot += 1
            if pixel(raw, w, x, y) == pixel(raw, w, x + 1, y):
                same += 1
    return same / tot if tot else 0.0


def unique_play(raw, w, y0, y1, cap=12):
    seen = set()
    for y in range(y0, y1, 4):
        for x in range(0, w, 4):
            seen.add(pixel(raw, w, x, y))
            if len(seen) > cap:
                return seen
    return seen


def classify(raw, w, h):
    if w != PANEL_W or h != PANEL_H:
        return "other"
    if row_is_black(raw, w, 0) and row_is_black(raw, w, LETTER_Y - 1):
        sc = doubled_score(raw, w, LETTER_Y, LETTER_Y + 160)
        colors = unique_play(raw, w, LETTER_Y, LETTER_Y + 160)
        nb = 0
        tot = 0
        for y in range(LETTER_Y, LETTER_Y + 160, 4):
            for x in range(0, w, 4):
                tot += 1
                r, g, b = pixel(raw, w, x, y)
                if r > 16 or g > 16 or b > 16:
                    nb += 1
        if nb * 20 < tot:
            # Almost black playfield: VGA text or blank, not a 13h card.
            return "text" if nb else "blank"
        if sc > 0.92:
            if len(colors) <= 1:
                return "13h-solid"
            return "13h"
        if sc < 0.7:
            return "text"
    # Packed-8 640x480 fills the panel (no 13h letterbox). Adjacent
    # pixels in a solid quadrant match, so doubled_score is high.
    # FBIOPUTCMAP may remap indices 1/2 away from saturated red/green.
    left = pixel(raw, w, 80, 80)
    right = pixel(raw, w, 480, 80)
    if not row_is_black(raw, w, 0, slack=16) and left != right:
        return "desktop"
    sc = doubled_score(raw, w, 16, 160)
    if sc < 0.75:
        return "text"
    colors = unique_play(raw, w, 0, h)
    if len(colors) <= 1 and row_is_black(raw, w, h // 2, slack=16):
        return "blank"
    return "other"


def main() -> int:
    cap = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    rows = []
    for p in sorted(cap.glob("f*.ppm")):
        w, h, raw = load_ppm(p)
        kind = classify(raw, w, h)
        rows.append({"file": p.name, "kind": kind})
        print(f"{p.name} {kind}")
    first_13h = next((r["file"] for r in rows if r["kind"] == "13h-solid"), None)
    if not first_13h:
        first_13h = next((r["file"] for r in rows if r["kind"].startswith("13h")), None)
    first_desktop = next((r["file"] for r in rows if r["kind"] == "desktop"), None)
    last_text = next(
        (r["file"] for r in reversed(rows) if r["kind"] in ("text", "blank")),
        None,
    )
    sample = None
    best = -1
    for r in rows:
        if r["kind"] == "13h":
            w, h, raw = load_ppm(cap / r["file"])
            n = len(unique_play(raw, w, LETTER_Y, LETTER_Y + 160, cap=256))
            if n > best:
                best = n
                sample = r["file"]
    summary = {
        "fields": len(rows),
        "counts": {
            k: sum(1 for r in rows if r["kind"] == k)
            for k in sorted({r["kind"] for r in rows})
        },
        "first_13h": first_13h,
        "first_desktop": first_desktop,
        "sample_13h": sample or first_13h,
        "last_text": last_text,
        "rows": rows,
    }
    (cap / "classify.json").write_text(json.dumps(summary, indent=2) + "\n")
    print(json.dumps({k: summary[k] for k in ("fields", "counts", "first_13h", "first_desktop", "sample_13h", "last_text")}, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
