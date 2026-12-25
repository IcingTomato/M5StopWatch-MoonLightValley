#!/usr/bin/env python3
"""Pack local Stardew-format sprite folder (e.g. 'MoonLight Valley/') into main/generated_assets.h.

Usage:
    python3 tools/pack_moonlight.py "MoonLight Valley"

Outputs RGB565 big-endian arrays into main/generated_assets.h (gitignored, local-only).
Zero third-party dependencies required (reuses pack_sprites.py PNG loader).
"""
import pathlib
import struct
import sys
import zlib

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from pack_sprites import TRANSPARENT_BE, load_png_rgba, rgb565be


class Sheet:
    def __init__(self, path: pathlib.Path):
        self.w, self.h, self.px = load_png_rgba(path)

    def get(self, x: int, y: int):
        if x < 0 or y < 0 or x >= self.w or y >= self.h:
            return (0, 0, 0, 0)
        return self.px[y * self.w + x]

    def crop(self, x0: int, y0: int, w: int, h: int):
        out = []
        for y in range(h):
            for x in range(w):
                out.append(self.get(x0 + x, y0 + y))
        return out


def alpha_over(dst, src):
    """Composite a list of (r,g,b,a) RGBA pixels onto dst (same length)."""
    out = list(dst)
    for i, (r, g, b, a) in enumerate(src):
        if a >= 128:
            out[i] = (r, g, b, 255)
    return out


def tint_rgba(pixels, tint_rgb):
    """Multiply grayscale/white hair or cloth pixels by tint_rgb (0..255)."""
    tr, tg, tb = tint_rgb
    out = []
    for r, g, b, a in pixels:
        if a < 128:
            out.append((0, 0, 0, 0))
        else:
            out.append((
                (r * tr) // 255,
                (g * tg) // 255,
                (b * tb) // 255,
                255,
            ))
    return out


def shift_layer(dst, w, h, src, sw, sh, dx, dy):
    """Blit src (sw x sh) onto dst (w x h) at (dx, dy)."""
    out = list(dst)
    for y in range(sh):
        oy = y + dy
        if oy < 0 or oy >= h:
            continue
        for x in range(sw):
            ox = x + dx
            if ox < 0 or ox >= w:
                continue
            r, g, b, a = src[y * sw + x]
            if a >= 128:
                out[oy * w + ox] = (r, g, b, 255)
    return out


def shift_sprite(src, w, h, dx, dy):
    out = [(0, 0, 0, 0)] * (w * h)
    for y in range(h):
        oy = y + dy
        if oy < 0 or oy >= h:
            continue
        for x in range(w):
            ox = x + dx
            if ox < 0 or ox >= w:
                continue
            out[oy * w + ox] = src[y * w + x]
    return out


def tint_sleeve(arms_rgba):
    """Turn upper skin arm pixels into cozy red shirt sleeves while keeping hands skin-colored."""
    out = list(arms_rgba)
    for y in range(15, 22):
        for x in range(16):
            r, g, b, a = out[y * 16 + x]
            if a < 128:
                continue
            # Preserve dark outlines (very low luminance); recolor warm skin pixels to red shirt sleeve
            if r > 90 and r > b + 20:
                out[y * 16 + x] = (
                    min(255, int(r * 0.85)),
                    max(0, int(g * 0.24)),
                    max(0, int(b * 0.24)),
                    255,
                )
    return out


def build_farmer_frame(base: Sheet, hair: Sheet, shirts: Sheet, hats: Sheet,
                       base_col: int, base_row: int,
                       hair_col: int, hair_row: int, hair_dy: int,
                       shirt_row: int, hat_row: int, hat_dy: int,
                       flip_hair: bool = False, draw_hat: bool = True):
    """Compose a stocky, authentic Stardew farmer (16x32 with chunky arms, snug hat, short legs)."""
    raw_body = base.crop(base_col * 16, base_row * 32, 16, 32)
    raw_arms = tint_sleeve(base.crop((base_col + 6) * 16, base_row * 32, 16, 32))

    # Extract body regions & compact vertically to Stardew's cute, chunky proportion:
    # - boots stay grounded at bottom (y=26..31)
    # - torso + shirt + arms sit +2 px lower (closer to boots!)
    # - head + hair + straw hat sit +4 px lower (snug over shoulders, zero long neck!)
    boots = [(0, 0, 0, 0)] * (16 * 32)
    torso = [(0, 0, 0, 0)] * (16 * 32)
    head  = [(0, 0, 0, 0)] * (16 * 32)
    for y in range(32):
        for x in range(16):
            p = raw_body[y * 16 + x]
            if y >= 27:
                boots[y * 16 + x] = p
            elif 15 <= y <= 21:
                torso[y * 16 + x] = p
            elif y < 15:
                head[y * 16 + x] = p

    canvas = [(0, 0, 0, 0)] * (16 * 32)

    # 1. Chunky short denim pants bridging torso bottom (y=25) to boots (y=28)
    p_hi = (70, 120, 206, 255)
    p_md = (48, 90, 168, 255)
    p_dk = (28, 48, 102, 255)
    p_ol = (32, 18, 20, 255)
    if base_row == 1:
        # Side view chunky shorts/legs
        for y in range(23, 29):
            for x in range(4, 11):
                if x in (4, 10):
                    canvas[y * 16 + x] = p_ol
                elif x in (7, 8):
                    canvas[y * 16 + x] = p_hi
                else:
                    canvas[y * 16 + x] = p_md
    else:
        for y in range(24, 29):
            for x in range(4, 12):
                if y >= 27 and x in (7, 8):
                    continue
                if x in (4, 11):
                    canvas[y * 16 + x] = p_ol
                elif y >= 26 and x in (7, 8):
                    canvas[y * 16 + x] = p_dk
                elif x in (6, 9):
                    canvas[y * 16 + x] = p_hi
                else:
                    canvas[y * 16 + x] = p_md

    # 2. Grounded boots (shift up 1px on side/down for chunkier feet!)
    canvas = alpha_over(canvas, boots)

    # 3. Torso + shirt/overalls shifted DOWN +3 px (sturdy wide trunk!)
    canvas = alpha_over(canvas, shift_sprite(torso, 16, 32, 0, 3))
    shirt = shirts.crop(0, shirt_row * 8, 8, 8)
    canvas = shift_layer(canvas, 16, 32, shirt, 8, 8, 4, 18)

    # 4. Chunky arms (col + 6) shifted DOWN +3 px, matching shoulders!
    canvas = alpha_over(canvas, shift_sprite(raw_arms, 16, 32, 0, 3))

    # 5. Head shifted DOWN +4 px (sits snugly right on shoulders!)
    canvas = alpha_over(canvas, shift_sprite(head, 16, 32, 0, 4))

    # 6. Hair (chestnut brown) shifted DOWN +4 px to match head
    hpx = hair.crop(hair_col * 16, hair_row * 16, 16, 16)
    if flip_hair:
        hpx = [hpx[y * 16 + (15 - x)] for y in range(16) for x in range(16)]
    hpx = tint_rgba(hpx, (118, 72, 42))
    canvas = shift_layer(canvas, 16, 32, hpx, 16, 16, 0, hair_dy + 4)

    # 7. Classic straw hat pulled snugly low onto the brow!
    if draw_hat:
        hat = hats.crop(4 * 20, hat_row * 20, 20, 20)
        canvas = shift_layer(canvas, 16, 32, hat, 20, 20, -2, hat_dy + 5)
    return canvas


def to_rgb565be_list(rgba):
    vals = []
    for r, g, b, a in rgba:
        vals.append(TRANSPARENT_BE if a < 128 else rgb565be(r, g, b))
    return vals


def write_png(path: pathlib.Path, w: int, h: int, rgba):
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        for r, g, b, a in rgba[y * w:(y + 1) * w]:
            raw.extend((r, g, b, a))

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    path.write_bytes(
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(bytes(raw), 6))
        + chunk(b"IEND", b"")
    )


def format_array(name: str, vals):
    lines = [f"static constexpr uint16_t {name}[{len(vals)}] = {{"]
    for i in range(0, len(vals), 16):
        lines.append("    " + ",".join(f"0x{v:04X}" for v in vals[i:i + 16]) + ",")
    lines.append("};")
    return "\n".join(lines)


def find_house_window_mask(house_rgba, w=144, h=144):
    """Detect bluish glass pixels inside the front window, attic round window, and door pane."""
    # Exact local boxes (house cropped from x0=16, y0=0):
    # - green-shuttered window: x=50..66, y=76..95
    # - round attic window:     x=74..86, y=45..58
    # - door glass pane:        x=74..88, y=82..94
    boxes = [(48, 76, 68, 96), (72, 44, 88, 59), (74, 82, 88, 94)]
    lit = list(house_rgba)
    lit_coords = []
    for y in range(h):
        for x in range(w):
            in_box = any(x0 <= x <= x1 and y0 <= y <= y1 for (x0, y0, x1, y1) in boxes)
            if not in_box:
                continue
            r, g, b, a = house_rgba[y * w + x]
            # Blue-tinted glass pane pixels (avoid green shutters and brown wood frames)
            if a >= 128 and b > r + 15 and b >= g - 10:
                lit[y * w + x] = (255, 214, 98, 255) if (r + g + b) < 480 else (255, 244, 188, 255)
                lit_coords.append((x, y))
    return lit_coords


