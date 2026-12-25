#include "sprites.h"
#include "co5300_raw.h"

#ifdef HAS_CUSTOM_SPRITES
#include "generated_sprites.h"
#endif

#include <cstring>

namespace farm {

namespace {

using raw_hw::rgb565be;

inline uint16_t p_be(uint8_t r, uint8_t g, uint8_t b)
{
    const uint16_t c = static_cast<uint16_t>(((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3));
    const uint16_t safe = (c == 0xF81Fu) ? 0xF81Eu : c;
    return static_cast<uint16_t>((safe >> 8) | (safe << 8));
}

inline void clear(uint16_t* t, uint16_t c = kTransparentBe)
{
    for (int i = 0; i < 256; ++i) t[i] = c;
}

inline void px(uint16_t* t, int x, int y, uint16_t c)
{
    if (x >= 0 && x < 16 && y >= 0 && y < 16) t[y * 16 + x] = c;
}

inline void rect(uint16_t* t, int x0, int y0, int w, int h, uint16_t c)
{
    for (int y = y0; y < y0 + h; ++y)
        for (int x = x0; x < x0 + w; ++x)
            px(t, x, y, c);
}

inline void hline(uint16_t* t, int x0, int x1, int y, uint16_t c)
{
    for (int x = x0; x <= x1; ++x) px(t, x, y, c);
}

inline void disc(uint16_t* t, int cx, int cy, int r, uint16_t c)
{
    for (int y = cy - r; y <= cy + r; ++y)
        for (int x = cx - r; x <= cx + r; ++x)
            if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r) px(t, x, y, c);
}

void build_grass(uint16_t* t, bool flowers)
{
    const uint16_t g0 = p_be(110, 178, 72);
    const uint16_t g1 = p_be(98, 162, 64);
    const uint16_t g2 = p_be(128, 196, 84);
    const uint16_t g3 = p_be(82, 138, 52);
    clear(t, g0);
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 16; ++x) {
            const uint32_t h = (x * 73u + y * 139u) & 15u;
            if (h == 0 || h == 7) px(t, x, y, g1);
            else if (h == 3) px(t, x, y, g2);
        }
    }
    // Cute grass tufts
    px(t, 3, 5, g3); px(t, 4, 4, g2); px(t, 5, 5, g3);
    px(t, 11, 12, g3); px(t, 12, 11, g2); px(t, 13, 12, g3);
    if (flowers) {
        const uint16_t w = p_be(252, 248, 224);
        const uint16_t y_col = p_be(248, 196, 62);
        const uint16_t p_col = p_be(244, 148, 176);
        px(t, 4, 10, w); px(t, 6, 10, w); px(t, 5, 9, w); px(t, 5, 11, w); px(t, 5, 10, y_col);
        px(t, 11, 4, p_col); px(t, 12, 3, p_col); px(t, 13, 4, p_col); px(t, 12, 5, p_col); px(t, 12, 4, y_col);
    }
}

void build_path(uint16_t* t)
{
    const uint16_t bg = p_be(146, 118, 86);
    const uint16_t s1 = p_be(196, 174, 142);
    const uint16_t s2 = p_be(176, 152, 120);
    const uint16_t hi = p_be(218, 198, 168);
    clear(t, bg);
    rect(t, 1, 1, 6, 6, s1); hline(t, 1, 6, 1, hi);
    rect(t, 8, 1, 7, 6, s2); hline(t, 8, 13, 1, s1);
    rect(t, 1, 8, 8, 7, s2); hline(t, 1, 7, 8, s1);
    rect(t, 10, 8, 5, 7, s1); hline(t, 10, 14, 8, hi);
}

void build_soil(uint16_t* t, int mode) // 0=raw, 1=tilled dry, 2=tilled wet
{
    if (mode == 0) {
        const uint16_t a = p_be(204, 158, 98);
        const uint16_t b = p_be(186, 138, 82);
        const uint16_t c = p_be(218, 174, 112);
        clear(t, a);
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 16; ++x)
                if (((x * 53 + y * 97) & 15) == 0) px(t, x, y, b);
                else if (((x * 31 + y * 67) & 15) == 5) px(t, x, y, c);
        return;
    }
    const uint16_t rim = mode == 2 ? p_be(86, 48, 28)  : p_be(162, 106, 56);
    const uint16_t top = mode == 2 ? p_be(108, 62, 36) : p_be(182, 122, 68);
    const uint16_t fur = mode == 2 ? p_be(68, 36, 20)  : p_be(134, 82, 42);
    const uint16_t hi  = mode == 2 ? p_be(132, 82, 52) : p_be(202, 142, 84);
    clear(t, mode == 2 ? p_be(78, 42, 24) : p_be(152, 98, 50));
    rect(t, 1, 1, 14, 14, top);
    hline(t, 2, 13, 1, hi);
    for (int fy = 3; fy <= 11; fy += 4) {
        hline(t, 2, 13, fy, fur);
        hline(t, 2, 13, fy + 1, rim);
    }
    if (mode == 2) {
        px(t, 4, 2, p_be(138, 168, 200));
        px(t, 11, 9, p_be(138, 168, 200));
    }
}

