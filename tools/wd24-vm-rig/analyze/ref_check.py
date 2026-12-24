#!/usr/bin/env python3
"""Frame-by-frame compare of captured fields against a reference render.

Reports exact pixel diff counts for HUD and playfield. HUD is source
rows 168..199 after the 2x + centre mapping in ppmutil.py.
"""
import argparse
import json
import sys
from pathlib import Path

from ppmutil import HUD_Y0, HUD_Y1, PLAY_Y0, PLAY_Y1, PANEL_H, PANEL_W, load_ppm


def pair_files(cap: Path, ref: Path, every: int):
    caps = sorted(cap.glob("f*.ppm"))
    out = []
    for p in caps:
        n = int(p.stem[1:])
        if every > 1 and n % every:
            continue
        r = ref / p.name
        out.append((n, p, r))
    return out


def region_diffs(a, b, w, y0, y1):
    n = 0
    for y in range(y0, y1):
        o = y * w * 3
        span = (y1 and w) * 0  # keep linter quiet
        del span
        rowa = a[o : o + w * 3]
        rowb = b[o : o + w * 3]
        if rowa != rowb:
            for x in range(w):
                i = o + x * 3
                if a[i : i + 3] != b[i : i + 3]:
                    n += 1
    return n


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("captured_dir")
    ap.add_argument("ref_dir")
    ap.add_argument("--every", type=int, default=1)
    ap.add_argument("--allow-diff", action="store_true")
    args = ap.parse_args()
    cap, ref = Path(args.captured_dir), Path(args.ref_dir)
    rows = []
    fail = 0
    print(f"{'field':<8} {'hud':<8} {'play':<8} {'letter':<8} result")
    for n, cp, rp in pair_files(cap, ref, args.every):
        if not rp.is_file():
            print(f"{n:<8} {'-':<8} {'-':<8} {'-':<8} FAIL missing-ref")
            fail += 1
            rows.append({"field": n, "result": "missing-ref"})
            continue
        w, h, a = load_ppm(cp)
        wr, hr, b = load_ppm(rp)
        if (w, h) != (wr, hr) or w != PANEL_W or h != PANEL_H:
            print(f"{n:<8} {'-':<8} {'-':<8} {'-':<8} FAIL size")
            fail += 1
            rows.append({"field": n, "result": "size"})
            continue
        hud = region_diffs(a, b, w, HUD_Y0, HUD_Y1)
        play = region_diffs(a, b, w, PLAY_Y0, PLAY_Y1)
        letter = region_diffs(a, b, w, 0, PLAY_Y0) + region_diffs(
            a, b, w, HUD_Y1, PANEL_H
        )
        ok = hud == 0 and play == 0
        if not ok and not args.allow_diff:
            fail += 1
        tag = "PASS" if ok else "DIFF"
        print(f"{n:<8} {hud:<8} {play:<8} {letter:<8} {tag}")
        rows.append(
            {
                "field": n,
                "hud": hud,
                "playfield": play,
                "letterbox": letter,
                "result": tag,
            }
        )
    summary = {"pairs": len(rows), "fail": fail, "rows": rows}
    (cap / "ref_check.json").write_text(json.dumps(summary, indent=2) + "\n")
    print(f"REF_CHECK pairs={len(rows)} fail={fail}")
    return 1 if fail else 0


if __name__ == "__main__":
    sys.exit(main())
