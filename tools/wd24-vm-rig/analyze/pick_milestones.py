#!/usr/bin/env python3
"""Pick 640x480 / partial / sprite / Doom fields from a capture directory."""
import json
import sys
from pathlib import Path

from classify_fields import classify, unique_play
from ppmutil import HUD_Y0, HUD_Y1, LETTER_Y, PLAY_Y0, PLAY_Y1, SCALE, load_ppm, pixel, write_png

# Overlay vs continuation. Screen-melt and a pitch-sheared frame keep
# the 3D picture running through source rows 168..199 (hud_only ~ 0,
# seam ~ 0.25). A Freedoom status bar is a 2D strip: sharp seam at
# row 168 (~0.98) and colours the playfield does not use (~0.11).
HUD_SEAM_MIN = 0.70
HUD_ONLY_MIN = 0.04
# Moving combat reuses HUD greys/reds in the 3D view (~0.018).
# Used by doom_demo_audit after the first strong status bar.
HUD_ONLY_COMBAT = 0.012


def is_desktop(raw, w, h):
    return classify(raw, w, h) == "desktop"


def has_right_marker(raw, w):
    """aftervt paints index 15 at (592,16); after-doom keeps it at (16,16)."""
    r, g, _ = pixel(raw, w, 600, 32)
    rl, gl, _ = pixel(raw, w, 32, 32)
    return r > 180 and g < 80 and rl < 100


def hud_pixel(raw, w):
    return pixel(raw, w, 40, min(HUD_Y0 + 8, HUD_Y1 - 1))


def play_pixel(raw, w):
    return pixel(raw, w, 40, LETTER_Y + 20)


def white_count(raw, w):
    n = 0
    for y in range(LETTER_Y, LETTER_Y + 160, 4):
        for x in range(0, w, 4):
            r, g, b = pixel(raw, w, x, y)
            if r > 200 and g > 200 and b > 200:
                n += 1
    return n


def is_partial(raw, w, h):
    """3-page wd24-partial: red HUD, blue playfield, a moving white box."""
    kind = classify(raw, w, h)
    if not kind.startswith("13h"):
        return False
    hr, hg, hb = hud_pixel(raw, w)
    pr, pg, pb = play_pixel(raw, w)
    if not (hr > 120 and hg < 80 and hb < 80):
        return False
    if pr > 80 or pb < 80:
        return False
    return white_count(raw, w) >= 8


def is_sprite(raw, w, h):
    """sprite_fixture: yellow HUD (index 14) and at least three play colours."""
    kind = classify(raw, w, h)
    if not kind.startswith("13h"):
        return False
    hr, hg, hb = hud_pixel(raw, w)
    if not (hr > 150 and hg > 150 and hb < 150):
        return False
    n = len(unique_play(raw, w, LETTER_Y, LETTER_Y + 160, cap=32))
    return n >= 3


def hud_seam_frac(raw, w):
    """Fraction of source pixels that change at row 168 (panel HUD_Y0)."""
    y_play = HUD_Y0 - SCALE
    if y_play < 0:
        return 0.0
    diff = tot = 0
    for x in range(0, w, 2):
        tot += 1
        if pixel(raw, w, x, y_play) != pixel(raw, w, x, HUD_Y0):
            diff += 1
    return diff / tot if tot else 0.0


def hud_only_frac(raw, w):
    """Fraction of HUD pixels whose colour never appears in the playfield."""
    play = set()
    for y in range(PLAY_Y0, PLAY_Y1, 2):
        for x in range(0, w, 2):
            play.add(pixel(raw, w, x, y))
    hit = tot = 0
    for y in range(HUD_Y0, HUD_Y1, 2):
        for x in range(0, w, 2):
            tot += 1
            if pixel(raw, w, x, y) not in play:
                hit += 1
    return hit / tot if tot else 0.0


def hud_band_ok(raw, w, h=None):
    """Source rows 168..199 look like a status bar, not more 3D view.

    play_colors > N is not enough: the screen-melt wipe is colourful
    and has no HUD. A sheared/corrupt frame continues the playfield
    through the bottom 32 source rows.
    """
    _ = h
    if hud_seam_frac(raw, w) < HUD_SEAM_MIN:
        return False
    if hud_only_frac(raw, w) < HUD_ONLY_MIN:
        return False
    return True


def hud_combat_ok(raw, w, h=None):
    """Post-wipe gameplay: status-bar seam plus combat-tolerant hud_only."""
    _ = h
    if hud_seam_frac(raw, w) < HUD_SEAM_MIN:
        return False
    if hud_only_frac(raw, w) < HUD_ONLY_COMBAT:
        return False
    return True