def compose_interior(fh: Sheet):
    """Compose a cozy 160x128 (10x8 tiles) Stardew farmhouse interior from farmhouse_tiles..png."""
    W, H = 160, 128
    out = [(0, 0, 0, 255)] * (W * H)

    def paste(src_rgba, sw, sh, dx, dy, opaque=False):
        for y in range(sh):
            oy = dy + y
            if oy < 0 or oy >= H:
                continue
            for x in range(sw):
                ox = dx + x
                if ox < 0 or ox >= W:
                    continue
                r, g, b, a = src_rgba[y * sw + x]
                if opaque or a >= 128:
                    out[oy * W + ox] = (r, g, b, 255)

    # 1. Warm striped wood wall across top 3 rows (y=0..48)
    wall = fh.crop(4 * 16, 1 * 16, 16, 48)
    for x in range(0, W, 16):
        paste(wall, 16, 48, x, 0, opaque=True)

    # 2. Warm honey wood floor planks across bottom 5 rows (y=48..128)
    plank = fh.crop(2 * 16, 4 * 16, 16, 16)
    for y in range(48, H, 16):
        for x in range(0, W, 16):
            paste(plank, 16, 16, x, y, opaque=True)

    # 3. Wall decor: glowing arched window (col=2), hanging dish shelf (cols=4..5), fireplace (cols=7..8)
    win = fh.crop(3 * 16, 1 * 16, 16, 32)
    paste(win, 16, 32, 2 * 16, 12)
    shelf = fh.crop(5 * 16, 1 * 16, 32, 32)
    paste(shelf, 32, 32, 4 * 16, 10)
    fp = fh.crop(8 * 16, 1 * 16, 32, 48)
    paste(fp, 32, 48, 7 * 16, 0)

    # 4. Woven olive rug in the middle (cols=3..5, rows=4..5)
    rug = fh.crop(5 * 16, 8 * 16, 48, 32)
    paste(rug, 48, 32, 40, 74)

    # 5. Cozy bed (2x3 tiles at x=112..144, y=64..112 -> cols 7..8, rows 4..6) + nightstand (col 9)
    bed = fh.crop(8 * 16, 7 * 16, 32, 48)
    paste(bed, 32, 48, 112, 64)
    nstand = fh.crop(10 * 16, 7 * 16, 16, 32)
    paste(nstand, 16, 32, 144, 68)

    # 6. Warm exit doorway mat at bottom center (col=4..5 -> x=72, y=112)
    for y in range(114, 126):
        for x in range(66, 94):
            if y in (114, 125) or x in (66, 93):
                out[y * W + x] = (92, 46, 20, 255)
            elif (x + y) & 1:
                out[y * W + x] = (182, 74, 52, 255)
            else:
                out[y * W + x] = (162, 58, 40, 255)

    # 7. Crisp dark-brown timber border frame along outer edges
    rim = (64, 32, 14, 255)
    for x in range(W):
        out[x] = rim
        out[(H - 1) * W + x] = rim
    for y in range(H):
        out[y * W] = rim
        out[y * W + (W - 1)] = rim
    return out


def _paste_rgba(out, W, H, src_rgba, sw, sh, dx, dy, opaque=False):
    for y in range(sh):
        oy = dy + y
        if oy < 0 or oy >= H:
            continue
        for x in range(sw):
            ox = dx + x
            if ox < 0 or ox >= W:
                continue
            r, g, b, a = src_rgba[y * sw + x]
            if opaque or a >= 128:
                out[oy * W + ox] = (r, g, b, 255)


def compose_coop_room(ct: Sheet):
    """Compose a warm 160x128 (10x8 tiles) Stardew Coop interior from coopTiles..png."""
    W, H = 160, 128
    out = [(42, 26, 16, 255)] * (W * H)

    # 1. Warm horizontal wood plank floor across whole room (y=32..128)
    plank = ct.crop(0, 208, 48, 16)
    for y in range(32, H, 16):
        for x in range(0, W, 48):
            _paste_rgba(out, W, H, plank, 48, 16, x, y, opaque=True)

    # 2. Vertical wood wall paneling across top 2 rows (y=0..32) + top beam
    wall = ct.crop(48, 96, 16, 32)
    for x in range(0, W, 16):
        _paste_rgba(out, W, H, wall, 16, 32, x, 0, opaque=True)

    # 3. Two sunlit coop windows on back wall
    win = ct.crop(0, 96, 16, 16)
    _paste_rgba(out, W, H, win, 16, 16, 12, 8)
    _paste_rgba(out, W, H, win, 16, 16, 132, 8)

    # 4. Real wooden hay trough rail along back wall (x=32..128, y=22..38 -> rx=2..7, ry=1..2)
    rail = ct.crop(16, 192, 48, 16)
    _paste_rgba(out, W, H, rail, 48, 16, 32, 22)
    _paste_rgba(out, W, H, rail, 48, 16, 80, 22)

    # 5. Cozy golden hay pile on left floor & rolled hay bale / water bowl on right
    hay_pile = ct.crop(16, 48, 48, 48)
    _paste_rgba(out, W, H, hay_pile, 48, 48, 10, 42)
    bale = ct.crop(0, 128, 16, 16)
    _paste_rgba(out, W, H, bale, 16, 16, 136, 44)
    bowl = ct.crop(16, 224, 16, 16)
    _paste_rgba(out, W, H, bowl, 16, 16, 134, 88)

    # 6. Warm exit doorway mat at bottom center (x=66..94, y=114..126)
    for y in range(114, 126):
        for x in range(66, 94):
            if y in (114, 125) or x in (66, 93):
                out[y * W + x] = (92, 46, 20, 255)
            elif (x + y) & 1:
                out[y * W + x] = (182, 74, 52, 255)
            else:
                out[y * W + x] = (162, 58, 40, 255)

    # 7. Crisp dark timber border frame
    rim = (64, 32, 14, 255)
    for x in range(W):
        out[x] = rim
        out[(H - 1) * W + x] = rim
    for y in range(H):
        out[y * W] = rim
        out[y * W + (W - 1)] = rim
    return out


def compose_mine_room(mine: Sheet):
    """Compose a 160x128 (10x8 tiles) Stardew Mine floor from Maps/Mines/mine..png."""
    W, H = 160, 128
    out = [(24, 20, 26, 255)] * (W * H)

    # 1. Pebbled brown cavern dirt floor across y=24..128
    dirt = mine.crop(144, 128, 48, 32)
    for y in range(24, H, 32):
        for x in range(0, W, 48):
            _paste_rgba(out, W, H, dirt, 48, 32, x, y, opaque=True)

    # 2. Solid stone cavern rock wall across top (y=0..28) + jagged overhang
    rock_wall = mine.crop(144, 80, 48, 32)
    for x in range(0, W, 48):
        _paste_rgba(out, W, H, rock_wall, 48, 32, x, -4, opaque=True)

    # 3. Real Elevator door centered at x=72..88, y=0..28 (matches rx=4..5, ry<=2 hitbox!)
    elv = mine.crop(0, 80, 16, 48)
    # Trim cleanly to top 30 px so door base sits right on floor seam y=28
    elv_top = elv[0:16 * 28]
    _paste_rgba(out, W, H, elv_top, 16, 28, 72, 0)
    # Small elevator stone threshold
    _paste_rgba(out, W, H, mine.crop(0, 118, 16, 10), 16, 10, 72, 24)

    # 4. Two glowing wall lanterns flanking the elevator!
    lantern = mine.crop(16, 96, 16, 16)
    _paste_rgba(out, W, H, lantern, 16, 16, 36, 7)
    _paste_rgba(out, W, H, lantern, 16, 16, 108, 7)

    # 5. Subtle side cavern stone rims
    rim_l = mine.crop(144, 80, 8, 32)
    for y in range(24, H, 32):
        _paste_rgba(out, W, H, rim_l, 8, 32, 0, y, opaque=True)
        _paste_rgba(out, W, H, rim_l, 8, 32, W - 8, y, opaque=True)

    # 6. Warm timber exit threshold mat at bottom center
    for y in range(114, 126):
        for x in range(64, 96):
            if y in (114, 125) or x in (64, 95):
                out[y * W + x] = (52, 34, 22, 255)
            else:
                out[y * W + x] = (128, 82, 46, 255) if ((y - 114) % 4 != 0) else (92, 54, 28, 255)

    rim = (28, 20, 24, 255)
    for x in range(W):
        out[x] = rim
        out[(H - 1) * W + x] = rim
    for y in range(H):
        out[y * W] = rim
        out[y * W + (W - 1)] = rim
    return out


def compose_mine_arch(mine: Sheet):
    """Compose a crisp 64x56 outdoor Mine Cave Entrance arch from mine..png."""
    W, H = 64, 56
    out = [(0, 0, 0, 0)] * (W * H)

    # Rounded boulder cliff backing (using solid center stone cavern rock!)
    rock = mine.crop(144, 80, 48, 32)
    _paste_rgba(out, W, H, rock, 48, 32, 8, 8, opaque=True)
    _paste_rgba(out, W, H, rock, 48, 32, 8, 24, opaque=True)
    # Mirror inner stone band slightly onto left/right edges for a thick natural rock arch
    _paste_rgba(out, W, H, mine.crop(152, 80, 8, 32), 8, 32, 4, 12, opaque=True)
    _paste_rgba(out, W, H, mine.crop(152, 80, 8, 32), 8, 32, 4, 24, opaque=True)
    _paste_rgba(out, W, H, mine.crop(176, 80, 8, 32), 8, 32, 52, 12, opaque=True)
    _paste_rgba(out, W, H, mine.crop(176, 80, 8, 32), 8, 32, 52, 24, opaque=True)
    # Symmetrically round upper boulder silhouette so it blends into grass!
    for y in range(H):
        for x in range(W):
            if y < 8 or x < 4 or x >= W - 4:
                out[y * W + x] = (0, 0, 0, 0)
    for (cx, cy) in [(14, 18), (49, 18)]:
        for y in range(8, 18):
            for x in range(4, 60):
                if (x < 14 or x >= 50) and (x - cx) ** 2 + (y - cy) ** 2 > 100:
                    out[y * W + x] = (0, 0, 0, 0)

    # Dark cavern entrance rim & timber tunnel posts from mine..png (32,128,32,48)
    arch = mine.crop(32, 128, 32, 48)
    _paste_rgba(out, W, H, arch, 32, 48, 16, 8)
    # Open the inner doorway shadow so it reads as an inviting enterable mine tunnel!
    for y in range(20, 54):
        for x in range(22, 42):
            if y < 23:
                out[y * W + x] = (18, 14, 22, 255)
            elif x < 24 or x >= 40:
                out[y * W + x] = (34, 26, 36, 255)
            else:
                out[y * W + x] = (16, 12, 20, 255)
    # Full glowing lantern hanging cleanly centered above the mine doorway!
    lantern = mine.crop(19, 98, 10, 12)
    _paste_rgba(out, W, H, lantern, 10, 12, 27, 9)
    # Dark stone outline along base
    for x in range(6, W - 6):
        out[(H - 1) * W + x] = (38, 28, 22, 255)
    return out


