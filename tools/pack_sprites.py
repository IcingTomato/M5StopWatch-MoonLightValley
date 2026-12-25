#!/usr/bin/env python3
"""Pack a local 16x16-grid RGBA PNG sprite sheet into main/generated_sprites.h (RGB565 big-endian).

Usage:
    python3 tools/pack_sprites.py assets/local/sheet.png

Supports Pillow (PIL) if installed; otherwise decodes uncompressed/zlib-filtered 8-bit RGBA/RGB PNGs directly
using Python's standard library (zero extra packages needed).
"""
import os
import pathlib
import struct
import sys
import zlib

TRANSPARENT_BE = 0x1FF8  # 0xF81F byte-swapped to CO5300 big-endian RGB565


def rgb565be(r: int, g: int, b: int) -> int:
    c = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
    if c == 0xF81F:
        c = 0xF81E  # avoid accidental transparent key collision on opaque pixels
    return ((c >> 8) | (c << 8)) & 0xFFFF


def load_png_rgba(path: pathlib.Path):
    try:
        from PIL import Image
        im = Image.open(path).convert("RGBA")
        return im.width, im.height, list(im.getdata())
    except ImportError:
        pass

    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("Not a valid PNG file")
    pos = 8
    idat = bytearray()
    width = height = bit_depth = color_type = 0
    while pos < len(data):
        length = struct.unpack(">I", data[pos:pos + 4])[0]
        ctype = data[pos + 4:pos + 8]
        chunk = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if ctype == b"IHDR":
            width, height, bit_depth, color_type, _, _, _ = struct.unpack(">IIBBBBB", chunk)
        elif ctype == b"IDAT":
            idat.extend(chunk)
        elif ctype == b"IEND":
            break
    if bit_depth != 8 or color_type not in (2, 6):
        raise ValueError(f"Install Pillow for PNG bit_depth={bit_depth} color_type={color_type}")
    bpp = 4 if color_type == 6 else 3
    raw = zlib.decompress(bytes(idat))
    stride = width * bpp
    out = bytearray(height * stride)
    rp = 0
    for y in range(height):
        flt = raw[rp]
        rp += 1
        row = raw[rp:rp + stride]
        rp += stride
        base = y * stride
        prev = out[base - stride:base] if y > 0 else bytes(stride)
        for i in range(stride):
            a = out[base + i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            v = row[i]
            if flt == 1:
                v = (v + a) & 0xFF
            elif flt == 2:
                v = (v + b) & 0xFF
            elif flt == 3:
                v = (v + ((a + b) >> 1)) & 0xFF
            elif flt == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                v = (v + pr) & 0xFF
            out[base + i] = v
    pixels = []
    for y in range(height):
        for x in range(width):
            idx = (y * width + x) * bpp
            if bpp == 4:
                pixels.append((out[idx], out[idx + 1], out[idx + 2], out[idx + 3]))
            else:
                pixels.append((out[idx], out[idx + 1], out[idx + 2], 255))
    return width, height, pixels


def main():
    if len(sys.argv) < 2:
        print("Usage: python3 tools/pack_sprites.py assets/local/sheet.png [out_header]")
        sys.exit(1)
    src = pathlib.Path(sys.argv[1])
    out = pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else pathlib.Path("main/generated_sprites.h")
    w, h, px = load_png_rgba(src)
    cols = w // 16
    rows = h // 16
    count = cols * rows
    lines = [
        "#pragma once",
        "#include <cstdint>",
        f"// Auto-generated from {src.name} ({w}x{h}, {count} tiles of 16x16)",
        "namespace farm_custom_sprites {",
        f"constexpr int kTileCount = {count};",
        "static constexpr uint16_t kTiles[kTileCount * 256] = {",
    ]
    for ty in range(rows):
        for tx in range(cols):
            vals = []
            for py in range(16):
                for pxx in range(16):
                    r, g, b, a = px[(ty * 16 + py) * w + (tx * 16 + pxx)]
                    if a < 128:
                        vals.append(f"0x{TRANSPARENT_BE:04X}")
                    else:
                        vals.append(f"0x{rgb565be(r, g, b):04X}")
            lines.append(f"    // tile ({tx},{ty}) id={ty * cols + tx}")
            for i in range(0, 256, 16):
                lines.append("    " + ",".join(vals[i:i + 16]) + ",")
    lines.append("};")
    lines.append("} // namespace farm_custom_sprites")
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\n".join(lines) + "\n")
    print(f"Wrote {out} ({count} tiles, {count * 512} B RGB565be)")


if __name__ == "__main__":
    main()