def is_doom(raw, w, h):
    """Freedoom 13h: colourful playfield plus a real status-bar band."""
    kind = classify(raw, w, h)
    if not kind.startswith("13h"):
        return False
    if is_partial(raw, w, h) or is_sprite(raw, w, h):
        return False
    n = len(unique_play(raw, w, LETTER_Y, LETTER_Y + 160, cap=64))
    if n < 8:
        return False
    return hud_band_ok(raw, w, h)


def copy_ppm(src: Path, dest: Path):
    dest.write_bytes(src.read_bytes())
    w, h, raw = load_ppm(src)
    write_png(dest.with_suffix(".png"), w, h, raw)


def main() -> int:
    cap = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    art = Path(sys.argv[2] if len(sys.argv) > 2 else cap)
    art.mkdir(parents=True, exist_ok=True)
    files = sorted(cap.glob("f*.ppm"))
    desktop = desktop_last = desktop_vt = partial = sprite = doom = None
    doom_best = -1
    doom_rejected = 0
    seen_13h = False
    desktop_vt_last = None
    for p in files:
        w, h, raw = load_ppm(p)
        kind = classify(raw, w, h)
        if kind.startswith("13h"):
            seen_13h = True
        if is_desktop(raw, w, h):
            if desktop is None:
                desktop = p
            if seen_13h:
                if desktop_last is None:
                    desktop_last = p
                desktop_vt_last = p
                if has_right_marker(raw, w):
                    desktop_vt = p
        if is_partial(raw, w, h):
            partial = p
        if is_sprite(raw, w, h):
            sprite = p
        colorful = (
            kind.startswith("13h")
            and not is_partial(raw, w, h)
            and not is_sprite(raw, w, h)
            and len(unique_play(raw, w, LETTER_Y, LETTER_Y + 160, cap=64)) >= 8
        )
        if colorful and not hud_band_ok(raw, w, h):
            doom_rejected += 1
        if is_doom(raw, w, h):
            n = len(unique_play(raw, w, LETTER_Y, LETTER_Y + 160, cap=256))
            if n >= doom_best:
                doom_best = n
                doom = p
    if desktop_vt is None:
        desktop_vt = desktop_vt_last
    if doom:
        doom_hud = "ok"
    elif doom_rejected:
        doom_hud = "fail"
    else:
        doom_hud = "skip"
    picked = {
        "desktop": desktop.name if desktop else None,
        "desktop_stress": desktop.name if desktop else None,
        "desktop_after": desktop_last.name if desktop_last else None,
        "desktop_after_vt": desktop_vt.name if desktop_vt else None,
        "partial": partial.name if partial else None,
        "sprite": sprite.name if sprite else None,
        "doom": doom.name if doom else None,
        "doom_play_colors": doom_best if doom else 0,
        "doom_hud": doom_hud,
        "doom_rejected": doom_rejected,
        "doom_hud_seam": 0,
        "doom_hud_only": 0,
    }
    if doom:
        w, h, raw = load_ppm(doom)
        picked["doom_hud_seam"] = round(hud_seam_frac(raw, w), 3)
        picked["doom_hud_only"] = round(hud_only_frac(raw, w), 3)
    print(json.dumps(picked, indent=2))
    if doom_hud == "ok":
        print(f"DOOM-HUD PASS {doom.name} seam {picked['doom_hud_seam']} only {picked['doom_hud_only']}")
    elif doom_hud == "fail":
        print(f"DOOM-HUD FAIL {doom_rejected} colourful 13h fields lacked a status-bar band")
    else:
        print("DOOM-HUD SKIP")
    (art / "milestones.json").write_text(json.dumps(picked, indent=2) + "\n")
    if desktop:
        copy_ppm(desktop, art / "wd24-live-640x480.ppm")
        copy_ppm(desktop, art / "wd24-live-desktop-stress.ppm")
    if desktop_last:
        copy_ppm(desktop_last, art / "wd24-live-desktop-after-doom.ppm")
    if desktop_vt:
        copy_ppm(desktop_vt, art / "wd24-live-desktop-after-vt.ppm")
    if partial:
        copy_ppm(partial, art / "wd24-live-partial-3page.ppm")
    if sprite:
        copy_ppm(sprite, art / "wd24-sample-sprite.ppm")
    if doom:
        copy_ppm(doom, art / "wd24-live-doom.ppm")
    return 1 if doom_hud == "fail" else 0


if __name__ == "__main__":
    sys.exit(main())
