#!/usr/bin/env python3
"""Pick 640x480 / partial / sprite fields from a capture directory."""
import json
import sys
from pathlib import Path

from classify_fields import classify, unique_play
from ppmutil import HUD_Y0, HUD_Y1, LETTER_Y, load_ppm, pixel, write_png


def is_desktop(raw, w, h):
    return classify(raw, w, h) == "desktop"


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


def is_doom(raw, w, h):
    """Freedoom 13h playfield: many play colours, not the fixtures."""
    kind = classify(raw, w, h)
    if not kind.startswith("13h"):
        return False
    if is_partial(raw, w, h) or is_sprite(raw, w, h):
        return False
    n = len(unique_play(raw, w, LETTER_Y, LETTER_Y + 160, cap=64))
    return n >= 8


def copy_ppm(src: Path, dest: Path):
    dest.write_bytes(src.read_bytes())
    w, h, raw = load_ppm(src)
    write_png(dest.with_suffix(".png"), w, h, raw)


def main() -> int:
    cap = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    art = Path(sys.argv[2] if len(sys.argv) > 2 else cap)
    art.mkdir(parents=True, exist_ok=True)
    files = sorted(cap.glob("f*.ppm"))
    desktop = partial = sprite = doom = None
    doom_best = -1
    for p in files:
        w, h, raw = load_ppm(p)
        if desktop is None and is_desktop(raw, w, h):
            desktop = p
        if is_partial(raw, w, h):
            partial = p
        if is_sprite(raw, w, h):
            sprite = p
        if is_doom(raw, w, h):
            n = len(unique_play(raw, w, LETTER_Y, LETTER_Y + 160, cap=256))
            if n >= doom_best:
                doom_best = n
                doom = p
    picked = {
        "desktop": desktop.name if desktop else None,
        "partial": partial.name if partial else None,
        "sprite": sprite.name if sprite else None,
        "doom": doom.name if doom else None,
        "doom_play_colors": doom_best if doom else 0,
    }
    print(json.dumps(picked, indent=2))
    (art / "milestones.json").write_text(json.dumps(picked, indent=2) + "\n")
    if desktop:
        copy_ppm(desktop, art / "wd24-live-640x480.ppm")
    if partial:
        copy_ppm(partial, art / "wd24-live-partial-3page.ppm")
    if sprite:
        copy_ppm(sprite, art / "wd24-sample-sprite.ppm")
    if doom:
        copy_ppm(doom, art / "wd24-live-doom.ppm")
    return 0


if __name__ == "__main__":
    sys.exit(main())
