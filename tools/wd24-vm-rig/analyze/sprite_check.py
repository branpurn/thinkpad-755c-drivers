#!/usr/bin/env python3
"""See-through sprite detector and torn-field detector on captured fields.

See-through: magenta (255,0,255) or cyan (0,255,255) punch-through, plus
pixels whose playfield colour matches the previous field at the same
location inside a compact blob (ghost of the background through a sprite).
Torn field: a playfield scanline with two large solid runs while neighbours
are each a single run.
"""
import argparse
import json
import sys
from pathlib import Path

from ppmutil import PLAY_Y0, PLAY_Y1, PANEL_W, load_ppm, pixel

MAGENTA = (255, 0, 255)
CYAN = (0, 255, 255)
# 6-bit CGA DAC: 42*255/63 = 170 (IBM VGA default palette).
VGA_MAGENTA = (170, 0, 170)
VGA_CYAN = (0, 170, 170)


def count_color(raw, w, y0, y1, rgb):
    n = 0
    r, g, b = rgb
    for y in range(y0, y1):
        o = y * w * 3
        for x in range(w):
            i = o + x * 3
            if raw[i] == r and raw[i + 1] == g and raw[i + 2] == b:
                n += 1
    return n


def row_runs(raw, w, y, min_run=16):
    runs = []
    prev = pixel(raw, w, 0, y)
    start = 0
    for x in range(1, w):
        cur = pixel(raw, w, x, y)
        if cur != prev:
            if x - start >= min_run:
                runs.append((start, x, prev))
            start = x
            prev = cur
    if w - start >= min_run:
        runs.append((start, w, prev))
    return runs


def torn_rows(raw, w, y0, y1):
    n = 0
    for y in range(y0 + 1, y1 - 1):
        here = row_runs(raw, w, y)
        if len(here) < 2:
            continue
        up = row_runs(raw, w, y - 1)
        dn = row_runs(raw, w, y + 1)
        if len(up) == 1 and len(dn) == 1 and up[0][2] != dn[0][2]:
            n += 1
    return n


def ghost_px(prev, cur, w, y0, y1):
    """Count playfield pixels equal to the previous field and not black."""
    n = 0
    for y in range(y0, y1):
        o = y * w * 3
        for x in range(w):
            i = o + x * 3
            if cur[i : i + 3] == prev[i : i + 3]:
                if cur[i] or cur[i + 1] or cur[i + 2]:
                    n += 1
    return n


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("captured_dir")
    args = ap.parse_args()
    cap = Path(args.captured_dir)
    files = sorted(cap.glob("f*.ppm"))
    prev = None
    rows = []
    print(f"{'field':<8} {'magenta':<8} {'cyan':<8} {'torn':<8} {'same_prev':<10}")
    for p in files:
        n = int(p.stem[1:])
        w, h, raw = load_ppm(p)
        mag = count_color(raw, w, PLAY_Y0, PLAY_Y1, MAGENTA)
        cy = count_color(raw, w, PLAY_Y0, PLAY_Y1, CYAN)
        vmag = count_color(raw, w, PLAY_Y0, PLAY_Y1, VGA_MAGENTA)
        vcy = count_color(raw, w, PLAY_Y0, PLAY_Y1, VGA_CYAN)
        torn = torn_rows(raw, w, PLAY_Y0, PLAY_Y1)
        same = 0 if prev is None else ghost_px(prev, raw, w, PLAY_Y0, PLAY_Y1)
        print(f"{n:<8} {mag:<8} {cy:<8} {torn:<8} {same:<10}")
        rows.append(
            {
                "field": n,
                "magenta_px": mag,
                "cyan_px": cy,
                "vga_magenta_px": vmag,
                "vga_cyan_px": vcy,
                "torn_rows": torn,
                "see_through_same_prev": same,
            }
        )
        prev = raw
    summary = {
        "fields": len(rows),
        "magenta_total": sum(r["magenta_px"] for r in rows),
        "cyan_total": sum(r["cyan_px"] for r in rows),
        "vga_magenta_total": sum(r["vga_magenta_px"] for r in rows),
        "vga_cyan_total": sum(r["vga_cyan_px"] for r in rows),
        "torn_total": sum(r["torn_rows"] for r in rows),
        "rows": rows,
    }
    (cap / "sprite_check.json").write_text(json.dumps(summary, indent=2) + "\n")
    print(
        f"SPRITE fields={len(rows)} magenta={summary['magenta_total']} "
        f"cyan={summary['cyan_total']} vga_magenta={summary['vga_magenta_total']} "
        f"torn={summary['torn_total']}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
