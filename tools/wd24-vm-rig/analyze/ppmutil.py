#!/usr/bin/env python3
"""P6 PPM helpers and the 320x200 -> 640x480 mapping used by the rig.

320-wide pixels are doubled by AR10 bit 6. Fewer than 480 lines are
centred, not stretched: wd24adv_modes.c (PR19 b3:b2, live 54h).
docs/validation-harness.md records the same scale.
"""
from pathlib import Path

PANEL_W = 640
PANEL_H = 480
SRC_W = 320
SRC_H = 200
SCALE = 2
LETTER_Y = (PANEL_H - SRC_H * SCALE) // 2  # 40

# HUD is source rows 168..199 (docs/validation-harness.md).
HUD_SRC0, HUD_SRC1 = 168, 200
HUD_Y0 = LETTER_Y + HUD_SRC0 * SCALE  # 376
HUD_Y1 = LETTER_Y + HUD_SRC1 * SCALE  # 440
PLAY_Y0 = LETTER_Y  # 40
PLAY_Y1 = HUD_Y0  # 376


def load_ppm(path: Path):
    data = Path(path).read_bytes()
    if not data.startswith(b"P6"):
        raise SystemExit(f"not a ppm {path}")
    i = 2
    if data[i : i + 1] == b"\n":
        i += 1
    # skip comments
    while data[i : i + 1] == b"#":
        nl = data.find(b"\n", i)
        i = nl + 1
    nl = data.find(b"\n", i)
    wh = data[i:nl].split()
    if len(wh) >= 2:
        w, h = int(wh[0]), int(wh[1])
        i = nl + 1
    else:
        w = int(wh[0])
        nl2 = data.find(b"\n", nl + 1)
        h = int(data[nl + 1 : nl2])
        i = nl2 + 1
    nl = data.find(b"\n", i)
    raw = data[nl + 1 :]
    return w, h, raw


def pixel(raw, w, x, y):
    o = (y * w + x) * 3
    return raw[o], raw[o + 1], raw[o + 2]


def write_ppm(path: Path, w: int, h: int, raw: bytes) -> None:
    Path(path).write_bytes(f"P6\n{w} {h}\n255\n".encode() + raw)


def write_png(path: Path, w: int, h: int, raw: bytes) -> None:
    import struct
    import zlib

    def chunk(tag: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    rows = b"".join(b"\x00" + raw[y * w * 3 : (y + 1) * w * 3] for y in range(h))
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    png = (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", zlib.compress(rows, 9))
        + chunk(b"IEND", b"")
    )
    Path(path).write_bytes(png)


def solid(w: int, h: int, rgb) -> bytes:
    r, g, b = rgb
    return bytes([r, g, b]) * (w * h)


def blit(dst: bytearray, dw: int, x: int, y: int, w: int, h: int, rgb) -> None:
    r, g, b = rgb
    for row in range(h):
        o = ((y + row) * dw + x) * 3
        for _ in range(w):
            dst[o] = r
            dst[o + 1] = g
            dst[o + 2] = b
            o += 3
