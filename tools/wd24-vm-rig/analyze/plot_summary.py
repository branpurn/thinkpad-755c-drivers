#!/usr/bin/env python3
"""Build a 2x2 montage PPM of key fields. No extra Python packages."""
import sys
from pathlib import Path

from ppmutil import HUD_Y0, HUD_Y1, PANEL_H, PANEL_W, load_ppm, write_ppm


def blit_img(dst, dw, x, y, src, sw, sh, scale=1):
    for row in range(sh):
        for col in range(sw):
            i = (row * sw + col) * 3
            r, g, b = src[i], src[i + 1], src[i + 2]
            for sy in range(scale):
                for sx in range(scale):
                    o = ((y + row * scale + sy) * dw + x + col * scale + sx) * 3
                    dst[o] = r
                    dst[o + 1] = g
                    dst[o + 2] = b


def crop(raw, w, x0, y0, cw, ch):
    out = bytearray(cw * ch * 3)
    for row in range(ch):
        src = (y0 + row) * w * 3 + x0 * 3
        out[row * cw * 3 : (row + 1) * cw * 3] = raw[src : src + cw * 3]
    return bytes(out)


def load_or_black(path: Path):
    if path and path.is_file():
        w, h, raw = load_ppm(path)
        return w, h, raw
    return PANEL_W, PANEL_H, bytes(PANEL_W * PANEL_H * 3)


def main() -> int:
    cap = Path(sys.argv[1])
    out = Path(sys.argv[2] if len(sys.argv) > 2 else cap / "summary.ppm")
    first = Path(sys.argv[3]) if len(sys.argv) > 3 else None
    sample = Path(sys.argv[4]) if len(sys.argv) > 4 else None
    after = Path(sys.argv[5]) if len(sys.argv) > 5 else None
    files = sorted(cap.glob("f*.ppm"))
    if not first and files:
        first = files[0]
    if not sample and files:
        sample = files[len(files) // 2]
    if not after and files:
        after = files[-1]
    cells = []
    for p in (first, sample, after):
        cells.append(load_or_black(p))
    hud_src = cells[1][2]
    hud = crop(hud_src, PANEL_W, 0, HUD_Y0, PANEL_W, max(1, HUD_Y1 - HUD_Y0))
    cells.append((PANEL_W, HUD_Y1 - HUD_Y0, hud))
    # 2x2 of 320x240 downscales
    tw, th = 320, 240
    mw, mh = tw * 2, th * 2
    mont = bytearray(mw * mh * 3)
    for i, (w, h, raw) in enumerate(cells):
        cx, cy = (i % 2) * tw, (i // 2) * th
        # nearest-neighbour downscale
        small = bytearray(tw * th * 3)
        for y in range(th):
            sy = min(h - 1, y * h // th)
            for x in range(tw):
                sx = min(w - 1, x * w // tw)
                si = (sy * w + sx) * 3
                di = (y * tw + x) * 3
                small[di : di + 3] = raw[si : si + 3]
        blit_img(mont, mw, cx, cy, bytes(small), tw, th)
    write_ppm(out, mw, mh, bytes(mont))
    print(f"wrote {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
