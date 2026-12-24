#!/usr/bin/env python3
"""Audit every captured 13h field of a moving Freedoom demo.

Post-wipe gameplay fields (after the first hud_band_ok 13h frame that
is not the partial/sprite fixture) must all keep a status-bar HUD.
Consecutive gameplay fields must actually change in the playfield.
"""
import json
import sys
from pathlib import Path

from classify_fields import classify, unique_play
from pick_milestones import (
    hud_band_ok,
    hud_combat_ok,
    hud_only_frac,
    hud_seam_frac,
    is_partial,
    is_sprite,
)
from ppmutil import PLAY_Y0, PLAY_Y1, load_ppm, pixel, write_png

MOTION_MIN = 0.02
MOTION_STRONG = 0.05
MIN_GAMEPLAY = 8


def playfield_delta(a, b, w):
    diff = tot = 0
    for y in range(PLAY_Y0, PLAY_Y1, 4):
        for x in range(0, w, 4):
            tot += 1
            if pixel(a, w, x, y) != pixel(b, w, x, y):
                diff += 1
    return diff, tot


def colorful_13h(raw, w, h):
    kind = classify(raw, w, h)
    if not kind.startswith("13h"):
        return False
    if is_partial(raw, w, h) or is_sprite(raw, w, h):
        return False
    return len(unique_play(raw, w, PLAY_Y0, PLAY_Y0 + 160, cap=64)) >= 8


def copy_png(src: Path, dest: Path, raw, w, h):
    dest.write_bytes(src.read_bytes())
    write_png(dest.with_suffix(".png"), w, h, raw)


def main() -> int:
    cap = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    art = Path(sys.argv[2] if len(sys.argv) > 2 else cap)
    art.mkdir(parents=True, exist_ok=True)
    files = sorted(cap.glob("f*.ppm"))
    colorful = []
    gameplay = []
    wipe = 0
    hud_fail = 0
    seen_hud = False
    prev_raw = None
    prev_w = 0
    deltas = []
    for p in files:
        w, h, raw = load_ppm(p)
        if not colorful_13h(raw, w, h):
            continue
        colorful.append(p.name)
        # First real status bar (hud_only >= 0.04) ends the wipe.
        # Later combat frames may reuse HUD palettes (hud_only ~ 0.02).
        if not seen_hud:
            ok = hud_band_ok(raw, w, h)
        else:
            ok = hud_combat_ok(raw, w, h)
        if ok:
            seen_hud = True
            gameplay.append(
                {
                    "file": p.name,
                    "seam": round(hud_seam_frac(raw, w), 3),
                    "hud_only": round(hud_only_frac(raw, w), 3),
                }
            )
            if prev_raw is not None:
                d, tot = playfield_delta(prev_raw, raw, w)
                frac = d / tot if tot else 0.0
                deltas.append(frac)
            prev_raw = raw
            prev_w = w
        elif not seen_hud:
            wipe += 1
        else:
            hud_fail += 1
            print(f"DOOM-DEMO HUD-FAIL {p.name}")
    n_play = len(gameplay)
    n_delta = len(deltas)
    max_d = max(deltas) if deltas else 0.0
    mean_d = sum(deltas) / n_delta if n_delta else 0.0
    moving = sum(1 for d in deltas if d >= MOTION_MIN)
    hud_rate = 1.0 if n_play and hud_fail == 0 else (
        n_play / (n_play + hud_fail) if (n_play + hud_fail) else 0.0
    )
    early = mid = late = None
    if n_play:
        early = gameplay[0]
        mid = gameplay[n_play // 2]
        late = gameplay[-1]
        for item, name in (
            (early, "wd24-live-doom-demo-early"),
            (mid, "wd24-live-doom-demo-mid"),
            (late, "wd24-live-doom-demo-late"),
        ):
            src = cap / item["file"]
            w, h, raw = load_ppm(src)
            copy_png(src, art / f"{name}.ppm", raw, w, h)
    ok_hud = hud_fail == 0 and n_play >= MIN_GAMEPLAY
    ok_motion = n_play >= MIN_GAMEPLAY and max_d >= MOTION_STRONG and moving >= 3
    if not colorful:
        status = "skip"
        rc = 0
    elif ok_hud and ok_motion:
        status = "pass"
        rc = 0
    else:
        status = "fail"
        rc = 1
    out = {
        "status": status,
        "colorful_13h": len(colorful),
        "wipe_before_hud": wipe,
        "gameplay_frames": n_play,
        "hud_fail": hud_fail,
        "hud_pass_rate": round(hud_rate, 4),
        "motion_pairs": n_delta,
        "motion_moving": moving,
        "motion_max": round(max_d, 4),
        "motion_mean": round(mean_d, 4),
        "early": early["file"] if early else None,
        "mid": mid["file"] if mid else None,
        "late": late["file"] if late else None,
        "early_seam": early["seam"] if early else 0,
        "late_seam": late["seam"] if late else 0,
    }
    print(json.dumps(out, indent=2))
    (art / "doom_demo_audit.json").write_text(json.dumps(out, indent=2) + "\n")
    (cap / "doom_demo_audit.json").write_text(json.dumps(out, indent=2) + "\n")
    print(
        f"DOOM-DEMO {status.upper()} gameplay={n_play} hud_fail={hud_fail} "
        f"hud_rate={hud_rate:.3f} motion_max={max_d:.3f} moving={moving} "
        f"wipe={wipe}"
    )
    _ = prev_w
    return rc


if __name__ == "__main__":
    sys.exit(main())
