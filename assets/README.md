# Local Sprite Pack Override Guide

Put your own `16×16`-grid PNG sprite sheet (RGBA) into `assets/local/sheet.png` (ignored by git so personal files stay local), then run:

```bash
python3 tools/pack_sprites.py assets/local/sheet.png
idf.py -DIDF_TARGET=esp32s3 -p /dev/cu.usbmodemXXXX flash
```

## Grid Layout (`16×16` px tiles, row-major 8 columns)

Each cell `(col, row)` maps to `SpriteId = row * 8 + col`:

- **Row 0 (Terrain)**
  - `(0,0)` Grass A, `(1,0)` Grass B (wildflowers), `(2,0)` Cobble Path, `(3,0)` Soil Untilled
  - `(4,0)` Soil Tilled Dry, `(5,0)` Soil Tilled Wet, `(6,0)` Water Frame 0, `(7,0)` Water Frame 1
- **Row 1 (Props & Structures)**
  - `(0,1)` Fence Post, `(1,1)` Tree Canopy/Trunk, `(2,1)` House Roof L, `(3,1)` House Roof R
  - `(4,1)` House Wall, `(5,1)` House Door, `(6,1)` Shipping Bin, `(7,1)` Seed Crate
- **Row 2 (Crops: Parsnip & Cauliflower)**
  - `(0,2)` Parsnip Seed, `(1,2)` Sprout, `(2,2)` Leafy, `(3,2)` Ripe Parsnip
  - `(4,2)` Cauli Seed, `(5,2)` Sprout, `(6,2)` Leafy, `(7,2)` Ripe Cauliflower
- **Row 3 (Crops: Strawberry & Player Idle/Walk)**
  - `(0,3)` Berry Seed, `(1,3)` Sprout, `(2,3)` Leafy, `(3,3)` Ripe Strawberry
  - `(4,3)` Player Down 0, `(5,3)` Player Down 1, `(6,3)` Player Up 0, `(7,3)` Player Side 0
- **Row 4 (Player Extra + House Window)**
  - `(0,4)` Player Side 1, `(1,4)` Player Up 1, `(2,4)` House Window (Day), `(3,4)` House Window (Warm Glow)

Transparent pixels (`alpha < 128`) are encoded as color key `0xF81F` (magenta, swapped to big-endian `0x1FF8`). Remove `main/generated_sprites.h` to fall back to the built-in procedural pixel art.
