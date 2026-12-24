#!/usr/bin/env python3
"""Synthetic fixtures for the field analyzers. No large binaries committed."""
import subprocess
import sys
import tempfile
from pathlib import Path

from classify_fields import classify
from pick_milestones import hud_band_ok, hud_combat_ok, is_doom
from ppmutil import HUD_Y0, HUD_Y1, LETTER_Y, PANEL_H, PANEL_W, SCALE, blit, solid, write_ppm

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

        # 13h 2x-doubled letterbox. Diagonal colourful playfield with
        # no status bar (the screen-melt / shear case). The same 16
        # inks wrap through rows 168..199, so the HUD band is not
        # distinct even though unique_play is high.
        shear = bytearray(solid(PANEL_W, PANEL_H, (0, 0, 0)))
        pal = [(40 + i * 12, 30 + i * 8, 20 + i * 10) for i in range(16)]
        for sy in range(200):
            for sx in range(320):
                ink = pal[(sx + sy) % 16]
                blit(
                    shear,
                    PANEL_W,
                    sx * SCALE,
                    LETTER_Y + sy * SCALE,
                    SCALE,
                    SCALE,
                    ink,
                )
        if hud_band_ok(bytes(shear), PANEL_W, PANEL_H):
            print("FAIL sheared 13h passed HUD band")
            fail += 1
        if is_doom(bytes(shear), PANEL_W, PANEL_H):
            print("FAIL sheared 13h counted as doom")
            fail += 1

        # Same 3D-ish playfield, then a gray status bar with red that
        # never appears above row 168.
        hud = bytearray(shear)
        blit(hud, PANEL_W, 0, HUD_Y0, PANEL_W, HUD_Y1 - HUD_Y0, (96, 96, 104))
        blit(hud, PANEL_W, 40, HUD_Y0 + 8, 80, 24, (200, 16, 16))
        blit(hud, PANEL_W, 280, HUD_Y0 + 8, 40, 24, (220, 200, 40))
        if not hud_band_ok(bytes(hud), PANEL_W, PANEL_H):
            print("FAIL status-bar 13h rejected HUD band")
            fail += 1
        if not is_doom(bytes(hud), PANEL_W, PANEL_H):
            print("FAIL status-bar 13h not doom")
            fail += 1
        # Combat PLAYPAL overlap: HUD greys/reds also appear in the
        # 3D view, so hud_only drops. Subsequent-frame check allows that.
        combat = bytearray(hud)
        blit(combat, PANEL_W, 0, LETTER_Y, PANEL_W, 80, (96, 96, 104))
        blit(combat, PANEL_W, 80, LETTER_Y + 40, 120, 40, (200, 16, 16))
        if hud_band_ok(bytes(combat), PANEL_W, PANEL_H):
            print("FAIL combat overlap passed strict HUD start")
            fail += 1
        if not hud_combat_ok(bytes(combat), PANEL_W, PANEL_H):
            print("FAIL combat palette-overlap HUD rejected")
            fail += 1

        # Picker must take the HUD frame, not the more-colourful wipe.
        capd = t / "pick"
        capd.mkdir()
        write_ppm(capd / "f00010.ppm", PANEL_W, PANEL_H, bytes(shear))
        write_ppm(capd / "f00011.ppm", PANEL_W, PANEL_H, bytes(hud))
        art = t / "pick-art"
        art.mkdir()
        r = run([sys.executable, "pick_milestones.py", str(capd), str(art)])
        if r.returncode != 0:
            print("FAIL pick_milestones rc")
            fail += 1
        js = (art / "milestones.json").read_text()
        if '"doom": "f00011.ppm"' not in js or '"doom_hud": "ok"' not in js:
            print("FAIL picker chose wipe over HUD")
            fail += 1

        # Lifecycle: first desktop, 13h, after-doom (left marker), after-vt (right).
        capl = t / "life"
        capl.mkdir()
        artl = t / "life-art"
        artl.mkdir()
        desk_left = bytearray(desk)
        desk_right = bytearray(desk)
        blit(desk_right, PANEL_W, 16, 16, 32, 32, (32, 222, 129))
        blit(desk_right, PANEL_W, 592, 16, 32, 32, (255, 0, 129))
        write_ppm(capl / "f00001.ppm", PANEL_W, PANEL_H, bytes(desk_left))
        write_ppm(capl / "f00002.ppm", PANEL_W, PANEL_H, bytes(hud))
        write_ppm(capl / "f00003.ppm", PANEL_W, PANEL_H, bytes(desk_left))
        write_ppm(capl / "f00004.ppm", PANEL_W, PANEL_H, bytes(desk_right))
        r = run([sys.executable, "pick_milestones.py", str(capl), str(artl)])
        if r.returncode != 0:
            print("FAIL lifecycle pick_milestones rc")
            fail += 1
        jsl = (artl / "milestones.json").read_text()
        if '"desktop_after": "f00003.ppm"' not in jsl:
            print("FAIL picker missed after-doom desktop")
            fail += 1
        if '"desktop_after_vt": "f00004.ppm"' not in jsl:
            print("FAIL picker missed after-vt desktop")
            fail += 1
        if not (artl / "wd24-live-desktop-after-vt.png").is_file():
            print("FAIL missing after-vt png")
            fail += 1
        # Wipe-only capture must not silently pass.
        capw = t / "wipe"
        capw.mkdir()
        write_ppm(capw / "f00010.ppm", PANEL_W, PANEL_H, bytes(shear))
        artw = t / "wipe-art"
        artw.mkdir()
        r = run([sys.executable, "pick_milestones.py", str(capw), str(artw)])
        if r.returncode == 0:
            print("FAIL wipe-only capture passed")
            fail += 1
        if '"doom_hud": "fail"' not in (artw / "milestones.json").read_text():
            print("FAIL wipe-only not doom_hud fail")
            fail += 1

        # Moving DEMO1 audit: wipe, then HUD frames whose playfield shifts.
        capd2 = t / "demo"
        capd2.mkdir()
        artd = t / "demo-art"
        artd.mkdir()
        write_ppm(capd2 / "f00001.ppm", PANEL_W, PANEL_H, bytes(shear))
        for i in range(10):
            fr = bytearray(hud)
            blit(
                fr,
                PANEL_W,
                16 + i * 24,
                LETTER_Y + 8,
                220,
                200,
                (20 + i * 8, 180, 40),
            )
            write_ppm(capd2 / f"f{i+2:05d}.ppm", PANEL_W, PANEL_H, bytes(fr))
        r = run([sys.executable, "doom_demo_audit.py", str(capd2), str(artd)])
        if r.returncode != 0:
            print("FAIL doom_demo_audit moving HUD rc")
            fail += 1
        js = (artd / "doom_demo_audit.json").read_text()
        if '"status": "pass"' not in js:
            print("FAIL doom_demo_audit did not pass moving HUD")
            fail += 1
        if not (artd / "wd24-live-doom-demo-early.png").is_file():
            print("FAIL missing demo-early png")
            fail += 1
        r = run([sys.executable, "doom_demo_audit.py", str(capw), str(t / "demo-wipe")])
        if r.returncode == 0:
            print("FAIL doom_demo_audit wipe-only passed")
            fail += 1
    if fail:
        print(f"test_analyze: {fail} failed")
        return 1
    print("test_analyze: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
