#!/usr/bin/env python3
"""Synthetic fixtures for the field analyzers. No large binaries committed."""
import subprocess
import sys
import tempfile
from pathlib import Path

from classify_fields import classify
from ppmutil import LETTER_Y, PANEL_H, PANEL_W, blit, solid, write_ppm

HERE = Path(__file__).resolve().parent


def run(cmd):
    return subprocess.run(cmd, cwd=str(HERE), check=False)


def main() -> int:
    fail = 0
    with tempfile.TemporaryDirectory() as td:
        t = Path(td)
        cap, ref = t / "cap", t / "ref"
        cap.mkdir()
        ref.mkdir()
        red = solid(PANEL_W, PANEL_H, (255, 0, 0))
        write_ppm(cap / "f00000.ppm", PANEL_W, PANEL_H, red)
        write_ppm(ref / "f00000.ppm", PANEL_W, PANEL_H, red)
        r = run([sys.executable, "ref_check.py", str(cap), str(ref)])
        if r.returncode != 0:
            print("FAIL identical frames")
            fail += 1
        dirty = bytearray(red)
        # HUD pixel at y=376, x=10
        o = (376 * PANEL_W + 10) * 3
        dirty[o : o + 3] = bytes([0, 255, 0])
        write_ppm(cap / "f00001.ppm", PANEL_W, PANEL_H, bytes(dirty))
        write_ppm(ref / "f00001.ppm", PANEL_W, PANEL_H, red)
        r = run([sys.executable, "ref_check.py", str(cap), str(ref)])
        if r.returncode == 0:
            print("FAIL hud diff not reported")
            fail += 1

        torn = bytearray(solid(PANEL_W, PANEL_H, (0, 0, 255)))
        blit(torn, PANEL_W, 0, 100, 320, 1, (255, 0, 0))
        blit(torn, PANEL_W, 320, 100, 320, 1, (0, 255, 0))
        write_ppm(cap / "f00002.ppm", PANEL_W, PANEL_H, bytes(torn))
        mag = bytearray(solid(PANEL_W, PANEL_H, (10, 10, 10)))
        blit(mag, PANEL_W, 80, 80, 16, 16, (255, 0, 255))
        write_ppm(cap / "f00003.ppm", PANEL_W, PANEL_H, bytes(mag))
        r = run([sys.executable, "sprite_check.py", str(cap)])
        if r.returncode != 0:
            print("FAIL sprite_check")
            fail += 1
        js = (cap / "sprite_check.json").read_text()
        if '"magenta_px": 256' not in js and '"magenta_total": 256' not in js:
            if "magenta" not in js:
                print("FAIL magenta not counted")
                fail += 1

        clean = t / "first.ppm"
        garbage = t / "garb.ppm"
        text = t / "text.ppm"
        letter = bytearray(solid(PANEL_W, PANEL_H, (0, 0, 0)))
        blit(letter, PANEL_W, 0, LETTER_Y, PANEL_W, 400, (255, 0, 0))
        write_ppm(clean, PANEL_W, PANEL_H, bytes(letter))
        gab = bytearray(letter)
        for y in range(40, 200):
            for x in range(0, 640, 17):
                blit(gab, PANEL_W, x, y, 1, 1, (255, 255, 255))
        write_ppm(garbage, PANEL_W, PANEL_H, bytes(gab))
        # Fake VGA text: 8x16 cells, not 2x doubled 13h pixels.
        tbuf = bytearray(solid(PANEL_W, PANEL_H, (0, 0, 0)))
        ink = (170, 170, 170)
        for cy in range(0, PANEL_H, 16):
            for cx in range(0, PANEL_W, 8):
                blit(tbuf, PANEL_W, cx + 1, cy + 2, 5, 11, ink)
        write_ppm(text, PANEL_W, PANEL_H, bytes(tbuf))
        r = run([sys.executable, "console_check.py", str(clean), str(text)])
        if r.returncode != 0:
            print("FAIL clean first field + text after")
            fail += 1
        r = run([sys.executable, "console_check.py", str(garbage), str(text)])
        if r.returncode == 0:
            print("FAIL garbage first field passed")
            fail += 1
        r = run([sys.executable, "console_check.py", str(clean), str(clean)])
        if r.returncode == 0:
            print("FAIL leftover 13h counted as console")
            fail += 1

        desk = bytearray(solid(PANEL_W, PANEL_H, (16, 238, 129)))
        blit(desk, PANEL_W, 320, 0, 320, 400, (32, 222, 129))
        blit(desk, PANEL_W, 16, 16, 32, 32, (255, 0, 129))
        if classify(bytes(desk), PANEL_W, PANEL_H) != "desktop":
            print("FAIL cmap-remapped 640x480 not desktop")
            fail += 1
        letter = bytearray(solid(PANEL_W, PANEL_H, (0, 0, 0)))
        blit(letter, PANEL_W, 0, LETTER_Y, PANEL_W, 400, (0, 0, 170))
        if classify(bytes(letter), PANEL_W, PANEL_H) == "desktop":
            print("FAIL 13h letterbox classified as desktop")
            fail += 1
    if fail:
        print(f"test_analyze: {fail} failed")
        return 1
    print("test_analyze: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