void build_water(uint16_t* t, int frame)
{
    const uint16_t w0 = p_be(54, 136, 206);
    const uint16_t w1 = p_be(72, 162, 224);
    const uint16_t hi = p_be(168, 222, 250);
    clear(t, w0);
    const int off = frame * 4;
    hline(t, (1 + off) & 15, ((1 + off) & 15) + 4, 4, w1);
    hline(t, (2 + off) & 15, ((2 + off) & 15) + 2, 4, hi);
    hline(t, (9 - off) & 15, ((9 - off) & 15) + 4, 10, w1);
    hline(t, (10 - off) & 15, ((10 - off) & 15) + 1, 10, hi);
    hline(t, (5 + off) & 15, ((5 + off) & 15) + 3, 13, w1);
}

void build_fence(uint16_t* t)
{
    clear(t);
    const uint16_t wd = p_be(158, 102, 54);
    const uint16_t hi = p_be(196, 138, 80);
    const uint16_t dk = p_be(98, 60, 30);
    // Horizontal rails
    rect(t, 0, 6, 16, 2, wd); hline(t, 0, 15, 6, hi);
    rect(t, 0, 10, 16, 2, wd); hline(t, 0, 15, 11, dk);
    // Center vertical post
    rect(t, 6, 3, 4, 12, wd);
    rect(t, 6, 3, 1, 12, hi);
    rect(t, 9, 3, 1, 12, dk);
    hline(t, 6, 9, 2, hi);
}

void build_tree(uint16_t* t)
{
    clear(t);
    const uint16_t tr  = p_be(118, 72, 36);
    const uint16_t td  = p_be(82, 48, 24);
    const uint16_t l0  = p_be(42, 106, 48);
    const uint16_t l1  = p_be(62, 146, 56);
    const uint16_t l2  = p_be(104, 186, 68);
    // Trunk
    rect(t, 6, 10, 4, 6, tr);
    rect(t, 9, 10, 1, 6, td);
    // Layered cozy canopy
    disc(t, 8, 6, 6, l0);
    disc(t, 7, 5, 5, l1);
    disc(t, 6, 4, 3, l2);
    px(t, 10, 3, l2); px(t, 11, 5, l1); px(t, 4, 7, l0);
}

void build_roof(uint16_t* t, bool right)
{
    const uint16_t r0 = p_be(168, 62, 48);
    const uint16_t r1 = p_be(206, 84, 62);
    const uint16_t r2 = p_be(128, 42, 34);
    const uint16_t hi = p_be(232, 118, 86);
    clear(t, r0);
    for (int y = 0; y < 16; ++y) {
        const bool ridge = (y == 1);
        const bool shadow = (y == 15 || (y & 3) == 3);
        for (int x = 0; x < 16; ++x) {
            uint16_t c = ridge ? hi : (shadow ? r2 : (((x + (y >> 2) * 2) & 3) == 0 ? r1 : r0));
            px(t, x, y, c);
        }
    }
    (void)right;
}

void build_wall(uint16_t* t)
{
    const uint16_t w0 = p_be(234, 210, 168);
    const uint16_t w1 = p_be(212, 184, 140);
    const uint16_t tm = p_be(112, 72, 42);
    clear(t, w0);
    for (int y = 0; y < 16; y += 4) hline(t, 0, 15, y, w1);
    rect(t, 0, 0, 2, 16, tm);
    rect(t, 14, 0, 2, 16, tm);
    hline(t, 0, 15, 14, tm);
    hline(t, 0, 15, 15, p_be(86, 56, 32));
}

void build_door(uint16_t* t)
{
    build_wall(t);
    const uint16_t d0 = p_be(138, 78, 38);
    const uint16_t d1 = p_be(96, 50, 24);
    const uint16_t knob = p_be(246, 204, 72);
    rect(t, 3, 2, 10, 14, d1);
    rect(t, 4, 3, 8, 13, d0);
    rect(t, 5, 5, 6, 4, p_be(118, 64, 30));
    rect(t, 5, 11, 6, 3, p_be(118, 64, 30));
    px(t, 10, 10, knob);
}