def compose_gh_room(ghi: Sheet):
    """Compose a sunlit 160x128 (10x8 tiles) Greenhouse interior matching 8x6 crop plot."""
    W, H = 160, 128
    out = [(42, 68, 48, 255)] * (W * H)

    # 1. Warm vertical wood paneling border around whole room
    wood = ghi.crop(0, 296, 16, 32)
    for y in range(0, H, 32):
        for x in range(0, W, 16):
            _paste_rgba(out, W, H, wood, 16, 32, x, y, opaque=True)

    # 2. Sunlit arched glass panels along top wall (y=0..18)
    glass_strip = ghi.crop(0, 256, 160, 32)
    # Crop bottom 18px of glass panes showing sunlit reflections + sill!
    _paste_rgba(out, W, H, glass_strip[160 * 14:160 * 32], 160, 18, 0, 0, opaque=True)

    # 3. Framed wooden planting bed rim matching exact interactive 8x6 plot (x=16..144, y=16..112)!
    frame_col = (104, 58, 28, 255)
    hi_col = (156, 98, 52, 255)
    sh_col = (68, 36, 18, 255)
    for y in range(13, 115):
        for x in range(13, 147):
            if 16 <= x < 144 and 16 <= y < 112:
                continue
            if y == 13 or x == 13 or y == 114 or x == 146:
                out[y * W + x] = sh_col
            elif y == 14 or x == 14:
                out[y * W + x] = hi_col
            else:
                out[y * W + x] = frame_col

    # 4. Rich warm sandy loam soil inside planting bed (x=16..144, y=16..112)
    # Use pure interior sandy bed tile from GreenHouseInterior..png (128,376,16,16)
    sand = ghi.crop(128, 376, 16, 16)
    for y in range(16, 112, 16):
        for x in range(16, 144, 16):
            _paste_rgba(out, W, H, sand, 16, 16, x, y, opaque=True)

    # 5. Subtle 16x16 soil grid seams so each planting tile reads cleanly
    for gy in range(16, 112, 16):
        for x in range(16, 144):
            r, g, b, _ = out[gy * W + x]
            out[gy * W + x] = (max(0, r - 22), max(0, g - 18), max(0, b - 14), 255)
    for gx in range(16, 144, 16):
        for y in range(16, 112):
            r, g, b, _ = out[y * W + gx]
            out[y * W + gx] = (max(0, r - 22), max(0, g - 18), max(0, b - 14), 255)

    # 6. Warm terracotta exit mat at bottom center
    for y in range(114, 126):
        for x in range(66, 94):
            if y in (114, 125) or x in (66, 93):
                out[y * W + x] = (92, 46, 20, 255)
            elif (x + y) & 1:
                out[y * W + x] = (182, 92, 56, 255)
            else:
                out[y * W + x] = (158, 74, 44, 255)

    rim = (64, 38, 18, 255)
    for x in range(W):
        out[x] = rim
        out[(H - 1) * W + x] = rim
    for y in range(H):
        out[y * W] = rim
        out[y * W + (W - 1)] = rim
    return out


