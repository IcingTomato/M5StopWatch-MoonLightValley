#pragma once

#include <cstdint>

namespace farm {

constexpr int kSpriteSize = 16;
constexpr uint16_t kTransparentBe = 0x1FF8; // 0xF81F byte-swapped

enum class SpriteId : uint8_t {
    // Row 0: Terrain
    GrassA = 0,
    GrassB,
    Path,
    SoilRaw,
    SoilTilled,
    SoilWet,
    Water0,
    Water1,
    // Row 1: Props & Structures
    Fence = 8,
    Tree,
    RoofL,
    RoofR,
    Wall,
    Door,
    ShipBin,
    SeedCrate,
    // Row 2: Parsnip & Cauliflower
    Parsnip0 = 16,
    Parsnip1,
    Parsnip2,
    Parsnip3,
    Cauli0,
    Cauli1,
    Cauli2,
    Cauli3,
    // Row 3: Strawberry & Player
    Berry0 = 24,
    Berry1,
    Berry2,
    Berry3,
    PlayerDown0,
    PlayerDown1,
    PlayerUp0,
    PlayerSide0,
    // Row 4: Player Extra & Windows
    PlayerSide1 = 32,
    PlayerUp1,
    WindowDay,
    WindowNight,
    Count
};

class SpriteAtlas {
public:
    void init();
    const uint16_t* pixels(SpriteId id) const { return tiles_[static_cast<uint8_t>(id)]; }

private:
    uint16_t tiles_[static_cast<uint8_t>(SpriteId::Count)][kSpriteSize * kSpriteSize]{};
};

} // namespace farm