void build_window(uint16_t* t, bool night_glow)
{
    build_wall(t);
    const uint16_t frame = p_be(104, 62, 34);
    const uint16_t glass = night_glow ? p_be(255, 198, 74) : p_be(128, 192, 232);
    const uint16_t glint = night_glow ? p_be(255, 242, 180) : p_be(210, 240, 255);
    rect(t, 3, 3, 10, 9, frame);
    rect(t, 4, 4, 8, 7, glass);
    hline(t, 4, 11, 7, frame);
    for (int y = 4; y < 11; ++y) px(t, 8, y, frame);
    px(t, 5, 5, glint); px(t, 6, 5, glint);
}

void build_ship_bin(uint16_t* t)
{
    clear(t);
    const uint16_t b0 = p_be(164, 104, 52);
    const uint16_t b1 = p_be(116, 68, 32);
    const uint16_t hi = p_be(208, 142, 78);
    const uint16_t iron = p_be(92, 98, 112);
    rect(t, 2, 4, 12, 11, b1);
    rect(t, 3, 5, 10, 9, b0);
    rect(t, 1, 2, 14, 3, hi);
    hline(t, 2, 13, 9, b1);
    rect(t, 4, 3, 2, 3, iron);
    rect(t, 10, 3, 2, 3, iron);
    px(t, 7, 7, p_be(246, 206, 72)); px(t, 8, 7, p_be(246, 206, 72));
}

void build_seed_crate(uint16_t* t)
{
    clear(t);
    const uint16_t w0 = p_be(182, 132, 76);
    const uint16_t w1 = p_be(128, 86, 44);
    rect(t, 2, 7, 12, 8, w1);
    rect(t, 3, 8, 10, 6, w0);
    hline(t, 3, 12, 11, w1);
    // Colorful seed packets peeking out!
    rect(t, 3, 3, 3, 5, p_be(236, 224, 178)); px(t, 4, 5, p_be(100, 180, 64));
    rect(t, 7, 2, 3, 6, p_be(228, 240, 224)); px(t, 8, 4, p_be(250, 250, 250));
    rect(t, 11, 4, 3, 4, p_be(248, 212, 212)); px(t, 12, 5, p_be(230, 48, 56));
}

void build_crop(uint16_t* t, int kind, int stage)
{
    clear(t);
    if (stage == 0) {
        const uint16_t s = p_be(230, 200, 130);
        px(t, 5, 11, s); px(t, 9, 10, s); px(t, 7, 12, s); px(t, 11, 12, s); px(t, 6, 9, s);
        return;
    }
    const uint16_t lf0 = p_be(54, 138, 48);
    const uint16_t lf1 = p_be(98, 192, 68);
    if (stage == 1) {
        rect(t, 7, 10, 2, 3, lf0);
        px(t, 6, 9, lf1); px(t, 5, 8, lf1); px(t, 9, 9, lf1); px(t, 10, 8, lf1);
        return;
    }
    if (stage == 2) {
        rect(t, 7, 8, 2, 6, lf0);
        disc(t, 5, 7, 2, lf1); disc(t, 10, 7, 2, lf1); disc(t, 8, 5, 2, lf0);
        return;
    }
    // Stage 3: Ripe harvestable!
    if (kind == 0) { // Parsnip (cream root + leafy top)
        rect(t, 7, 3, 2, 5, lf0); px(t, 5, 3, lf1); px(t, 10, 3, lf1); px(t, 6, 4, lf1); px(t, 9, 4, lf1);
        disc(t, 8, 10, 3, p_be(242, 224, 168));
        rect(t, 6, 9, 4, 4, p_be(252, 240, 196));
        px(t, 8, 14, p_be(208, 178, 120));
    } else if (kind == 1) { // Cauliflower (plump white head + wide green leaves)
        disc(t, 5, 11, 3, lf0); disc(t, 11, 11, 3, lf0);
        disc(t, 8, 8, 4, p_be(224, 232, 212));
        disc(t, 7, 7, 3, p_be(252, 252, 246));
        px(t, 9, 9, p_be(196, 206, 186));
    } else { // Strawberry (bush + glowing red berries!)
        disc(t, 8, 8, 5, lf0);
        disc(t, 7, 7, 4, lf1);
        const uint16_t rd = p_be(238, 36, 48);
        const uint16_t rh = p_be(255, 128, 128);
        rect(t, 4, 9, 3, 3, rd); px(t, 5, 9, rh);
        rect(t, 9, 10, 3, 3, rd); px(t, 10, 10, rh);
        rect(t, 7, 5, 2, 3, rd); px(t, 7, 5, rh);
    }
}