def tint_slime_green(px):
    """Tint grayscale Green Slime..png frame into bright glossy Stardew green."""
    out = []
    for r, g, b, a in px:
        if a < 128:
            out.append((0, 0, 0, 0))
            continue
        v = (r + g + b) // 3
        if v < 65:
            out.append((22, 68, 32, 255))
        elif v > 215:
            out.append((210, 255, 214, 255))
        else:
            nr = min(255, (v * 78) // 200)
            ng = min(255, (v * 228) // 200)
            nb = min(255, (v * 108) // 200)
            out.append((nr, ng, nb, 255))
    return out


def main():
    if len(sys.argv) < 2:
        print("Usage: python3 tools/pack_moonlight.py \"MoonLight Valley\" [out_header] [preview_png]")
        sys.exit(1)

    root = pathlib.Path(sys.argv[1])
    out_h = pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else pathlib.Path("main/generated_assets.h")
    preview_path = pathlib.Path(sys.argv[3]) if len(sys.argv) > 3 else None

    spring = Sheet(root / "spring_outdoorsTileSheet..png")
    flooring = Sheet(root / "TerrainFeatures" / "Flooring..png")
    hoe = Sheet(root / "TerrainFeatures" / "hoeDirt..png")
    tree1 = Sheet(root / "TerrainFeatures" / "tree1_spring..png")
    houses = Sheet(root / "Buildings" / "houses..png")
    fence = Sheet(root / "LooseSprites" / "Fence1..png")
    crops = Sheet(root / "TileSheets" / "crops..png")
    craft = Sheet(root / "TileSheets" / "Craftables..png")
    f_base = Sheet(root / "Characters" / "Farmer" / "farmer_base..png")
    f_hair = Sheet(root / "Characters" / "Farmer" / "hairstyles..png")
    f_shirts = Sheet(root / "Characters" / "Farmer" / "shirts..png")
    f_hats = Sheet(root / "Characters" / "Farmer" / "hats..png")
    chicken = Sheet(root / "Animals" / "White Chicken..png")
    emotes = Sheet(root / "TileSheets" / "emotes..png")
    objs = Sheet(root / "Maps" / "springobjects..png")
    fh_tiles = Sheet(root / "farmhouse_tiles..png")

    # 1. Base 16x16 terrain tiles + 4 seasonal variants (Spring, Summer, Fall, Winter)
    spring_grass_a = spring.crop(0 * 16, 7 * 16, 16, 16)
    spring_grass_b = spring.crop(1 * 16, 6 * 16, 16, 16)
    path_tile = flooring.crop(80, 16, 16, 16)
    spring_soil_raw = spring.crop(3 * 16, 6 * 16, 16, 16)
    water0 = spring.crop(8 * 16, 13 * 16, 16, 16)
    water1 = spring.crop(9 * 16, 13 * 16, 16, 16)

    # Summer: REAL summer_outdoorsTileSheet..png + tree1_summer..png (zero fake tinting!)
    summer_sh = Sheet(root / "Maps" / "summer_outdoorsTileSheet..png")
    summer_grass_a = summer_sh.crop(0 * 16, 7 * 16, 16, 16)
    summer_grass_b = summer_sh.crop(1 * 16, 6 * 16, 16, 16)
    summer_soil_raw = summer_sh.crop(3 * 16, 6 * 16, 16, 16)
    summer_water0 = summer_sh.crop(8 * 16, 13 * 16, 16, 16)
    summer_water1 = summer_sh.crop(9 * 16, 13 * 16, 16, 16)

    # Fall: REAL fall_outdoorsTileSheet..png + tree1_fall..png
    fall_sh = Sheet(root / "Maps" / "fall_outdoorsTileSheet..png")
    fall_grass_a = fall_sh.crop(0 * 16, 7 * 16, 16, 16)
    fall_grass_b = fall_sh.crop(1 * 16, 6 * 16, 16, 16)
    fall_soil_raw = fall_sh.crop(3 * 16, 6 * 16, 16, 16)
    fall_water0 = fall_sh.crop(8 * 16, 13 * 16, 16, 16)
    fall_water1 = fall_sh.crop(9 * 16, 13 * 16, 16, 16)

    # Winter: REAL winter_outdoorsTileSheet..png + TerrainFeatures/hoeDirtSnow..png
    # Soften untitled winter soil from harsh cyan (199,255,255) to cozy pale snow (236,249,254)
    # so only hoed tiles reveal icy blue hoeDirtSnow..png!
    winter_sh = Sheet(root / "Maps" / "winter_outdoorsTileSheet..png")
    hoe_snow = Sheet(root / "TerrainFeatures" / "hoeDirtSnow..png")
    winter_grass_a = winter_sh.crop(0 * 16, 7 * 16, 16, 16)
    winter_grass_b = winter_sh.crop(4 * 16, 10 * 16, 16, 16)  # seamless white snow pebble tuft
    def soften_winter_snow(tile):
        out = []
        for r, g, b, a in tile:
            if a < 128:
                out.append((0, 0, 0, 0))
            else:
                # Gently lift cyan/blue tint toward crisp soft snow while preserving curved shadow depth!
                nr = min(255, int(r * 0.42 + 253 * 0.58))
                ng = min(255, int(g * 0.60 + 252 * 0.40))
                nb = min(255, int(b * 0.72 + 254 * 0.28))
                out.append((nr, ng, nb, 255))
        return out
    winter_soil_raw = soften_winter_snow(winter_sh.crop(3 * 16, 6 * 16, 16, 16))
    # Keep genuine icy cyan base underneath hoeDirtSnow..png so hoed tiles contrast cleanly!
    winter_hoe_base = winter_sh.crop(3 * 16, 6 * 16, 16, 16)
    winter_water0 = winter_sh.crop(8 * 16, 13 * 16, 16, 16)
    winter_water1 = winter_sh.crop(9 * 16, 13 * 16, 16, 16)

    def tint_tile(tile, r_mul, g_mul, b_mul):
        out = []
        for r, g, b, a in tile:
            if a < 128:
                out.append((0, 0, 0, 0))
            else:
                out.append((min(255, int(r * r_mul)), min(255, int(g * g_mul)), min(255, int(b * b_mul)), 255))
        return out

    grass_a = spring_grass_a
    grass_b = spring_grass_b
    soil_raw = spring_soil_raw
    soil_dry = alpha_over(soil_raw, hoe.crop(0 * 16, 0 * 16, 16, 16))
    soil_wet = alpha_over(soil_raw, hoe.crop(4 * 16, 0 * 16, 16, 16))

    season_terrains = [
        [spring_grass_a, spring_grass_b, path_tile, spring_soil_raw, soil_dry, soil_wet, water0, water1],
        [summer_grass_a, summer_grass_b, path_tile, summer_soil_raw,
         alpha_over(summer_soil_raw, hoe.crop(0 * 16, 0 * 16, 16, 16)),
         alpha_over(summer_soil_raw, hoe.crop(4 * 16, 0 * 16, 16, 16)), summer_water0, summer_water1],
        [fall_grass_a, fall_grass_b, path_tile, fall_soil_raw,
         alpha_over(fall_soil_raw, hoe.crop(0 * 16, 0 * 16, 16, 16)),
         alpha_over(fall_soil_raw, hoe.crop(4 * 16, 0 * 16, 16, 16)), fall_water0, fall_water1],
        [winter_grass_a, winter_grass_b, path_tile, winter_soil_raw,
         alpha_over(winter_soil_raw, hoe_snow.crop(0 * 16, 0 * 16, 16, 16)),
         alpha_over(winter_soil_raw, tint_tile(hoe_snow.crop(0 * 16, 0 * 16, 16, 16), 0.72, 0.80, 0.92)),
         winter_water0, winter_water1],
    ]

    # 2. Multi-tile hero sprites + 4 seasonal oak trees
    house_rgba = houses.crop(16, 0, 144, 144)
    house_lit_px = find_house_window_mask(house_rgba, 144, 144)
    tree_rgba = tree1.crop(0, 0, 48, 84)
    season_trees = [
        tree_rgba,
        Sheet(root / "TerrainFeatures" / "tree1_summer..png").crop(0, 0, 48, 84),
        Sheet(root / "TerrainFeatures" / "tree1_fall..png").crop(0, 0, 48, 84),
        Sheet(root / "TerrainFeatures" / "tree1_winter..png").crop(0, 0, 48, 84),
    ]
    # v20.5: Maple (tree2) & Pine (tree3, evergreen in Summer!) for authentic wild Day 1 farm!
    season_maple = [
        Sheet(root / "TerrainFeatures" / f"tree2_{sn}..png").crop(0, 0, 48, 84)
        for sn in ("spring", "summer", "fall", "winter")
    ]
    season_pine = [
        Sheet(root / "TerrainFeatures" / f"tree3_{sn}..png").crop(0, 0, 48, 84)
        for sn in ("spring", "spring", "fall", "winter")
    ]
    season_stumps = [
        tree1.crop(32, 96, 16, 32),
        Sheet(root / "TerrainFeatures" / "tree1_summer..png").crop(32, 96, 16, 32),
        Sheet(root / "TerrainFeatures" / "tree1_fall..png").crop(32, 96, 16, 32),
        Sheet(root / "TerrainFeatures" / "tree1_winter..png").crop(32, 96, 16, 32),
    ]
    ship_bin = spring.crop(12 * 16, 14 * 16, 32, 32)  # wooden Stardew shipping bin (32x32)
    fence_post = fence.crop(16, 64, 16, 32)  # rustic wooden fence with horizontal rails (16x32)
    scarecrow = craft.crop(0, 32, 16, 32)  # classic Stardew scarecrow (16x32)
    seed_barrel = craft.crop(7 * 16, 32, 16, 32)  # wooden keg/barrel crate for seed stand (16x32)

    # 3. Crops (16x32 each, 5 crops x 4 stages: seed, sprout, leafy, ripe)
    # Parsnip: y=0, cols 0,2,4,5
    # Cauliflower: y=32, cols 0,2,4,6
    # Berry (Cranberry): y=320, cols 8,10,12,14
    # Melon: y=96, cols 8,10,12,14
    # Pumpkin: y=288, cols 0,2,4,6
    crop_specs = [
        ("parsnip", 0,   [0, 2, 4, 5]),
        ("cauli",   32,  [0, 2, 4, 6]),
        ("berry",   320, [8, 10, 12, 14]),
        ("melon",   96,  [8, 10, 12, 14]),
        ("pumpkin", 288, [0, 2, 4, 6]),
    ]
    crop_frames = []
    for _, cy, cols in crop_specs:
        for c in cols:
            crop_frames.append(crops.crop(c * 16, cy, 16, 32))

    # 3b. Mini 16x16 icons for the Stardew toolbar slots (bottom half of ripe crops!)
    crop_icons = [
        crop_frames[3][16 * 16:],           # Parsnip
        crop_frames[7][16 * 16:],           # Cauli
        crop_frames[11][12 * 16:28 * 16],   # Berry
        crop_frames[15][14 * 16:30 * 16],   # Melon
        crop_frames[19][14 * 16:30 * 16],   # Pumpkin
    ]

    # 4. Farmer composite (16x32 x 6: Down0, Down1, Up0, Up1, Right0, Right1)
    # farmer_base..png rows (32px tall):
    # row 0 (y=0): down idle/walk0, col 1 walk1
    # row 1 (y=32): right idle/walk0, col 1 walk1
    # row 2 (y=64): up idle/walk0, col 1 walk1
    farmer_frames = [
        build_farmer_frame(f_base, f_hair, f_shirts, f_hats, 0, 0, 0, 0, 0, 0, 0, -4),  # Down0
        build_farmer_frame(f_base, f_hair, f_shirts, f_hats, 1, 0, 0, 0, 1, 0, 0, -3),  # Down1
        build_farmer_frame(f_base, f_hair, f_shirts, f_hats, 0, 2, 0, 4, 0, 3, 3, -4),  # Up0
        build_farmer_frame(f_base, f_hair, f_shirts, f_hats, 1, 2, 0, 4, 1, 3, 3, -3),  # Up1
        build_farmer_frame(f_base, f_hair, f_shirts, f_hats, 0, 1, 0, 2, 0, 1, 1, -4),  # Side0
        build_farmer_frame(f_base, f_hair, f_shirts, f_hats, 1, 1, 0, 2, 1, 1, 1, -3),  # Side1
    ]

    # 5. Cute wandering white chicken (16x16 x 4: down0, down1, right0, right1)
    chicken_frames = [
        chicken.crop(0, 0, 16, 16),
        chicken.crop(16, 0, 16, 16),
        chicken.crop(0, 16, 16, 16),
        chicken.crop(16, 16, 16, 16),
    ]

    # 6. 16-entry auto-tiling hoeDirt lookup (4-bit mask: N=1, E=2, S=4, W=8)
    # Verified directly from hoedirt_grid.png (left 4x4 dry, right 4x4 wet).
    mask_to_cell = {
        0:  (0, 0), 4:  (0, 1), 5:  (0, 2), 1:  (0, 3),
        6:  (1, 0), 14: (2, 0), 12: (3, 0),
        7:  (1, 1), 15: (2, 1), 13: (3, 1),
        3:  (1, 2), 11: (2, 2), 9:  (3, 2),
        2:  (1, 3), 10: (2, 3), 8:  (3, 3),
    }
    hoe_dry16 = []
    hoe_wet16 = []
    season_hoe_dry_flat = []
    season_hoe_wet_flat = []
    season_soils = [spring_soil_raw, summer_soil_raw, fall_soil_raw, winter_hoe_base]
    for s_idx, s_soil in enumerate(season_soils):
        for m in range(16):
            cx, cy = mask_to_cell[m]
            if s_idx == 3:
                d_ov = hoe_snow.crop(cx * 16, cy * 16, 16, 16)
                w_ov = tint_tile(d_ov, 0.72, 0.80, 0.92)
            else:
                d_ov = hoe.crop(cx * 16, cy * 16, 16, 16)
                w_ov = hoe.crop((cx + 4) * 16, cy * 16, 16, 16)
            dt = alpha_over(s_soil, d_ov)
            wt = alpha_over(s_soil, w_ov)
            if s_idx == 0:
                hoe_dry16.append(dt)
                hoe_wet16.append(wt)
            season_hoe_dry_flat.extend(to_rgb565be_list(dt))
            season_hoe_wet_flat.extend(to_rgb565be_list(wt))

    # v20.7: Authentic 4-season organic curved Soil-to-Grass/Snow border tiles (cols 0..2, rows 8..10!)
    # Bitmask: N=1, E=2, S=4, W=8 (1 = neighbor IS soil area; 0 = neighbor IS grass/snow)
    edge_sheets = [spring, summer_sh, fall_sh, winter_sh]
    edge_soils = [spring_soil_raw, summer_soil_raw, fall_soil_raw, winter_soil_raw]
    season_soil_edge_flat = []
    for s_idx, esh in enumerate(edge_sheets):
        nw = esh.crop(0 * 16, 8 * 16, 16, 16)
        n_ = esh.crop(1 * 16, 8 * 16, 16, 16)
        ne = esh.crop(2 * 16, 8 * 16, 16, 16)
        w_ = esh.crop(0 * 16, 9 * 16, 16, 16)
        e_ = esh.crop(2 * 16, 9 * 16, 16, 16)
        sw = esh.crop(0 * 16, 10 * 16, 16, 16)
        s_ = esh.crop(1 * 16, 10 * 16, 16, 16)
        se = esh.crop(2 * 16, 10 * 16, 16, 16)
        if s_idx == 3:
            nw, n_, ne = soften_winter_snow(nw), soften_winter_snow(n_), soften_winter_snow(ne)
            w_, e_ = soften_winter_snow(w_), soften_winter_snow(e_)
            sw, s_, se = soften_winter_snow(sw), soften_winter_snow(s_), soften_winter_snow(se)
        direct = {6: nw, 14: n_, 12: ne, 7: w_, 15: edge_soils[s_idx], 13: e_, 3: sw, 11: s_, 9: se}
        for m in range(16):
            if m in direct:
                tile = direct[m]
            else:
                # Composite missing outer edges cleanly for narrow strips/corners
                tile = list(edge_soils[s_idx])
                if not (m & 1):  # missing N
                    for y in range(6):
                        for x in range(16):
                            tile[y * 16 + x] = n_[y * 16 + x]
                if not (m & 4):  # missing S
                    for y in range(10, 16):
                        for x in range(16):
                            tile[y * 16 + x] = s_[y * 16 + x]
                if not (m & 8):  # missing W
                    for y in range(16):
                        for x in range(6):
                            tile[y * 16 + x] = w_[y * 16 + x]
                if not (m & 2):  # missing E
                    for y in range(16):
                        for x in range(10, 16):
                            tile[y * 16 + x] = e_[y * 16 + x]
            season_soil_edge_flat.extend(to_rgb565be_list(tile))

    # 7. Heart emote, White Egg, Milk, Fish (4), Quality Sprinkler & White Cow (4x 32x32)
    heart_emote = emotes.crop(0 * 16, 5 * 16, 16, 16)
    egg_icon = objs.crop(8 * 16, 7 * 16, 16, 16)
    obj_cols = objs.w // 16
    def obj_tile(idx):
        return objs.crop((idx % obj_cols) * 16, (idx // obj_cols) * 16, 16, 16)
    milk_icon = obj_tile(184)
    sprinkler_icon = obj_tile(621)
    fish_icons = [obj_tile(142), obj_tile(130), obj_tile(136), obj_tile(128)] # Carp, Tuna, Bass, Puffer
    cow_sh = Sheet(root / "Animals" / "White Cow..png")
    cow_frames = [
        cow_sh.crop(0, 0, 32, 32),   # down0
        cow_sh.crop(32, 0, 32, 32),  # down1
        cow_sh.crop(0, 32, 32, 32),  # right0
        cow_sh.crop(32, 32, 32, 32), # right1
    ]
    # Phase 1: Layered Character Creator assets (pixel-accurate Boy/Girl bodies, shirt-matched sleeves, 12 hairs, 12 shirts, 7 hats)
    f_girl = Sheet(root / "Characters" / "Farmer" / "farmer_girl_base..png")
    # Frame defs: (col, row, view_dir) -> Down0, Down1, Up0, Up1, Right0, Right1
    f_frame_defs = [
        (0, 0, 0), (1, 0, 0),
        (0, 2, 1), (1, 2, 1),
        (0, 1, 2), (1, 1, 2),
    ]
    # Exact Stardew chin/neck split Y per frame (from raw sheet bounds — zero chopped chins!)
    # Boy base is 1px higher than Girl base; frame 1 (walk step) is 1px lower than frame 0.
    boy_cuts  = [15, 16, 14, 15, 15, 16]
    girl_cuts = [16, 17, 15, 16, 16, 17]

    # Sleeve sentinel RGB565 keys (replaces hardcoded maroon in raw_arms so C++ tints sleeves to MATCH each shirt!)
    sleeve_src_keys = [rgb565be(74, 12, 6), rgb565be(112, 23, 24), rgb565be(142, 31, 12)]
    sleeve_map_rgba = {
        (74, 12, 6):    (74, 12, 6, 255),
        (112, 23, 24):  (112, 23, 24, 255),
        (142, 31, 12):  (142, 31, 12, 255),
        (61, 17, 35):   (74, 12, 6, 255),   # dark sleeve outline on back/sides
        (91, 31, 36):   (112, 23, 24, 255),
        (119, 41, 26):  (112, 23, 24, 255),
        (173, 71, 27):  (142, 31, 12, 255),
    }

    def extract_body_parts(base_sh: Sheet, cuts, head_shift0: int, torso_shift0: int, is_girl: bool):
        bodies = []
        arms_out = []
        # Ground both genders at consistent cozy Stardew height (frame 0 eyes land at y=13..15, frame 1 bobs +1px)
        for fi, (bc, br, _vd) in enumerate(f_frame_defs):
            bob = fi & 1
            cut = cuts[fi]
            raw_body = base_sh.crop(bc * 16, br * 32, 16, 32)
            raw_arms = base_sh.crop((bc + 6) * 16, br * 32, 16, 32)
            # Keep exact 3 sleeve keys untouched (only remap non-skin sleeve tones to the 3 keys)
            clean_arms = []
            for p in raw_arms:
                if p[3] < 128:
                    clean_arms.append((0, 0, 0, 0))
                elif p[:3] in ((107, 0, 58), (224, 107, 101), (249, 174, 137)):
                    clean_arms.append(p) # Hand skin!
                elif p[:3] in sleeve_map_rgba:
                    clean_arms.append(sleeve_map_rgba[p[:3]])
                else:
                    # Fallback sleeve shade by luminance
                    lum = (p[0] + p[1] + p[2]) // 3
                    clean_arms.append((74, 12, 6, 255) if lum < 60 else ((112, 23, 24, 255) if lum < 110 else (142, 31, 12, 255)))

            boots = [(0, 0, 0, 0)] * (16 * 32)
            torso = [(0, 0, 0, 0)] * (16 * 32)
            head  = [(0, 0, 0, 0)] * (16 * 32)
            for y in range(32):
                for x in range(16):
                    p = raw_body[y * 16 + x]
                    if p[3] < 128:
                        continue
                    if y >= 26:
                        boots[y * 16 + x] = p
                    elif cut <= y <= 22:
                        # On torso, keep neck/chest skin clean; side/back shadow matches sleeve key later
                        torso[y * 16 + x] = p
                    elif y < cut:
                        head[y * 16 + x] = p

            # Shift torso & head cleanly with zero double-bob (raw sheet ALREADY shifts frame 1 down +1px!)
            b_can = [(0, 0, 0, 0)] * (16 * 32)
            b_can = alpha_over(b_can, boots)
            # Align torso bottom snug above pants/boots (girl is 1px lower in raw sheet, so shift 1px less!)
            t_dy = torso_shift0 - bob # keep shoulders steady relative to boots; head bounces cleanly!
            h_dy = head_shift0 # head retains natural 1px walk bounce from raw sheet!
            b_can = alpha_over(b_can, shift_sprite(torso, 16, 32, 0, t_dy))
            b_can = alpha_over(b_can, shift_sprite(head, 16, 32, 0, h_dy))
            bodies.append(b_can)
            arms_out.append(shift_sprite(clean_arms, 16, 32, 0, t_dy))
        return bodies, arms_out

    # BOY: Down0 eyes=10..12 + 3 => 13..15, neck=14+3=17, torso=15..22 + 2 => 17..24
    # GIRL: Down0 eyes=11..13 + 2 => 13..15, neck=15+2=17, torso=16..22 + 1 => 17..23
    body_m, arms_m = extract_body_parts(f_base, boy_cuts, 3, 2, False)
    body_f, arms_f = extract_body_parts(f_girl, girl_cuts, 2, 1, True)

    hair_defs = [
        (0, 0), (1, 0), (2, 0), (3, 0), (4, 0), (7, 0),
        (0, 6), (1, 6), (4, 6), (6, 6), (1, 12), (6, 12),
    ]
    hair_flat = []
    for hc, hr in hair_defs:
        for dy in (0, 4, 2): # Down, Up, Right (matching kFarmerFrames order!)
            hair_flat.extend(to_rgb565be_list(f_hair.crop(hc * 16, (hr + dy) * 16, 16, 16)))

    shirt_defs = [
        (0, 0), (1, 0), (2, 0), (3, 0), (5, 0), (6, 0),
        (7, 0), (8, 0), (10, 0), (11, 0), (6, 1), (11, 1),
    ]
    shirt_flat = []
    shirt_sleeve_cols = []
    for sc, sr in shirt_defs:
        front = f_shirts.crop(sc * 8, sr * 32, 8, 8)
        # Sample shoulder/flannel color from top-left sleeve area of the shirt (fallback mid-body)
        samples = [front[y * 8 + x] for y in (1, 2, 3) for x in (1, 2, 5, 6) if front[y * 8 + x][3] >= 128]
        # Exclude dark outline pixels when picking representative sleeve dye
        bright = [p for p in samples if p[0] + p[1] + p[2] > 90]
        pick = bright[0] if bright else (samples[0] if samples else (180, 72, 64, 255))
        shirt_sleeve_cols.append(rgb565be(pick[0], pick[1], pick[2]))
        for dy in (0, 24, 8): # Down, Up, Right
            shirt_flat.extend(to_rgb565be_list(f_shirts.crop(sc * 8, sr * 32 + dy, 8, 8)))

    hat_defs = [
        (4, 0), (0, 0), (2, 0), (1, 0), (3, 0), (5, 0), (3, 1),
    ] # index 0 in UI = None, 1..7 map to hat_defs[idx-1]
    hat_flat = []
    for hc, hr in hat_defs:
        for dy in (0, 60, 20): # Down, Up, Right
            hat_flat.extend(to_rgb565be_list(f_hats.crop(hc * 20, hr * 80 + dy, 20, 20)))

    # Canonical skin RGB565 keys (exact colors in farmer_base/girl_base)
    skin_src_keys = [rgb565be(107, 0, 58), rgb565be(224, 107, 101), rgb565be(249, 174, 137)]
    skin_ramps = [
        [(107, 0, 58),   (224, 107, 101), (249, 174, 137)], # Fair peach
        [(108, 42, 46),  (214, 138, 104), (244, 198, 162)], # Warm light
        [(98, 44, 24),   (194, 122, 82),  (230, 168, 124)], # Tan
        [(84, 34, 20),   (168, 98, 56),   (204, 138, 92)],  # Honey
        [(62, 24, 18),   (126, 70, 44),   (164, 102, 68)],  # Cocoa
        [(112, 48, 72),  (222, 164, 178), (250, 214, 222)], # Rosy porcelain
    ]
    hair_colors = [
        (118, 72, 42),   # Chestnut
        (168, 64, 38),   # Auburn
        (232, 192, 88),  # Blonde
        (54, 42, 46),    # Espresso
        (232, 118, 158), # Rose Pink
        (82, 162, 232),  # Sky Blue
        (92, 202, 154),  # Mint
        (206, 212, 224), # Silver
    ]
    pants_ramps = [
        [(28, 48, 102),  (48, 90, 168),   (70, 120, 206)],  # Classic Blue
        [(34, 34, 68),   (56, 56, 112),   (86, 86, 152)],   # Indigo
        [(26, 62, 44),   (44, 104, 72),   (72, 146, 104)],  # Forest
        [(92, 72, 42),   (138, 110, 68),  (178, 146, 98)],  # Khaki
        [(76, 36, 78),   (118, 58, 122),  (162, 92, 168)],  # Plum
        [(36, 38, 44),   (64, 68, 76),    (98, 102, 114)],  # Charcoal
    ]

    body_m_flat, arms_m_flat, body_f_flat, arms_f_flat = [], [], [], []
    for t in body_m: body_m_flat.extend(to_rgb565be_list(t))
    for t in arms_m: arms_m_flat.extend(to_rgb565be_list(t))
    for t in body_f: body_f_flat.extend(to_rgb565be_list(t))
    for t in arms_f: arms_f_flat.extend(to_rgb565be_list(t))

    # Phase 2: Expanded Ranch Animals (4 chicken breeds, duck, rabbit, brown cow, sheep, goat, pig, horse)
    def crop_small4(fname):
        sh = Sheet(root / "Animals" / fname)
        return [sh.crop(0, 0, 16, 16), sh.crop(16, 0, 16, 16), sh.crop(0, 16, 16, 16), sh.crop(16, 16, 16, 16)]
    def crop_big4(fname):
        sh = Sheet(root / "Animals" / fname)
        return [sh.crop(0, 0, 32, 32), sh.crop(32, 0, 32, 32), sh.crop(0, 32, 32, 32), sh.crop(32, 32, 32, 32)]

    chick_breeds_flat = []
    for fn in ["White Chicken..png", "Brown Chicken..png", "Blue Chicken..png", "Void Chicken..png"]:
        for t in crop_small4(fn):
            chick_breeds_flat.extend(to_rgb565be_list(t))
    duck_flat = []
    for t in crop_small4("Duck..png"): duck_flat.extend(to_rgb565be_list(t))
    rabbit_flat = []
    for t in crop_small4("Rabbit..png"): rabbit_flat.extend(to_rgb565be_list(t))
    cow_brown_flat = []
    for t in crop_big4("Brown Cow..png"): cow_brown_flat.extend(to_rgb565be_list(t))
    sheep_flat = []
    for t in crop_big4("Sheep..png"): sheep_flat.extend(to_rgb565be_list(t))
    goat_flat = []
    for t in crop_big4("Goat..png"): goat_flat.extend(to_rgb565be_list(t))
    pig_flat = []
    for t in crop_big4("Pig..png"): pig_flat.extend(to_rgb565be_list(t))
    horse_sh = Sheet(root / "Animals" / "horse..png")
    horse_flat = []
    for c in range(3):
        horse_flat.extend(to_rgb565be_list(horse_sh.crop(c * 32, 32, 32, 32)))
    cat_sh = Sheet(root / "Animals" / "cat..png")
    dog_sh = Sheet(root / "Animals" / "dog..png")
    cat_frames = [
        cat_sh.crop(32, 160, 32, 32), # sit front
        cat_sh.crop(0, 32, 32, 32),   # walk0 right
        cat_sh.crop(32, 32, 32, 32),  # walk1 right
    ]
    dog_frames = [
        dog_sh.crop(96, 160, 32, 32), # sit front
        dog_sh.crop(0, 32, 32, 32),   # walk0 right
        dog_sh.crop(32, 32, 32, 32),  # walk1 right
    ]

    # Phase 3: 4-Season Pelican Town Plaza (320x176 x 4), 4 NPCs (4x4x16x32), 4 Portraits (48x48)
    TOWN_W, TOWN_H = 320, 176
    town_bg_flat = []
    town_preview_list = []
    for s_idx, sname in enumerate(["spring", "summer", "fall", "winter"]):
        tsh = Sheet(root / "Maps" / f"{sname}_town..png")
        grass_t = season_terrains[s_idx][0]
        cobble_t = tsh.crop(80, 448, 16, 16)
        can = [(0, 0, 0, 255)] * (TOWN_W * TOWN_H)
        def tblit(src, sw_t, sh_t, dx, dy, skip_bg=True):
            for yy_i in range(sh_t):
                yy = dy + yy_i
                if yy < 0 or yy >= TOWN_H: continue
                for xx_i in range(sw_t):
                    xx = dx + xx_i
                    if xx < 0 or xx >= TOWN_W: continue
                    p = src[yy_i * sw_t + xx_i]
                    if skip_bg and p[3] < 128: continue
                    can[yy * TOWN_W + xx] = (p[0], p[1], p[2], 255)
        for ty_t in range(0, TOWN_H, 16):
            for tx_t in range(0, TOWN_W, 16):
                tblit(grass_t, 16, 16, tx_t, ty_t, False)
        # Wide cobblestone plaza walkway
        for ty_t in range(96, TOWN_H, 16):
            for tx_t in range(0, TOWN_W, 16):
                tblit(cobble_t, 16, 16, tx_t, ty_t, False)
        # Brick plaza circle centered cleanly under the fountain!
        tblit(tsh.crop(420, 416, 92, 92), 92, 92, 114, 90, True)
        # Iconic shops (1:1 Stardew pixels!)
        tblit(tsh.crop(80, 178, 156, 144), 156, 144, 6, -34, True)     # Pierre's General Store
        tblit(tsh.crop(238, 178, 114, 144), 114, 144, 198, -34, True)  # Stardrop Saloon
        # Pelican Town Fountain neatly scaled to 56x56 centered between shops!
        fnt = tsh.crop(256, 512, 80, 82)
        fnt_s = [fnt[((y * 82) // 56) * 80 + (x * 80) // 56] for y in range(56) for x in range(56)]
        tblit(fnt_s, 56, 56, 132, 102, True)
        # Warm glowing street lamps (clear of fountain & doorways!)
        tblit(tsh.crop(176, 448, 16, 64), 16, 64, 174, 42, True)
        tblit(tsh.crop(176, 448, 16, 64), 16, 64, 298, 92, True)
        # Wooden bench + seasonal flower pots + notice box
        tblit(tsh.crop(32, 148, 40, 22), 40, 22, 14, 146, True)
        tblit(tsh.crop(360, 16, 44, 34), 44, 34, 240, 140, True)
        town_preview_list.append(can)
        town_bg_flat.extend(to_rgb565be_list(can))

    town_npc_flat = []
    town_port_flat = []
    for nname in ["Pierre", "Robin", "Marnie", "Lewis"]:
        nsh = Sheet(root / "Characters" / f"{nname}..png")
        for cx, cy in [(0, 0), (16, 0), (0, 32), (16, 32)]: # down0, down1, right0, right1
            town_npc_flat.extend(to_rgb565be_list(nsh.crop(cx, cy, 16, 32)))
        psh = Sheet(root / "Portraits" / f"{nname}..png")
        raw_p = psh.crop(0, 0, 64, 64)
        p48 = [raw_p[((y * 64) // 48) * 64 + (x * 64) // 48] for y in range(48) for x in range(48)]
        town_port_flat.extend(to_rgb565be_list(p48))

    # 8. Composed cozy farmhouse interior (160x128)
    interior_rgba = compose_interior(fh_tiles)

    # 8b. v20.3: Real Stardew buildings, room interiors, mine ladder & green slime!
    coop_ext_rgba = Sheet(root / "Buildings" / "Coop..png").crop(0, 0, 96, 112)
    silo_ext_rgba = Sheet(root / "Buildings" / "Silo..png").crop(0, 0, 48, 128)
    b_houses = Sheet(root / "Buildings" / "houses..png")
    gh_broken_rgba = b_houses.crop(160, 34, 112, 126)
    gh_fixed_rgba = b_houses.crop(160, 160, 112, 160)
    ct_sheet = Sheet(root / "Maps" / "coopTiles..png")
    coop_room_rgba = compose_coop_room(ct_sheet)
    mine_sheet = Sheet(root / "Maps" / "Mines" / "mine..png")
    mine_room_rgba = compose_mine_room(mine_sheet)
    mine_arch_rgba = compose_mine_arch(mine_sheet)
    mine_ladder_rgba = mine_sheet.crop(208, 160, 16, 16)
    ghi_sheet = Sheet(root / "Maps" / "GreenHouseInterior..png")
    gh_room_rgba = compose_gh_room(ghi_sheet)
    slime_sh = Sheet(root / "Characters" / "Monsters" / "Green Slime..png")
    slime_flat = []
    for cx in (0, 32):
        slime_flat.extend(to_rgb565be_list(tint_slime_green(slime_sh.crop(cx, 8, 16, 16))))

    # 9. Original Stardew clock widget background (72x64 from Cursors..png x=333, y=432; excludes neighbor sprite at x>=405)
    cursors = Sheet(root / "LooseSprites" / "Cursors..png")
    clock_bg = cursors.crop(333, 432, 72, 64)
    # Clear rows 57..63 to eliminate stray neighbor icon tops below the gold bar!
    for y in range(57, 64):
        for x in range(72):
            clock_bg[y * 72 + x] = (0, 0, 0, 0)

    # 9b. v20.4 Audit: 100% Authentic MoonLight Valley sprites replacing ALL remaining procedural drawings!
    weapons_sh = Sheet(root / "TileSheets" / "weapons..png")
    boulder_rgba = obj_tile(450)
    mine_ore_nodes_flat = []
    for oid in (751, 290, 764):  # Copper, Iron, Gold ore nodes
        mine_ore_nodes_flat.extend(to_rgb565be_list(obj_tile(oid)))
    crab_pot_rgba = obj_tile(710)
    forage_flat = []
    for fid in (20, 402, 404, 414):  # Spring Leek, Summer Sweet Pea, Fall Mushroom, Winter Crystal Fruit
        forage_flat.extend(to_rgb565be_list(obj_tile(fid)))
    # Authentic metallic Golden Egg tinted from real egg_176 sprite (preserves exact shading/outline!)
    golden_egg_rgba = []
    for r, g, b, a in egg_icon:
        if a < 128:
            golden_egg_rgba.append((0, 0, 0, 0))
        else:
            v = (r + g + b) // 3
            if v < 90:
                golden_egg_rgba.append((124, 72, 16, 255))
            elif v > 225:
                golden_egg_rgba.append((255, 248, 172, 255))
            else:
                golden_egg_rgba.append((min(255, int(v * 1.12)), min(255, int(v * 0.88)), min(255, int(v * 0.22)), 255))
    furnace_lit_rgba = craft.crop(96, 32, 16, 32)
    keg_rgba = craft.crop(64, 32, 16, 32)
    sword_rgba = weapons_sh.crop(16, 0, 16, 16)
    hay_tuft_rgba = ct_sheet.crop(20, 56, 16, 10)
    weather_icons_flat = []
    for wx in (341, 365, 401):  # Sun, Rain Umbrella, Snow
        weather_icons_flat.extend(to_rgb565be_list(cursors.crop(wx, 421, 12, 8)))
    season_icons_flat = []
    for si in range(4):  # Spring, Summer, Fall, Winter
        season_icons_flat.extend(to_rgb565be_list(cursors.crop(406, 441 + si * 8, 12, 8)))
    farm_map_icons_flat = []
    for fi in range(4):  # Standard, Riverland, Forest, Hill-top
        farm_map_icons_flat.extend(to_rgb565be_list(cursors.crop(fi * 22, 324, 22, 20)))
    quest_bang_rgba = cursors.crop(401, 496, 10, 16)
    mini_heart_rgba = cursors.crop(211, 428, 7, 6)
    season_stumps_flat = []
    for stp in season_stumps:
        season_stumps_flat.extend(to_rgb565be_list(stp))

    # v20.5: Wild Day 1 overgrown farm debris & lush seasonal grass tufts!
    season_maple_flat = []
    for tr in season_maple:
        season_maple_flat.extend(to_rgb565be_list(tr))
    season_pine_flat = []
    for tr in season_pine:
        season_pine_flat.extend(to_rgb565be_list(tr))
    grass_sh = Sheet(root / "TerrainFeatures" / "grass..png")
    grass_tufts_flat = []
    for s_idx in range(4):
        for col in (0, 1):
            gt = grass_sh.crop(col * 15, s_idx * 20, 15, 20)
            if s_idx == 3:
                # Subtle frost dusting on Winter grass tufts
                gt = [(min(255, int(r * 0.85 + 36)), min(255, int(g * 0.90 + 38)), min(255, int(b * 1.05 + 48)), 255)
                      if a >= 128 else (0, 0, 0, 0) for r, g, b, a in gt]
            grass_tufts_flat.extend(to_rgb565be_list(gt))
    weeds_flat = []
    for wid in (674, 675, 679):  # Spring/Summer green x2, Fall amber
        weeds_flat.extend(to_rgb565be_list(obj_tile(wid)))
    # Slot 3: lightly frosted Winter weed derived from #674
    w_win = [(min(255, int(r * 0.72 + 78)), min(255, int(g * 0.78 + 82)), min(255, int(b * 0.96 + 98)), 255)
             if a >= 128 else (0, 0, 0, 0) for r, g, b, a in obj_tile(674)]
    weeds_flat.extend(to_rgb565be_list(w_win))
    twigs_flat = []
    for tid in (294, 295):  # Fallen branches
        twigs_flat.extend(to_rgb565be_list(obj_tile(tid)))
    stones_flat = []
    for sid in (343, 450):  # 3-pebble cluster & classic farm rock
        stones_flat.extend(to_rgb565be_list(obj_tile(sid)))

    # 10. Original Stardew Watering Can + full 5-tool Day 1 set (Axe, Hoe, WaterCan, Pickaxe, Scythe!)
    tools = Sheet(root / "TileSheets" / "tools..png")
    water_can_icon = tools.crop(32, 224, 16, 16)
    tool_icons_flat = []
    for tx_i, ty_i in [(80, 160), (80, 32), (32, 224), (80, 96)]:  # Axe, Hoe, WaterCan, Pickaxe
        tool_icons_flat.extend(to_rgb565be_list(tools.crop(tx_i, ty_i, 16, 16)))
    tool_icons_flat.extend(to_rgb565be_list(weapons_sh.crop(112, 80, 16, 16)))  # Scythe

    # 11. Original Stardew bitmap font (font_colored..png: ASCII 32..126, 8x16 cells, 1-bit + width)
    font_sh = Sheet(root / "LooseSprites" / "font_colored..png")
    font_bits = []
    font_widths = []
    for code in range(32, 127):
        idx = code - 32
        ch = chr(code)
        if ch == ' ':
            font_bits.extend([0] * 16)
            font_widths.append(3)
            continue
        if ch == '+':
            # Override Joja icon at ASCII 43 with crisp 5x5 '+' aligned to baseline
            rows16 = [0] * 16
            rows16[7]  = 0b00100000
            rows16[8]  = 0b00100000
            rows16[9]  = 0b11111000
            rows16[10] = 0b00100000
            rows16[11] = 0b00100000
            font_bits.extend(rows16)
            font_widths.append(5)
            continue
        col, row = idx % 16, idx // 16
        cell = font_sh.crop(col * 8, row * 16, 8, 16)
        # Align digits down +2px and colon +1px so all baselines meet uppercase/lowercase nicely!
        dy = 2 if ('0' <= ch <= '9') else (1 if ch == ':' else 0)
        raw_rows = [0] * 16
        min_x, max_x = 8, -1
        for y in range(16):
            sy = y - dy
            if sy < 0 or sy >= 16:
                continue
            b = 0
            for x in range(8):
                r, g, bl, a = cell[sy * 8 + x]
                if a >= 128 and (r + g + bl) > 200:
                    b |= (0x80 >> x)
                    min_x = min(min_x, x)
                    max_x = max(max_x, x)
            raw_rows[y] = b
        if max_x < min_x:
            font_bits.extend([0] * 16)
            font_widths.append(3)
        else:
            # Left-shift glyph so its leftmost pixel sits at bit 7 for proportional kerning!
            shifted = [((row_b << min_x) & 0xFF) for row_b in raw_rows]
            font_bits.extend(shifted)
            font_widths.append(max_x - min_x + 1)

    # Emit header
    base_tiles = [grass_a, grass_b, path_tile, soil_raw, soil_dry, soil_wet, water0, water1]
    base_flat = []
    for t in base_tiles:
        base_flat.extend(to_rgb565be_list(t))

    season_terrain_flat = []
    for st in season_terrains:
        for t in st:
            season_terrain_flat.extend(to_rgb565be_list(t))

    season_tree_flat = []
    for tr in season_trees:
        season_tree_flat.extend(to_rgb565be_list(tr))

    crop_flat = []
    for t in crop_frames:
        crop_flat.extend(to_rgb565be_list(t))

    icon_flat = []
    for t in crop_icons:
        icon_flat.extend(to_rgb565be_list(t))

    farmer_flat = []
    for t in farmer_frames:
        farmer_flat.extend(to_rgb565be_list(t))

    chicken_flat = []
    for t in chicken_frames:
        chicken_flat.extend(to_rgb565be_list(t))

    cow_flat = []
    for t in cow_frames:
        cow_flat.extend(to_rgb565be_list(t))
    cat_flat = []
    for t in cat_frames:
        cat_flat.extend(to_rgb565be_list(t))
    dog_flat = []
    for t in dog_frames:
        dog_flat.extend(to_rgb565be_list(t))
    fish_flat = []
    for t in fish_icons:
        fish_flat.extend(to_rgb565be_list(t))

    hoe_dry_flat = []
    for t in hoe_dry16:
        hoe_dry_flat.extend(to_rgb565be_list(t))

    hoe_wet_flat = []
    for t in hoe_wet16:
        hoe_wet_flat.extend(to_rgb565be_list(t))

    # Pack lit window coordinates as compact (x, y) uint8 pairs
    win_xy = []
    for x, y in house_lit_px:
        win_xy.append(f"{{{x},{y}}}")

    font_hex = []
    for i in range(0, len(font_bits), 16):
        font_hex.append("    " + ",".join(f"0x{b:02X}" for b in font_bits[i:i + 16]) + ",")
    fw_str = "    " + ",".join(str(w) for w in font_widths)

    parts = [
        "#pragma once",
        "#include <cstdint>",
        "// Auto-generated locally by tools/pack_moonlight.py (gitignored)",
        "namespace mv_assets {",
        "constexpr int kTerrainCount = 8, kSeasonCount = 4;",
        format_array("kTerrain16", base_flat),
        format_array("kSeasonTerrain16", season_terrain_flat),
        "constexpr int kHouseW = 144, kHouseH = 144;",
        format_array("kHouse", to_rgb565be_list(house_rgba)),
        f"constexpr int kHouseLitCount = {len(house_lit_px)};",
        "struct WinPx { uint8_t x, y; };",
        f"static constexpr WinPx kHouseLitPx[{max(1, len(house_lit_px))}] = {{",
        "    " + (",".join(win_xy) if win_xy else "{0,0}"),
        "};",
        "constexpr int kTreeW = 48, kTreeH = 84;",
        format_array("kTree", to_rgb565be_list(tree_rgba)),
        format_array("kSeasonTree", season_tree_flat),
        "constexpr int kShipBinW = 32, kShipBinH = 32;",
        format_array("kShipBin", to_rgb565be_list(ship_bin)),
        "constexpr int kTallW = 16, kTallH = 32;",
        format_array("kFence", to_rgb565be_list(fence_post)),
        format_array("kScarecrow", to_rgb565be_list(scarecrow)),
        format_array("kSeedCrate", to_rgb565be_list(seed_barrel)),
        "constexpr int kCropKindCount = 5, kCropFrames = 20; // 5 crops x 4 stages",
        format_array("kCrops", crop_flat),
        "constexpr int kCropIconCount = 5; // 16x16 toolbar icons",
        format_array("kCropIcons", icon_flat),
        "constexpr int kFarmerFrames = 6; // down0/1, up0/1, right0/1",
        format_array("kFarmer", farmer_flat),
        "constexpr int kChickenFrames = 4; // down0/1, right0/1",
        format_array("kChicken", chicken_flat),
        "constexpr int kHoeAutoCount = 16; // 4-bit N=1 E=2 S=4 W=8",
        format_array("kHoeDry16", hoe_dry_flat),
        format_array("kHoeWet16", hoe_wet_flat),
        format_array("kSeasonHoeDry16", season_hoe_dry_flat),
        format_array("kSeasonHoeWet16", season_hoe_wet_flat),
        "// v20.7: 4-season organic curved Soil-to-Grass/Snow border tiles",
        format_array("kSeasonSoilEdge16", season_soil_edge_flat),
        "// v20.4: Full MoonLight Valley authentic objects & seasonal icons",
        format_array("kSeasonStump", season_stumps_flat),
        format_array("kBoulder", to_rgb565be_list(boulder_rgba)),
        format_array("kMineOreNodes", mine_ore_nodes_flat),
        format_array("kCrabPot", to_rgb565be_list(crab_pot_rgba)),
        format_array("kForageIcons", forage_flat),
        format_array("kGoldenEgg", to_rgb565be_list(golden_egg_rgba)),
        format_array("kFurnaceLit", to_rgb565be_list(furnace_lit_rgba)),
        format_array("kKeg", to_rgb565be_list(keg_rgba)),
        format_array("kSword", to_rgb565be_list(sword_rgba)),
        "constexpr int kHayTuftW = 16, kHayTuftH = 10;",
        format_array("kHayTuft", to_rgb565be_list(hay_tuft_rgba)),
        "constexpr int kMiniIconW = 12, kMiniIconH = 8;",
        format_array("kWeatherIcons", weather_icons_flat),
        format_array("kSeasonIcons", season_icons_flat),
        "constexpr int kFarmMapIconW = 22, kFarmMapIconH = 20;",
        format_array("kFarmMapIcons", farm_map_icons_flat),
        "constexpr int kQuestBangW = 10, kQuestBangH = 16;",
        format_array("kQuestBang", to_rgb565be_list(quest_bang_rgba)),
        "constexpr int kMiniHeartW = 7, kMiniHeartH = 6;",
        format_array("kMiniHeart", to_rgb565be_list(mini_heart_rgba)),
        "// v20.5: Overgrown Day 1 trees (Maple/Pine), grass tufts & farm debris",
        format_array("kSeasonMaple", season_maple_flat),
        format_array("kSeasonPine", season_pine_flat),
        "constexpr int kGrassTuftW = 15, kGrassTuftH = 20;",
        format_array("kGrassTufts", grass_tufts_flat),
        format_array("kWeeds", weeds_flat),
        format_array("kTwigs", twigs_flat),
        format_array("kStones", stones_flat),
        format_array("kHeartEmote", to_rgb565be_list(heart_emote)),
        format_array("kEgg", to_rgb565be_list(egg_icon)),
        format_array("kMilk", to_rgb565be_list(milk_icon)),
        format_array("kSprinkler", to_rgb565be_list(sprinkler_icon)),
        "constexpr int kFishIconCount = 4;",
        format_array("kFishIcons", fish_flat),
        "constexpr int kCowW = 32, kCowH = 32, kCowFrames = 4;",
        format_array("kCow", cow_flat),
        "constexpr int kPetFrames = 3; // sit, walk0, walk1 (32x32)",
        format_array("kCat", cat_flat),
        format_array("kDog", dog_flat),
        "// Phase 1: Layered Character Creator assets",
        "constexpr int kSkinCount = 6, kHairStyleCount = 12, kHairColorCount = 8, kShirtCount = 12, kHatAssetCount = 7, kPantsCount = 6;",
        format_array("kSkinSrcKeys", skin_src_keys),
        format_array("kSleeveSrcKeys", sleeve_src_keys),
        format_array("kShirtSleeveCols", shirt_sleeve_cols),
        format_array("kSkinRamps", [rgb565be(*c) for ramp in skin_ramps for c in ramp]),
        format_array("kHairColors", [rgb565be(*c) for c in hair_colors]),
        format_array("kPantsRamps", [rgb565be(*c) for ramp in pants_ramps for c in ramp]),
        format_array("kFarmerBodyM", body_m_flat),
        format_array("kFarmerArmsM", arms_m_flat),
        format_array("kFarmerBodyF", body_f_flat),
        format_array("kFarmerArmsF", arms_f_flat),
        format_array("kHairStyles", hair_flat),
        format_array("kShirts", shirt_flat),
        format_array("kHats", hat_flat),
        "// Phase 2: Expanded Ranch Animals",
        "constexpr int kChickenBreedCount = 4; // White, Brown, Blue, Void",
        format_array("kChickenBreeds", chick_breeds_flat),
        format_array("kDuck", duck_flat),
        format_array("kRabbit", rabbit_flat),
        format_array("kCowBrown", cow_brown_flat),
        format_array("kSheep", sheep_flat),
        format_array("kGoat", goat_flat),
        format_array("kPig", pig_flat),
        "constexpr int kHorseFrames = 3;",
        format_array("kHorse", horse_flat),
        "constexpr int kInteriorW = 160, kInteriorH = 128;",
        format_array("kInterior", to_rgb565be_list(interior_rgba)),
        "// v20.3: Real Stardew buildings, interiors & mine slime",
        "constexpr int kCoopW = 96, kCoopH = 112;",
        format_array("kCoop", to_rgb565be_list(coop_ext_rgba)),
        "constexpr int kSiloW = 48, kSiloH = 128;",
        format_array("kSilo", to_rgb565be_list(silo_ext_rgba)),
        "constexpr int kGhExtW = 112, kGhBrokenH = 126, kGhFixedH = 160;",
        format_array("kGhBroken", to_rgb565be_list(gh_broken_rgba)),
        format_array("kGhFixed", to_rgb565be_list(gh_fixed_rgba)),
        "constexpr int kMineArchW = 64, kMineArchH = 56;",
        format_array("kMineArch", to_rgb565be_list(mine_arch_rgba)),
        "constexpr int kCoopRoomW = 160, kCoopRoomH = 128;",
        format_array("kCoopRoom", to_rgb565be_list(coop_room_rgba)),
        "constexpr int kMineRoomW = 160, kMineRoomH = 128;",
        format_array("kMineRoom", to_rgb565be_list(mine_room_rgba)),
        "constexpr int kMineLadderSz = 16;",
        format_array("kMineLadder", to_rgb565be_list(mine_ladder_rgba)),
        "constexpr int kGhRoomW = 160, kGhRoomH = 128;",
        format_array("kGhRoom", to_rgb565be_list(gh_room_rgba)),
        "constexpr int kSlimeSz = 16, kSlimeFrames = 2;",
        format_array("kGreenSlime", slime_flat),
        "// Phase 3: 4-Season Pelican Town Plaza, 4 NPCs & 48x48 Portraits",
        "constexpr int kTownW = 320, kTownH = 176, kTownNpcCount = 4, kPortraitSz = 48;",
        format_array("kTownBg", town_bg_flat),
        format_array("kTownNpcs", town_npc_flat),
        format_array("kTownPortraits", town_port_flat),
        "constexpr int kClockW = 72, kClockH = 64;",
        format_array("kClockBg", to_rgb565be_list(clock_bg)),
        "static constexpr uint8_t kClockDigitCx[8] = {19,25,31,37,43,49,55,61};",
        format_array("kWaterCanIcon", to_rgb565be_list(water_can_icon)),
        "constexpr int kToolIconCount = 5; // Axe, Hoe, WaterCan, Pickaxe, Scythe",
        format_array("kToolIcons", tool_icons_flat),
        "constexpr int kFontFirst = 32, kFontCount = 95, kFontH = 16;",
        "static constexpr uint8_t kStardewFontW[kFontCount] = {\n" + fw_str + "\n};",
        "static constexpr uint8_t kStardewFont[kFontCount * kFontH] = {\n" + "\n".join(font_hex) + "\n};",
        "} // namespace mv_assets",
    ]
    out_h.parent.mkdir(parents=True, exist_ok=True)
    out_h.write_text("\n\n".join(parts) + "\n")

    total_bytes = (
        len(base_flat) + len(season_terrain_flat) + len(season_tree_flat) + 144 * 144 + 48 * 84 + 32 * 32
        + 3 * 16 * 32 + len(crop_flat) + len(icon_flat) + len(farmer_flat) + len(chicken_flat)
        + len(hoe_dry_flat) + len(hoe_wet_flat) + 256 + 256 + 256 + 256 + len(fish_flat) + len(cow_flat) + len(cat_flat) + len(dog_flat)
        + len(body_m_flat) + len(arms_m_flat) + len(body_f_flat) + len(arms_f_flat)
        + len(hair_flat) + len(shirt_flat) + len(hat_flat)
        + len(chick_breeds_flat) + len(duck_flat) + len(rabbit_flat)
        + len(cow_brown_flat) + len(sheep_flat) + len(goat_flat) + len(pig_flat) + len(horse_flat)
        + len(town_bg_flat) + len(town_npc_flat) + len(town_port_flat)
        + 160 * 128 + 72 * 64 + 256
        + 96 * 112 + 48 * 128 + 112 * 126 + 112 * 160 + 64 * 56
        + 3 * 160 * 128 + 16 * 16 + len(slime_flat)
        + len(season_hoe_dry_flat) + len(season_hoe_wet_flat) + len(season_stumps_flat)
        + 256 + len(mine_ore_nodes_flat) + 256 + len(forage_flat) + 256
        + 512 + 512 + 256 + 160 + len(weather_icons_flat) + len(season_icons_flat)
        + len(farm_map_icons_flat) + 160 + 42
        + len(season_maple_flat) + len(season_pine_flat) + len(grass_tufts_flat)
        + len(weeds_flat) + len(twigs_flat) + len(stones_flat)
        + len(tool_icons_flat) + len(season_soil_edge_flat)
    ) * 2 + len(font_bits) + len(font_widths)
    print(f"Wrote {out_h} (~{total_bytes} B Flash rodata, {len(house_lit_px)} glowing window pixels)")

    if preview_path is not None:
        pw, ph = 560, 290
        img = [(40, 46, 56, 255)] * (pw * ph)
        def put_scaled(rgba, sw, sh, ox, oy, scale=2):
            for y in range(sh):
                for x in range(sw):
                    r, g, b, a = rgba[y * sw + x]
                    if a < 128:
                        continue
                    for sy in range(scale):
                        for sx in range(scale):
                            pxx, pyy = ox + x * scale + sx, oy + y * scale + sy
                            if 0 <= pxx < pw and 0 <= pyy < ph:
                                img[pyy * pw + pxx] = (r, g, b, 255)
        # Terrain row
        for i, t in enumerate(base_tiles):
            put_scaled(t, 16, 16, 8 + i * 36, 8, 2)
        # Crops row
        for i, t in enumerate(crop_frames):
            put_scaled(t, 16, 32, 8 + i * 34, 50, 2)
        # Farmer row
        for i, t in enumerate(farmer_frames):
            put_scaled(t, 16, 32, 8 + i * 36, 124, 2)
        # Props + Chicken
        put_scaled(fence_post, 16, 32, 232, 124, 2)
        put_scaled(scarecrow, 16, 32, 270, 124, 2)
        put_scaled(seed_barrel, 16, 32, 308, 124, 2)
        put_scaled(ship_bin, 32, 32, 232, 200, 2)
        for i, t in enumerate(chicken_frames):
            put_scaled(t, 16, 16, 8 + i * 36, 200, 2)
        # Tree + mini 1x house + v3 heart/egg/interior preview
        put_scaled(tree_rgba, 48, 84, 490, 8, 1)
        put_scaled(house_rgba, 144, 144, 396, 126, 1)
        write_png(preview_path, pw, ph, img)
        v3_path = preview_path.with_name("v3_interior_preview.png")
        vw, vh = 400, 170
        vimg = [(32, 24, 20, 255)] * (vw * vh)
        def vput(rgba, sw, sh, ox, oy, scale=1):
            for y in range(sh):
                for x in range(sw):
                    r, g, b, a = rgba[y * sw + x]
                    if a < 128: continue
                    for sy in range(scale):
                        for sx in range(scale):
                            pxx, pyy = ox + x * scale + sx, oy + y * scale + sy
                            if 0 <= pxx < vw and 0 <= pyy < vh:
                                vimg[pyy * vw + pxx] = (r, g, b, 255)
        vput(interior_rgba, 160, 128, 10, 10, 1)
        vput(heart_emote, 16, 16, 190, 20, 2)
        vput(egg_icon, 16, 16, 232, 20, 2)
        # 3x3 auto-tiled wet field sample!
        grid_m = [[6, 14, 12], [7, 15, 13], [3, 11, 9]]
        for gy in range(3):
            for gx in range(3):
                vput(hoe_wet16[grid_m[gy][gx]], 16, 16, 190 + gx * 32, 64 + gy * 32, 2)
        vput(hoe_dry16[6], 16, 16, 300, 64, 2)
        vput(hoe_dry16[12], 16, 16, 332, 64, 2)
        vput(hoe_dry16[3], 16, 16, 300, 96, 2)
        vput(hoe_dry16[9], 16, 16, 332, 96, 2)
        write_png(v3_path, vw, vh, vimg)
        print(f"Wrote preview {preview_path} and {v3_path}")


if __name__ == "__main__":
    main()
