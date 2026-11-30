#!/usr/bin/env python3
"""Generate placeholder 3DS assets with stdlib only.

Outputs:
  resources/icon.png   (48x48)
  resources/banner.png (256x128)
  resources/banner.wav (silent, ~1s, 16-bit PCM stereo 44100Hz)
"""
from __future__ import annotations

import math
import os
import struct
import wave
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RES = os.path.join(ROOT, "resources")


def write_png(path: str, width: int, height: int, rgba_pixels: bytes) -> None:
    def chunk(tag: bytes, data: bytes) -> bytes:
        return (
            struct.pack(">I", len(data))
            + tag
            + data
            + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
        )

    raw = bytearray()
    stride = width * 4
    for y in range(height):
        raw.append(0)  # filter type 0
        row = rgba_pixels[y * stride : (y + 1) * stride]
        raw.extend(row)

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def lerp(a: int, b: int, t: float) -> int:
    return max(0, min(255, int(a + (b - a) * t)))


def make_icon(path: str) -> None:
    w, h = 48, 48
    px = bytearray(w * h * 4)
    for y in range(h):
        for x in range(w):
            i = (y * w + x) * 4
            # Dark grey background with subtle scanline
            base = 28 + (2 if y % 2 == 0 else 0)
            r = g = b = base
            # Border
            if x < 2 or x >= w - 2 or y < 2 or y >= h - 2:
                r, g, b = 120, 120, 120
            if x < 1 or x >= w - 1 or y < 1 or y >= h - 1:
                r, g, b = 200, 200, 200
            # ">" prompt shape
            cx, cy = 16, 24
            dx, dy = x - cx, y - cy
            if abs(dx) <= 6 and abs(dy) <= 8 and dx >= 0:
                # chevron: |dy| close to (8 - dx)
                if abs(abs(dy) - (8 - dx)) <= 1.3:
                    r, g, b = 235, 235, 235
            # cursor block
            if 28 <= x <= 34 and 17 <= y <= 31:
                r, g, b = 210, 210, 210
            px[i : i + 4] = bytes((r, g, b, 255))
    write_png(path, w, h, bytes(px))


def make_banner(path: str) -> None:
    w, h = 256, 128
    px = bytearray(w * h * 4)
    for y in range(h):
        for x in range(w):
            i = (y * w + x) * 4
            # gradient dark gray
            t = y / (h - 1)
            v = lerp(20, 36, t)
            # scanlines
            if y % 3 == 0:
                v = max(0, v - 4)
            r = g = b = v
            # subtle grid
            if x % 32 == 0 or y % 32 == 0:
                r = g = b = min(255, v + 10)
            # border
            if x < 2 or x >= w - 2 or y < 2 or y >= h - 2:
                r = g = b = 170
            # title "3dsLLM" blocky pixels
            if 20 <= y <= 92:
                r2, g2, b2 = r, g, b
                # simple stylized bars representing terminal title
                if 18 <= x <= 238 and 18 <= y <= 20:
                    r, g, b = 220, 220, 220
                if 18 <= x <= 238 and 94 <= y <= 96:
                    r, g, b = 220, 220, 220
                # draw "3dsLLM" as simple rectangles (low-res glyphs)
                glyphs = [
                    (24,  "111,101,111,001,111"),  # 3
                    (48,  "110,101,101,101,110"),  # d-ish / 0? no - just stylized
                    (72,  "111,100,111,001,111"),  # s
                    (104, "101,101,101,101,111"),  # L
                    (128, "101,101,101,101,111"),  # L
                    (152, "111,111,101,101,101"),  # M-ish
                ]
                # better: draw explicit bitmap for "3dsLLM"
            px[i : i + 4] = bytes((r, g, b, 255))

    # draw a simple bitmap text "3dsLLM" and subtitle
    bitmap = {
        "3": ["111", "001", "111", "001", "111"],
        "d": ["001", "001", "111", "101", "111"],
        "s": ["111", "100", "111", "001", "111"],
        "L": ["100", "100", "100", "100", "111"],
        "M": ["101", "111", "111", "101", "101"],
        ">": ["010", "011", "111", "011", "010"],
        " ": ["000", "000", "000", "000", "000"],
    }
    text = "> 3dsLLM"
    scale = 4
    tx, ty = 24, 40
    for ch in text:
        glyph = bitmap.get(ch, bitmap[" "])
        for gy, row in enumerate(glyph):
            for gx, c in enumerate(row):
                if c == "1":
                    for sy in range(scale):
                        for sx in range(scale):
                            x = tx + gx * scale + sx
                            y = ty + gy * scale + sy
                            if 0 <= x < w and 0 <= y < h:
                                i = (y * w + x) * 4
                                px[i : i + 4] = bytes((235, 235, 235, 255))
        tx += (len(glyph[0]) + 1) * scale

    sub = "NEW 3DS  //  OLLAMA / LM STUDIO / VLLM"
    # tiny 3x5 font for subtitle
    small = {
        "A":["010","101","111","101","101"],"B":["110","101","110","101","110"],"C":["011","100","100","100","011"],
        "D":["110","101","101","101","110"],"E":["111","100","110","100","111"],"F":["111","100","110","100","100"],
        "G":["011","100","101","101","011"],"H":["101","101","111","101","101"],"I":["111","010","010","010","111"],
        "J":["001","001","001","101","010"],"K":["101","110","100","110","101"],"L":["100","100","100","100","111"],
        "M":["101","111","111","101","101"],"N":["101","111","111","111","101"],"O":["010","101","101","101","010"],
        "P":["110","101","110","100","100"],"Q":["010","101","101","111","011"],"R":["110","101","110","101","101"],
        "S":["011","100","010","001","110"],"T":["111","010","010","010","010"],"U":["101","101","101","101","011"],
        "V":["101","101","101","010","010"],"W":["101","101","111","111","101"],"X":["101","101","010","101","101"],
        "Y":["101","101","010","010","010"],"Z":["111","001","010","100","111"]," ":["000","000","000","000","000"],
        "/":["001","001","010","100","100"],"3":["111","001","111","001","111"],":":["000","010","000","010","000"],
        ".":["000","000","000","000","010"],"-":["000","000","111","000","000"],
    }
    sx, sy = 24, 78
    for ch in sub:
        g = small.get(ch.upper(), small[" "])
        for gy, row in enumerate(g):
            for gx, c in enumerate(row):
                if c == "1":
                    x = sx + gx
                    y = sy + gy
                    if 0 <= x < w and 0 <= y < h:
                        i = (y * w + x) * 4
                        px[i : i + 4] = bytes((170, 170, 170, 255))
        sx += 4

    write_png(path, w, h, bytes(px))


def make_wav(path: str) -> None:
    # 1 second of silence, 16-bit PCM stereo, 44100 Hz (bannertool-friendly)
    framerate = 44100
    nframes = framerate
    with wave.open(path, "w") as wf:
        wf.setnchannels(2)
        wf.setsampwidth(2)
        wf.setframerate(framerate)
        wf.writeframes(b"\x00\x00\x00\x00" * nframes)


def main() -> None:
    os.makedirs(RES, exist_ok=True)
    make_icon(os.path.join(RES, "icon.png"))
    make_banner(os.path.join(RES, "banner.png"))
    make_wav(os.path.join(RES, "banner.wav"))
    print("Generated assets in", RES)


if __name__ == "__main__":
    main()