void build_player(uint16_t* t, int dir, int step) // dir: 0=down, 1=up, 2=right
{
    clear(t);
    const uint16_t hat  = p_be(236, 192, 86);
    const uint16_t hrim = p_be(192, 140, 52);
    const uint16_t skin = p_be(246, 204, 168);
    const uint16_t hair = p_be(106, 62, 34);
    const uint16_t eye  = p_be(36, 28, 28);
    const uint16_t red  = p_be(214, 58, 58);
    const uint16_t den  = p_be(56, 108, 184);
    const uint16_t boot = p_be(86, 52, 30);

    // Straw hat
    hline(t, 4, 11, 1, hat);
    rect(t, 3, 2, 10, 2, hat);
    hline(t, 2, 13, 4, hrim);
    hline(t, 4, 11, 3, red);

    // Head
    rect(t, 4, 5, 8, 4, dir == 1 ? hair : skin);
    if (dir == 0) {
        px(t, 5, 6, eye); px(t, 10, 6, eye);
        px(t, 4, 5, hair); px(t, 11, 5, hair);
    } else if (dir == 2) {
        px(t, 10, 6, eye);
        rect(t, 4, 5, 3, 3, hair);
    }

    // Torso (red shirt + denim overalls)
    rect(t, 4, 9, 8, 4, den);
    rect(t, 3, 9, 2, 2, red);
    rect(t, 11, 9, 2, 2, red);
    if (dir == 0) { px(t, 6, 9, p_be(244, 204, 72)); px(t, 9, 9, p_be(244, 204, 72)); }

    // Boots (animated walk bob)
    const int lx = step ? 4 : 5;
    const int rx = step ? 10 : 9;
    rect(t, lx, 13, 2, 2, boot);
    rect(t, rx, step ? 12 : 13, 2, 2, boot);
}

} // namespace

void SpriteAtlas::init()
{
    build_grass(tiles_[static_cast<uint8_t>(SpriteId::GrassA)], false);
    build_grass(tiles_[static_cast<uint8_t>(SpriteId::GrassB)], true);
    build_path(tiles_[static_cast<uint8_t>(SpriteId::Path)]);
    build_soil(tiles_[static_cast<uint8_t>(SpriteId::SoilRaw)], 0);
    build_soil(tiles_[static_cast<uint8_t>(SpriteId::SoilTilled)], 1);
    build_soil(tiles_[static_cast<uint8_t>(SpriteId::SoilWet)], 2);
    build_water(tiles_[static_cast<uint8_t>(SpriteId::Water0)], 0);
    build_water(tiles_[static_cast<uint8_t>(SpriteId::Water1)], 1);

    build_fence(tiles_[static_cast<uint8_t>(SpriteId::Fence)]);
    build_tree(tiles_[static_cast<uint8_t>(SpriteId::Tree)]);
    build_roof(tiles_[static_cast<uint8_t>(SpriteId::RoofL)], false);
    build_roof(tiles_[static_cast<uint8_t>(SpriteId::RoofR)], true);
    build_wall(tiles_[static_cast<uint8_t>(SpriteId::Wall)]);
    build_door(tiles_[static_cast<uint8_t>(SpriteId::Door)]);
    build_ship_bin(tiles_[static_cast<uint8_t>(SpriteId::ShipBin)]);
    build_seed_crate(tiles_[static_cast<uint8_t>(SpriteId::SeedCrate)]);

    for (int st = 0; st < 4; ++st) {
        build_crop(tiles_[static_cast<uint8_t>(SpriteId::Parsnip0) + st], 0, st);
        build_crop(tiles_[static_cast<uint8_t>(SpriteId::Cauli0) + st],   1, st);
        build_crop(tiles_[static_cast<uint8_t>(SpriteId::Berry0) + st],   2, st);
    }

    build_player(tiles_[static_cast<uint8_t>(SpriteId::PlayerDown0)], 0, 0);
    build_player(tiles_[static_cast<uint8_t>(SpriteId::PlayerDown1)], 0, 1);
    build_player(tiles_[static_cast<uint8_t>(SpriteId::PlayerUp0)],   1, 0);
    build_player(tiles_[static_cast<uint8_t>(SpriteId::PlayerUp1)],   1, 1);
    build_player(tiles_[static_cast<uint8_t>(SpriteId::PlayerSide0)], 2, 0);
    build_player(tiles_[static_cast<uint8_t>(SpriteId::PlayerSide1)], 2, 1);
    build_window(tiles_[static_cast<uint8_t>(SpriteId::WindowDay)],   false);
    build_window(tiles_[static_cast<uint8_t>(SpriteId::WindowNight)], true);

#ifdef HAS_CUSTOM_SPRITES
    // Local user override sheet packed by tools/pack_sprites.py into main/generated_sprites.h!
    const int n = farm_custom_sprites::kTileCount < static_cast<int>(SpriteId::Count)
        ? farm_custom_sprites::kTileCount : static_cast<int>(SpriteId::Count);
    for (int i = 0; i < n; ++i) {
        std::memcpy(tiles_[i], farm_custom_sprites::kTiles + i * 256, 256 * sizeof(uint16_t));
    }
#endif
}

} // namespace farm
