#pragma once

#include "co5300_raw.h"
#include "sprites.h"
#include <cstddef>
#include <cstdint>

namespace farm {

constexpr int kMapW = 32;
#ifdef HAS_MOONLIGHT_ASSETS
constexpr int kMapH = 24;
constexpr uint16_t kSaveVersion = 14;
#else
constexpr int kMapH = 20;
constexpr uint16_t kSaveVersion = 1;
#endif
constexpr int kOldMapW = 24;
constexpr int kOldMapH = 20;
constexpr int kTilePx = 32; // 16x16 logical pixel art scaled 2x -> ~14.6 x 14.5 tiles visible!
constexpr int kMaxPathLen = 96;
constexpr int kMaxParticles = 32;
constexpr int kMaxPopups = 8;
constexpr int kChickenCount = 2;
constexpr int kCropCount = 5;
constexpr int kDaysPerSeason = 28; // Authentic Stardew 28-day seasons!
constexpr int kGhW = 8;
constexpr int kGhH = 6;

using SfxCallback = void (*)(uint8_t sfx_id);

enum class ToolKind : uint8_t {
    Axe = 0,      // Trees, Stumps, Twigs
    Hoe = 1,      // Till raw Soil before planting
    WaterCan = 2, // Water tilled Soil & refill at pond
    Pickaxe = 3,  // Stones, Farm Boulders, Mine Ore
    Scythe = 4,   // Weeds & TallGrass (+Hay/Fiber/Seeds)
    Seed = 5,     // Active seed/crop bag slot for planting
};

enum class CropKind : uint8_t {
    Parsnip = 0, // 20g seed, sells 35g, 2 days (Spring)
    Cauli   = 1, // 50g seed, sells 95g, 3 days (Spring)
    Berry   = 2, // 80g seed, sells 140g, 3 days (Fall)
    Melon   = 3, // 60g seed, sells 120g, 3 days (Summer)
    Pumpkin = 4, // 100g seed, sells 195g, 4 days (Fall/Winter)
    Count
};

enum class TileKind : uint8_t {
    GrassA = 0,
    GrassB,
    Path,
    Soil,
    Water,
    Fence,
    Tree,
    RoofL,
    RoofR,
    Wall,
    Door,
    Window,
    ShipBin,
    SeedCrate,
    Scarecrow,
    Solid,
    Stump,
    Weed,      // Wild farm weed -> tap/scythe (0 E) -> Fiber/mixed seed chance
    Twig,      // Fallen branch  -> tap (2 E) -> +1 Wood
    Stone,     // Loose stone    -> tap (2 E) -> +1 Stone (+small Copper Ore chance)
    TallGrass, // Walkable lush grass -> tap/scythe (0 E) -> +1 Hay!
};

struct FarmTile {
    uint8_t kind = 0;       // TileKind
    uint8_t tilled = 0;     // bits 0..1: 0=raw, 1=dry, 2=wet; bits 2..3: 0=none,1=BasicFert,2=SpeedGro,3=Retaining
    uint8_t crop = 0xFF;    // 0xFF=none, 0..4=CropKind
    uint8_t stage = 0;      // 0..3 (3=ripe!)
    uint8_t growth_days = 0;// also tracks Stump regrow days (0..4) & Tree chop hits!
};

inline uint8_t tileWet(const FarmTile& t) { return t.tilled & 3u; }
inline uint8_t tileFert(const FarmTile& t) { return (t.tilled >> 2) & 3u; }
inline void setTileWet(FarmTile& t, uint8_t w) { t.tilled = static_cast<uint8_t>((t.tilled & 0xFCu) | (w & 3u)); }
inline void setTileFert(FarmTile& t, uint8_t f) { t.tilled = static_cast<uint8_t>((t.tilled & 0xF3u) | ((f & 3u) << 2)); }

struct GhTile {
    uint8_t crop = 0xFF;
    uint8_t stage = 0;
    uint8_t growth = 0;
    uint8_t fert = 0;
};

struct LastShipBatch {
    uint32_t value = 0;
    uint16_t cats_added = 0;
    uint8_t eggs_by_breed[4]{};
    uint8_t golden_eggs = 0;
    uint8_t milk = 0;
    uint8_t duck_eggs = 0;
    uint8_t wool = 0;
    uint8_t goat_milk = 0;
    uint8_t truffles = 0;
    uint8_t forage_bag = 0;
    uint8_t bars[3]{};
    uint8_t artisan[3]{};
    uint8_t harvested[kCropCount]{};
    uint8_t fish_bag[4]{};
    uint8_t item_q[4][4]{};
};

// V2 save layout (preserved so existing Day 13 watch saves migrate seamlessly!)
struct SaveBlobV2 {
    uint32_t magic = 0x5046524Du; // 'PFRM'
    uint16_t version = 2;
    uint16_t day = 1;
    uint32_t gold = 120;
    uint8_t energy = 100;
    uint8_t water = 16;
    uint8_t raining = 0;
    uint8_t selected_crop = 0;
    uint8_t seeds[3] = {6, 2, 0};
    uint8_t harvested[3] = {0, 0, 0};
    uint8_t player_x = 12;
    uint8_t player_y = 9;
    uint32_t last_earned = 0;
    FarmTile tiles[kOldMapW * kOldMapH]{};
};

// V3 save layout (preserved so existing Day 22 watch saves migrate losslessly to V4!)
struct SaveBlobV3 {
    uint32_t magic = 0x5046524Du; // 'PFRM'
    uint16_t version = 3;
    uint16_t day = 1;
    uint32_t gold = 120;
    uint8_t energy = 100;
    uint8_t water = 16;
    uint8_t raining = 0;
    uint8_t selected_crop = 0;
    uint8_t seeds[3] = {6, 2, 0};
    uint8_t harvested[3] = {0, 0, 0};
    uint8_t player_x = 12;
    uint8_t player_y = 9;
    uint32_t last_earned = 0;
    FarmTile tiles[kOldMapW * kOldMapH]{};
    uint8_t eggs = 0;
    uint8_t petted_mask = 0;
    uint8_t egg_active[kChickenCount]{};
    uint8_t egg_tx[kChickenCount]{};
    uint8_t egg_ty[kChickenCount]{};
};

struct SaveBlob {
    uint32_t magic = 0x5046524Du; // 'PFRM'
    uint16_t version = kSaveVersion;
    uint16_t day = 1;
    uint32_t gold = 120;
    uint8_t energy = 100;
    uint8_t water = 16;
    uint8_t raining = 0;
    uint8_t selected_crop = 0;
    uint8_t seeds[kCropCount] = {6, 2, 0, 2, 2};
    uint8_t harvested[kCropCount] = {0, 0, 0, 0, 0};
    uint8_t player_x = 12;
    uint8_t player_y = 9;
    uint32_t last_earned = 0;
    FarmTile tiles[kMapW * kMapH]{};
    // V3 additions: eggs & daily chicken love!
    uint8_t eggs = 0;
    uint8_t petted_mask = 0;
    uint8_t egg_active[kChickenCount]{};
    uint8_t egg_tx[kChickenCount]{};
    uint8_t egg_ty[kChickenCount]{};
    // V5 save layout (migrates losslessly to V6!)
    // (Keep SaveBlobV5 exact size for existing Day 1 Spring saves)
    uint8_t milk = 0;
    uint8_t golden_eggs = 0;
    uint8_t egg_golden[kChickenCount]{};
    uint8_t cow_petted = 0;
    uint8_t sprinkler_lv = 0;
    uint8_t can_lv = 0;
    uint16_t fish_caught = 0;
    // V6 settings additions:
    uint8_t realtime_clock = 0;
    uint8_t sfx_muted = 0;
    // V7 real-human midnight rollover tracking:
    uint32_t last_real_ymd = 0;
    // V8 Phase 1: Character customization, pet choice & ASCII naming
    uint8_t char_gender = 0;      // 0=Boy, 1=Girl
    uint8_t char_skin = 0;        // 0..5
    uint8_t char_hair = 0;        // 0..11
    uint8_t char_hair_col = 0;    // 0..7
    uint8_t char_shirt = 0;       // 0..11
    uint8_t char_hat = 1;         // 0=None, 1..7
    uint8_t char_pants = 0;       // 0..5
    uint8_t pet_choice = 2;       // 0=Cat, 1=Dog, 2=Both
    char farmer_name[12] = "Alex";
    char farm_name[12] = "Pocket";
    char pet_name[12] = "Mochi";
    // V8 Phase 2: Expanded Ranch Animals
    uint8_t chicken_breed[kChickenCount] = {0, 1}; // 0=White,1=Brown,2=Blue,3=Void
    uint8_t cow_breed = 0;        // 0=White, 1=Brown
    uint8_t duck_owned = 0;
    uint8_t rabbit_owned = 0;
    uint8_t pasture_mask = 0;     // bit0=Sheep, bit1=Goat, bit2=Pig, bit3=Horse
    uint8_t extra_petted = 0;     // bit0=Duck, bit1=Rabbit, bit2=Sheep, bit3=Goat, bit4=Pig, bit5=Horse
    uint8_t duck_eggs = 0;
    uint8_t wool = 0;
    uint8_t goat_milk = 0;
    uint8_t truffles = 0;
    // V9: Real city weather, circadian midday nap rhythm & Town daily quest
    uint8_t city_idx = 0;         // 0=Shanghai,1=Beijing,2=Hangzhou,3=Shenzhen,4=Tokyo
    uint8_t took_midday_nap = 0;  // 1 if rested >=20min during 11:00..15:30
    uint8_t slept_on_time = 1;    // 1 if slept before curfew (22:00 / 23:30 with nap)
    uint8_t quest_done = 0;       // 1 if today's Lewis quest claimed
    uint8_t quest_fish_start = 0; // fish_caught_ baseline for today's fishing quest
    uint8_t reserved_v9[3]{};
    // V10: >250 stamina (max 500) + cozy snacks, meals, tea & tavern drinks!
    uint16_t energy_u16 = 500;
    uint8_t snacks = 2;
    uint8_t meals = 1;
    uint8_t tea = 2;
    uint8_t drinks = 1;
    uint8_t reserved_v10[2]{};
    // V11: Stardew Wiki loops — trash/recycling, foraging, mines, bundles, skills & NPC hearts!
    uint8_t trash = 0;            // Fished trash (0G -> recycle / Cleanup bundle!)
    uint8_t forage_bag = 0;       // Seasonal wild forage items
    uint8_t forage_active[2]{};   // Up to 2 wild forageables on farm grass
    uint8_t forage_tx[2]{};
    uint8_t forage_ty[2]{};
    uint8_t mine_floor = 1;       // Deepest mine floor reached (saves every 5!)
    uint8_t bundle_mask = 0;      // bit0=Crops, bit1=Ranch, bit2=Ocean, bit3=Cleanup
    uint8_t npc_hearts[4]{};      // 0..5 hearts for Pierre, Robin, Marnie, Lewis
    uint8_t npc_gifted_mask = 0;  // bit i = gifted NPC i today
    uint16_t skill_xp[4]{};       // Farm, Fish, Forage, Mine (Lv = 1 + min(4, xp/10))
    uint8_t reserved_v11[3]{};
    // V12: Full Stardew Wiki loop — Wood, Stone, Ores, Bars, Artisan, Machines, TV Luck, Rocks, Greenhouse!
    uint8_t wood = 0;
    uint8_t stone = 0;
    uint8_t ore_copper = 0;
    uint8_t ore_iron = 0;
    uint8_t ore_gold = 0;
    uint8_t bars = 0;
    uint8_t artisan = 0;          // Processed Wine/Mayo/Cheese ready to sell/ship!
    uint8_t machines_mask = 0;    // bit0=Furnace, bit1=Mayo, bit2=Cheese, bit3=Keg, bit4=CrabPot
    uint8_t tv_checked = 0;       // 1 if watched TV fortune/weather/recipe today
    int8_t daily_luck = 0;        // -1=Bad, 0=Neutral, 1=Good, 2=Very Lucky!
    uint8_t greenhouse = 0;       // 1 once all 4 Community Bundles repaired!
    uint8_t rock_active[3]{};     // Farm debris boulders on grass (respawn daily!)
    uint8_t rock_tx[3]{};
    uint8_t rock_ty[3]{};
    uint8_t reserved_v12[4]{};
    // V13: Authentic Wiki Shipping Bin (overnight + undo), Quality/Profession totals, Faint penalty, Wither/Crow!
    uint32_t shipped_pending = 0;
    uint32_t shipped_total = 0;
    uint32_t last_ship_batch = 0;
    uint16_t shipped_cats = 0;    // bitmask: 0=crops,1=forage,2=egg,3=milk,4=fish,5=bar,6=artisan
    uint16_t last_faint_fine = 0;
    uint8_t withered_last = 0;
    uint8_t crow_ate_last = 0;
    uint8_t reserved_v13[2]{};
    // V14: Farm maps, true undo, per-breed eggs, fish bag, quality buckets, coop/hay/hearts,
    // timed machines + coal, fishing minigame, playable mine w/ HP & combat, 5 skills Lv1-10,
    // NPC weekly limit/likes/birthdays, Clint 2-day upgrade, fertilizer, 8x6 Greenhouse!
    uint8_t farm_map = 0;         // 0=Standard, 1=Riverland, 2=Forest, 3=Hill-top
    uint8_t eggs_by_breed[4]{};
    uint8_t fish_bag[4]{};
    uint8_t item_q[4][4]{};       // 0=Crops, 1=Fish, 2=Eggs, 3=Ranch; cols=Norm/Silv/Gold/Irid
    LastShipBatch last_ship{};
    uint8_t hay = 8;
    uint8_t animal_hearts[8]{};   // 0..50 (10 = 1 heart): Chick0,1, Cow, Duck, Bunny, Sheep, Goat, Pig
    uint8_t animal_fed_mask = 0;
    uint8_t ranch_tools_mask = 0; // bit0=Milk Pail, bit1=Shears
    uint8_t coop_trough = 0;
    uint16_t hp = 100;
    uint16_t max_hp = 100;
    uint16_t max_energy = 2500;
    uint8_t coal = 4;
    uint8_t bars_v14[3]{};        // Copper 60G, Iron 120G, Gold 250G
    uint8_t artisan_v14[3]{};     // Mayo 190G, Cheese 230G, Wine 300G
    uint16_t machine_sec[4]{};    // Furnace, Mayo, Cheese, Keg countdown sec
    uint8_t machine_ready_mask = 0;
    uint8_t machine_out_tier[4]{};
    uint16_t skill_xp_combat = 0;
    uint8_t prof_lv5[5]{};        // 0=unpicked, 1=Branch A, 2=Branch B
    uint8_t npc_gifts_week[4]{};  // 0..2 gifts per 7-day week
    uint8_t upgrade_tool = 0;     // 0=none, 1=CopperCan, 2=IronCan, 3=GoldCan
    uint8_t upgrade_days = 0;     // Clint 2-day forge countdown
    uint8_t fert_type = 0;        // 0=None, 1=BasicFert, 2=SpeedGro, 3=Retaining
    uint8_t fert_stock[3]{};
    uint8_t stardrops = 0;
    uint8_t reserved_v14[3]{};
    GhTile gh_tiles[kGhW * kGhH]{};
};

struct SaveBlobV13 {
    uint32_t magic = 0x5046524Du;
    uint16_t version = 13;
    uint16_t day = 1;
    uint32_t gold = 120;
    uint8_t energy = 100;
    uint8_t water = 16;
    uint8_t raining = 0;
    uint8_t selected_crop = 0;
    uint8_t seeds[kCropCount] = {6, 2, 0, 2, 2};
    uint8_t harvested[kCropCount] = {0, 0, 0, 0, 0};
    uint8_t player_x = 12;
    uint8_t player_y = 9;
    uint32_t last_earned = 0;
    FarmTile tiles[kMapW * kMapH]{};
    uint8_t eggs = 0;
    uint8_t petted_mask = 0;
    uint8_t egg_active[kChickenCount]{};
    uint8_t egg_tx[kChickenCount]{};
    uint8_t egg_ty[kChickenCount]{};
    uint8_t milk = 0;
    uint8_t golden_eggs = 0;
    uint8_t egg_golden[kChickenCount]{};
    uint8_t cow_petted = 0;
    uint8_t sprinkler_lv = 0;
    uint8_t can_lv = 0;
    uint16_t fish_caught = 0;
    uint8_t realtime_clock = 0;
    uint8_t sfx_muted = 0;
    uint32_t last_real_ymd = 0;
    uint8_t char_gender = 0;
    uint8_t char_skin = 0;
    uint8_t char_hair = 0;
    uint8_t char_hair_col = 0;
    uint8_t char_shirt = 0;
    uint8_t char_hat = 1;
    uint8_t char_pants = 0;
    uint8_t pet_choice = 2;
    char farmer_name[12] = "Alex";
    char farm_name[12] = "Pocket";
    char pet_name[12] = "Mochi";
    uint8_t chicken_breed[kChickenCount] = {0, 1};
    uint8_t cow_breed = 0;
    uint8_t duck_owned = 0;
    uint8_t rabbit_owned = 0;
    uint8_t pasture_mask = 0;
    uint8_t extra_petted = 0;
    uint8_t duck_eggs = 0;
    uint8_t wool = 0;
    uint8_t goat_milk = 0;
    uint8_t truffles = 0;
    uint8_t city_idx = 0;
    uint8_t took_midday_nap = 0;
    uint8_t slept_on_time = 1;
    uint8_t quest_done = 0;
    uint8_t quest_fish_start = 0;
    uint8_t reserved_v9[3]{};
    uint16_t energy_u16 = 500;
    uint8_t snacks = 2;
    uint8_t meals = 1;
    uint8_t tea = 2;
    uint8_t drinks = 1;
    uint8_t reserved_v10[2]{};
    uint8_t trash = 0;
    uint8_t forage_bag = 0;
    uint8_t forage_active[2]{};
    uint8_t forage_tx[2]{};
    uint8_t forage_ty[2]{};
    uint8_t mine_floor = 1;
    uint8_t bundle_mask = 0;
    uint8_t npc_hearts[4]{};
    uint8_t npc_gifted_mask = 0;
    uint16_t skill_xp[4]{};
    uint8_t reserved_v11[3]{};
    uint8_t wood = 0;
    uint8_t stone = 0;
    uint8_t ore_copper = 0;
    uint8_t ore_iron = 0;
    uint8_t ore_gold = 0;
    uint8_t bars = 0;
    uint8_t artisan = 0;
    uint8_t machines_mask = 0;
    uint8_t tv_checked = 0;
    int8_t daily_luck = 0;
    uint8_t greenhouse = 0;
    uint8_t rock_active[3]{};
    uint8_t rock_tx[3]{};
    uint8_t rock_ty[3]{};
    uint8_t reserved_v12[4]{};
    uint32_t shipped_pending = 0;
    uint32_t shipped_total = 0;
    uint32_t last_ship_batch = 0;
    uint16_t shipped_cats = 0;
    uint16_t last_faint_fine = 0;
    uint8_t withered_last = 0;
    uint8_t crow_ate_last = 0;
    uint8_t reserved_v13[2]{};
};

struct SaveBlobV12 {
    uint32_t magic = 0x5046524Du;
    uint16_t version = 12;
    uint16_t day = 1;
    uint32_t gold = 120;
    uint8_t energy = 100;
    uint8_t water = 16;
    uint8_t raining = 0;
    uint8_t selected_crop = 0;
    uint8_t seeds[kCropCount] = {6, 2, 0, 2, 2};
    uint8_t harvested[kCropCount] = {0, 0, 0, 0, 0};
    uint8_t player_x = 12;
    uint8_t player_y = 9;
    uint32_t last_earned = 0;
    FarmTile tiles[kOldMapW * kOldMapH]{};
    uint8_t eggs = 0;
    uint8_t petted_mask = 0;
    uint8_t egg_active[kChickenCount]{};
    uint8_t egg_tx[kChickenCount]{};
    uint8_t egg_ty[kChickenCount]{};
    uint8_t milk = 0;
    uint8_t golden_eggs = 0;
    uint8_t egg_golden[kChickenCount]{};
    uint8_t cow_petted = 0;
    uint8_t sprinkler_lv = 0;
    uint8_t can_lv = 0;
    uint16_t fish_caught = 0;
    uint8_t realtime_clock = 0;
    uint8_t sfx_muted = 0;
    uint32_t last_real_ymd = 0;
    uint8_t char_gender = 0;
    uint8_t char_skin = 0;
    uint8_t char_hair = 0;
    uint8_t char_hair_col = 0;
    uint8_t char_shirt = 0;
    uint8_t char_hat = 1;
    uint8_t char_pants = 0;
    uint8_t pet_choice = 2;
    char farmer_name[12] = "Alex";
    char farm_name[12] = "Pocket";
    char pet_name[12] = "Mochi";
    uint8_t chicken_breed[kChickenCount] = {0, 1};
    uint8_t cow_breed = 0;
    uint8_t duck_owned = 0;
    uint8_t rabbit_owned = 0;
    uint8_t pasture_mask = 0;
    uint8_t extra_petted = 0;
    uint8_t duck_eggs = 0;
    uint8_t wool = 0;
    uint8_t goat_milk = 0;
    uint8_t truffles = 0;
    uint8_t city_idx = 0;
    uint8_t took_midday_nap = 0;
    uint8_t slept_on_time = 1;
    uint8_t quest_done = 0;
    uint8_t quest_fish_start = 0;
    uint8_t reserved_v9[3]{};
    uint16_t energy_u16 = 500;
    uint8_t snacks = 2;
    uint8_t meals = 1;
    uint8_t tea = 2;
    uint8_t drinks = 1;
    uint8_t reserved_v10[2]{};
    uint8_t trash = 0;
    uint8_t forage_bag = 0;
    uint8_t forage_active[2]{};
    uint8_t forage_tx[2]{};
    uint8_t forage_ty[2]{};
    uint8_t mine_floor = 1;
    uint8_t bundle_mask = 0;
    uint8_t npc_hearts[4]{};
    uint8_t npc_gifted_mask = 0;
    uint16_t skill_xp[4]{};
    uint8_t reserved_v11[3]{};
    uint8_t wood = 0;
    uint8_t stone = 0;
    uint8_t ore_copper = 0;
    uint8_t ore_iron = 0;
    uint8_t ore_gold = 0;
    uint8_t bars = 0;
    uint8_t artisan = 0;
    uint8_t machines_mask = 0;
    uint8_t tv_checked = 0;
    int8_t daily_luck = 0;
    uint8_t greenhouse = 0;
    uint8_t rock_active[3]{};
    uint8_t rock_tx[3]{};
    uint8_t rock_ty[3]{};
    uint8_t reserved_v12[4]{};
};

struct SaveBlobV10 {
    uint32_t magic = 0x5046524Du;
    uint16_t version = 10;
    uint16_t day = 1;
    uint32_t gold = 120;
    uint8_t energy = 100;
    uint8_t water = 16;
    uint8_t raining = 0;
    uint8_t selected_crop = 0;
    uint8_t seeds[kCropCount] = {6, 2, 0, 2, 2};
    uint8_t harvested[kCropCount] = {0, 0, 0, 0, 0};
    uint8_t player_x = 12;
    uint8_t player_y = 9;
    uint32_t last_earned = 0;
    FarmTile tiles[kOldMapW * kOldMapH]{};
    uint8_t eggs = 0;
    uint8_t petted_mask = 0;
    uint8_t egg_active[kChickenCount]{};
    uint8_t egg_tx[kChickenCount]{};
    uint8_t egg_ty[kChickenCount]{};
    uint8_t milk = 0;
    uint8_t golden_eggs = 0;
    uint8_t egg_golden[kChickenCount]{};
    uint8_t cow_petted = 0;
    uint8_t sprinkler_lv = 0;
    uint8_t can_lv = 0;
    uint16_t fish_caught = 0;
    uint8_t realtime_clock = 0;
    uint8_t sfx_muted = 0;
    uint32_t last_real_ymd = 0;
    uint8_t char_gender = 0;
    uint8_t char_skin = 0;
    uint8_t char_hair = 0;
    uint8_t char_hair_col = 0;
    uint8_t char_shirt = 0;
    uint8_t char_hat = 1;
    uint8_t char_pants = 0;
    uint8_t pet_choice = 2;
    char farmer_name[12] = "Alex";
    char farm_name[12] = "Pocket";
    char pet_name[12] = "Mochi";
    uint8_t chicken_breed[kChickenCount] = {0, 1};
    uint8_t cow_breed = 0;
    uint8_t duck_owned = 0;
    uint8_t rabbit_owned = 0;
    uint8_t pasture_mask = 0;
    uint8_t extra_petted = 0;
    uint8_t duck_eggs = 0;
    uint8_t wool = 0;
    uint8_t goat_milk = 0;
    uint8_t truffles = 0;
    uint8_t city_idx = 0;
    uint8_t took_midday_nap = 0;
    uint8_t slept_on_time = 1;
    uint8_t quest_done = 0;
    uint8_t quest_fish_start = 0;
    uint8_t reserved_v9[3]{};
    uint16_t energy_u16 = 500;
    uint8_t snacks = 2;
    uint8_t meals = 1;
    uint8_t tea = 2;
    uint8_t drinks = 1;
    uint8_t reserved_v10[2]{};
};

struct SaveBlobV9 {
    uint32_t magic = 0x5046524Du;
    uint16_t version = 9;
    uint16_t day = 1;
    uint32_t gold = 120;
    uint8_t energy = 100;
    uint8_t water = 16;
    uint8_t raining = 0;
    uint8_t selected_crop = 0;
    uint8_t seeds[kCropCount] = {6, 2, 0, 2, 2};
    uint8_t harvested[kCropCount] = {0, 0, 0, 0, 0};
    uint8_t player_x = 12;
    uint8_t player_y = 9;
    uint32_t last_earned = 0;
    FarmTile tiles[kOldMapW * kOldMapH]{};
    uint8_t eggs = 0;
    uint8_t petted_mask = 0;
    uint8_t egg_active[kChickenCount]{};
    uint8_t egg_tx[kChickenCount]{};
    uint8_t egg_ty[kChickenCount]{};
    uint8_t milk = 0;
    uint8_t golden_eggs = 0;
    uint8_t egg_golden[kChickenCount]{};
    uint8_t cow_petted = 0;
    uint8_t sprinkler_lv = 0;
    uint8_t can_lv = 0;
    uint16_t fish_caught = 0;
    uint8_t realtime_clock = 0;
    uint8_t sfx_muted = 0;
    uint32_t last_real_ymd = 0;
    uint8_t char_gender = 0;
    uint8_t char_skin = 0;
    uint8_t char_hair = 0;
    uint8_t char_hair_col = 0;
    uint8_t char_shirt = 0;
    uint8_t char_hat = 1;
    uint8_t char_pants = 0;
    uint8_t pet_choice = 2;
    char farmer_name[12] = "Alex";
    char farm_name[12] = "Pocket";
    char pet_name[12] = "Mochi";
    uint8_t chicken_breed[kChickenCount] = {0, 1};
    uint8_t cow_breed = 0;
    uint8_t duck_owned = 0;
    uint8_t rabbit_owned = 0;
    uint8_t pasture_mask = 0;
    uint8_t extra_petted = 0;
    uint8_t duck_eggs = 0;
    uint8_t wool = 0;
    uint8_t goat_milk = 0;
    uint8_t truffles = 0;
    uint8_t city_idx = 0;
    uint8_t took_midday_nap = 0;
    uint8_t slept_on_time = 1;
    uint8_t quest_done = 0;
    uint8_t quest_fish_start = 0;
    uint8_t reserved_v9[3]{};
};

struct SaveBlobV8 {
    uint32_t magic = 0x5046524Du;
    uint16_t version = 8;
    uint16_t day = 1;
    uint32_t gold = 120;
    uint8_t energy = 100;
    uint8_t water = 16;
    uint8_t raining = 0;
    uint8_t selected_crop = 0;
    uint8_t seeds[kCropCount] = {6, 2, 0, 2, 2};
    uint8_t harvested[kCropCount] = {0, 0, 0, 0, 0};
    uint8_t player_x = 12;
    uint8_t player_y = 9;
    uint32_t last_earned = 0;
    FarmTile tiles[kOldMapW * kOldMapH]{};
    uint8_t eggs = 0;
    uint8_t petted_mask = 0;
    uint8_t egg_active[kChickenCount]{};
    uint8_t egg_tx[kChickenCount]{};
    uint8_t egg_ty[kChickenCount]{};
    uint8_t milk = 0;
    uint8_t golden_eggs = 0;
    uint8_t egg_golden[kChickenCount]{};
    uint8_t cow_petted = 0;
    uint8_t sprinkler_lv = 0;
    uint8_t can_lv = 0;
    uint16_t fish_caught = 0;
    uint8_t realtime_clock = 0;
    uint8_t sfx_muted = 0;
    uint32_t last_real_ymd = 0;
    uint8_t char_gender = 0;
    uint8_t char_skin = 0;
    uint8_t char_hair = 0;
    uint8_t char_hair_col = 0;
    uint8_t char_shirt = 0;
    uint8_t char_hat = 1;
    uint8_t char_pants = 0;
    uint8_t pet_choice = 2;
    char farmer_name[12] = "Alex";
    char farm_name[12] = "Pocket";
    char pet_name[12] = "Mochi";
    uint8_t chicken_breed[kChickenCount] = {0, 1};
    uint8_t cow_breed = 0;
    uint8_t duck_owned = 0;
    uint8_t rabbit_owned = 0;
    uint8_t pasture_mask = 0;
    uint8_t extra_petted = 0;
    uint8_t duck_eggs = 0;
    uint8_t wool = 0;
    uint8_t goat_milk = 0;
    uint8_t truffles = 0;
};

struct SaveBlobV7 {
    uint32_t magic = 0x5046524Du;
    uint16_t version = 7;
    uint16_t day = 1;
    uint32_t gold = 120;
    uint8_t energy = 100;
    uint8_t water = 16;
    uint8_t raining = 0;
    uint8_t selected_crop = 0;
    uint8_t seeds[kCropCount] = {6, 2, 0, 2, 2};
    uint8_t harvested[kCropCount] = {0, 0, 0, 0, 0};
    uint8_t player_x = 12;
    uint8_t player_y = 9;
    uint32_t last_earned = 0;
    FarmTile tiles[kOldMapW * kOldMapH]{};
    uint8_t eggs = 0;
    uint8_t petted_mask = 0;
    uint8_t egg_active[kChickenCount]{};
    uint8_t egg_tx[kChickenCount]{};
    uint8_t egg_ty[kChickenCount]{};
    uint8_t milk = 0;
    uint8_t golden_eggs = 0;
    uint8_t egg_golden[kChickenCount]{};
    uint8_t cow_petted = 0;
    uint8_t sprinkler_lv = 0;
    uint8_t can_lv = 0;
    uint16_t fish_caught = 0;
    uint8_t realtime_clock = 0;
    uint8_t sfx_muted = 0;
    uint32_t last_real_ymd = 0;
};

struct SaveBlobV6 {
    uint32_t magic = 0x5046524Du;
    uint16_t version = 6;
    uint16_t day = 1;
    uint32_t gold = 120;
    uint8_t energy = 100;
    uint8_t water = 16;
    uint8_t raining = 0;
    uint8_t selected_crop = 0;
    uint8_t seeds[kCropCount] = {6, 2, 0, 2, 2};
    uint8_t harvested[kCropCount] = {0, 0, 0, 0, 0};
    uint8_t player_x = 12;
    uint8_t player_y = 9;
    uint32_t last_earned = 0;
    FarmTile tiles[kOldMapW * kOldMapH]{};
    uint8_t eggs = 0;
    uint8_t petted_mask = 0;
    uint8_t egg_active[kChickenCount]{};
    uint8_t egg_tx[kChickenCount]{};
    uint8_t egg_ty[kChickenCount]{};
    uint8_t milk = 0;
    uint8_t golden_eggs = 0;
    uint8_t egg_golden[kChickenCount]{};
    uint8_t cow_petted = 0;
    uint8_t sprinkler_lv = 0;
    uint8_t can_lv = 0;
    uint16_t fish_caught = 0;
    uint8_t realtime_clock = 0;
    uint8_t sfx_muted = 0;
};

struct SaveBlobV5 {
    uint32_t magic = 0x5046524Du;
    uint16_t version = 5;
    uint16_t day = 1;
    uint32_t gold = 120;
    uint8_t energy = 100;
    uint8_t water = 16;
    uint8_t raining = 0;
    uint8_t selected_crop = 0;
    uint8_t seeds[kCropCount] = {6, 2, 0, 2, 2};
    uint8_t harvested[kCropCount] = {0, 0, 0, 0, 0};
    uint8_t player_x = 12;
    uint8_t player_y = 9;
    uint32_t last_earned = 0;
    FarmTile tiles[kOldMapW * kOldMapH]{};
    uint8_t eggs = 0;
    uint8_t petted_mask = 0;
    uint8_t egg_active[kChickenCount]{};
    uint8_t egg_tx[kChickenCount]{};
    uint8_t egg_ty[kChickenCount]{};
    uint8_t milk = 0;
    uint8_t golden_eggs = 0;
    uint8_t egg_golden[kChickenCount]{};
    uint8_t cow_petted = 0;
    uint8_t sprinkler_lv = 0;
    uint8_t can_lv = 0;
    uint16_t fish_caught = 0;
};

struct Particle {
    float x, y, vx, vy, life;
    uint16_t color_be;
};

struct Popup {
    float x, y, life;
    char text[16];
    uint16_t color_be;
};

struct Chicken {
    float x, y, tx, ty, wait;
    bool facing_left;
    float anim;
    bool petted;
    float heart_timer;
};

class FarmWorld {
public:
    void init(const SaveBlob* saved = nullptr, bool migrated_v2 = false);
    void exportSave(SaveBlob& out) const;

    // Input actions
    void onTapScreen(int sx, int sy);
    void setTouchHeld(bool held) { touch_held_ = held; }
    void onCycleSeed();
    void onSleepAction();
    void resetNewGame();
    void openMapSelect();
    void selectFarmMapAndStart(uint8_t map_id);

    // AI USB-Serial JSON API (DeepSeek agent bridge)
    void exportAiStateJson(char* buf, size_t len) const;
    bool executeAiCommand(const char* line);
    void setAiBadge(uint8_t status, bool enabled);
    void setAiReason(const char* reason, float hold_sec = 7.5f);
    const char* lastAiOutcome() const { return last_ai_outcome_; }
    void setRealClock(bool synced, int year, int mon, int mday, float minutes);
    void setRealWeather(bool valid, uint8_t city, float temp_c, uint8_t wmo_code, int sunrise_min, int sunset_min);
    void startBootSplash();
    void updateBootStatus(uint8_t stage, const char* msg);
    bool isBootSplash() const { return boot_splash_; }
    void dismissBootSplash();
    uint8_t weatherCity() const { return city_idx_; }
    bool isRealtimeClock() const { return realtime_clock_; }
    bool isSfxMuted() const { return sfx_muted_; }
    bool isNapping() const { return nap_banner_ > 0.0f; }
    bool isInTown() const { return in_town_; }
    void enterTown();
    void exitTown();
    void startWalkToTown();
    void startWalkToFarm();
    void setRealtimeClock(bool on);
    void setSfxMuted(bool muted);
    void openCreator();
    void openRanch();
    void openJournal();
    void closeUi();
    void setSfxCallback(SfxCallback cb) { sfx_cb_ = cb; }
    bool consumeAiToggleRequest();
    bool consumeAiResetRequest();
    bool consumeAiFishReport(char* out, size_t cap);
    bool isFishing() const { return fish_state_ != FishState::Idle; }
    uint8_t currentSeason() const {
        if (realtime_clock_ && time_synced_ && real_month_ >= 1 && real_month_ <= 12) {
            if (real_month_ >= 3 && real_month_ <= 5) return 0; // Spring
            if (real_month_ >= 6 && real_month_ <= 8) return 1; // Summer
            if (real_month_ >= 9 && real_month_ <= 11) return 2; // Fall
            return 3; // Winter (Dec/Jan/Feb)
        }
        return static_cast<uint8_t>(((day_ - 1) / kDaysPerSeason) % 4);
    }
    uint8_t seasonDay() const { return static_cast<uint8_t>(((day_ - 1) % kDaysPerSeason) + 1); }

    // Fixed/variable frame step
    void update(float dt_sec);
    bool consumeSaveDirty();

    // Thread-safe strip rendering directly into CO5300 DMA strips (zero full-screen RAM!).
    void renderStrip(const raw_hw::StripGeom& g, uint16_t* dst) const;

private:
    void buildDefaultMap();
    bool isWalkable(int tx, int ty) const;
    bool isWalkableRoom(int rx, int ry) const;
    bool findPath(int sx, int sy, int gx, int gy, int& out_len);
    bool findPathRoom(int sx, int sy, int gx, int gy, int& out_len);
    void interactTile(int tx, int ty);
    void interactChicken(int idx);
    void interactCow();
    void interactPet(bool is_dog);
    void interactRanchAnimal(int slot);
    void composeFarmer() const;
    void handleCreatorTap(int sx, int sy);
    void handleNamesTap(int sx, int sy);
    void handleKeyboardTap(int sx, int sy);
    void handleRanchTap(int sx, int sy);
    void handleSettingsMoreTap(int sx, int sy);
    void handleResetConfirmTap(int sx, int sy);
    void handleNpcDialogTap(int sx, int sy);
    void handleRestMenuTap(int sx, int sy);
    void handleJournalTap(int sx, int sy);
    void handleMapSelectTap(int sx, int sy);
    void enterCoop();
    void exitCoop();
    void handleCoopTap(int sx, int sy);
    void feedCoopHay();
    void enterMine();
    void exitMine();
    void setupMineFloor(int floor);
    void handleMineTap(int sx, int sy);
    void attackMineSlime(int idx);
    void smashMineRock(int idx);
    void enterGreenhouse();
    void exitGreenhouse();
    void handleGreenhouseTap(int sx, int sy);
    void applyMapVariant();
    uint32_t sellFishDirect(int tx, int ty);
    void syncBagTotals();
    void addQualityItem(int cat, int skill_idx, int extra_bonus_pct);
    uint32_t calcQualityValue(int cat, uint32_t unit_price, int count, int prof_pct) const;
    bool claimBundle(int idx);
    bool giftNpc(int idx);
    bool delveMine();
    bool recycleTrash();
    bool checkTv();
    bool craftMachine(int idx); // 0=Furnace, 1=Mayo, 2=Cheese, 3=Keg, 4=CrabPot
    bool runMachines();
    bool collectMachines();
    uint32_t sellGoods(bool to_shipping_bin, int tx, int ty);
    int rollQualityMultPct(int skill_idx) const; // 100, 125 (Silver), 150 (Gold), 200 (Iridium)!
    int rollQualityTier(int skill_idx, int extra_bonus_pct) const; // 0..3
    bool isPierreClosedNow() const;
    void expandMapBorder();
    void spawnRocks();
    void smashRock(int idx);
    void chopTree(int tx, int ty);
    void spawnForage();
    void pickupForage(int idx);
    int skillLevel(int s) const {
        const uint16_t xp = (s == 4) ? skill_xp_combat_ : skill_xp_[s & 3];
        const int lv = xp / 8;
        return 1 + (lv < 9 ? lv : 9); // Authentic Lv 1..10!
    }
    bool consumeOrBuyRest(int kind); // 0=Snack, 1=Meal, 2=Tea, 3=Ale
    void handleTownTap(int sx, int sy);
    bool claimTownQuest();
    int townCurfewMin() const { return took_midday_nap_ ? 1410 : 1320; } // 23:30 with nap, 22:00 without!
    void goFishing(int tx, int ty);
    void cancelFishing();
    void upgradeFarm();
    int maxWaterCap() const;
    void pickupEgg(int idx);
    void spawnEggNear(int idx, bool allow_gold = false);
    void enterHouse();
    void exitHouse();
    void startBedSequence(bool is_nap);
    void takeNap();
    void finishNap();
    void activateNightOwl();
    bool startAiRoam();
    void advanceDay();
    void spawnBurst(int tx, int ty, uint16_t col_be, int count);
    void spawnPopup(int tx, int ty, const char* txt, uint16_t col_be);
    void spawnPopupWorld(float wx, float wy, const char* txt, uint16_t col_be);
    int soilBitmask(int tx, int ty) const;
    int soilAreaMask(int tx, int ty) const;
    void blitOpaque2x(uint16_t* dst, int sx, int sy, int sw, int sh,
                      int dx, int dy, const uint16_t* src) const;
    void blitSprite2x(uint16_t* dst, int sx, int sy, int sw, int sh,
                      int dx, int dy, const uint16_t* src, bool flip_x) const;
    void emitSfx(uint8_t id) const { if (sfx_cb_) sfx_cb_(id); }
    void updateHudCache();
    int cropBaseIndex() const;
#ifdef HAS_MOONLIGHT_ASSETS
    void blitSheet1x(uint16_t* dst, int sx, int sy, int sw, int sh,
                     int dx, int dy, const uint16_t* src, int src_w, int src_h,
                     bool flip_x, uint8_t shade) const;
    void blitSheet2x(uint16_t* dst, int sx, int sy, int sw, int sh,
                     int dx, int dy, const uint16_t* src, int src_w, int src_h,
                     bool flip_x, uint8_t shade) const;
    void ensureShadeCache(uint8_t shade, uint8_t season) const;
    mutable uint16_t shaded_[8][kSpriteSize * kSpriteSize]{};
    mutable uint16_t shaded_hoe_dry_[16][kSpriteSize * kSpriteSize]{};
    mutable uint16_t shaded_hoe_wet_[16][kSpriteSize * kSpriteSize]{};
    mutable uint16_t shade_r_[32]{};
    mutable uint16_t shade_g_[64]{};
    mutable uint16_t shade_b_[32]{};
    mutable uint16_t* shaded_house_ = nullptr; // 144x144 (41 KB) cached in PSRAM (saves internal SRAM for Wi-Fi!)
    mutable uint16_t* shaded_tree_ = nullptr;  // 48x84 (8 KB) cached in internal SRAM
    mutable uint16_t* shaded_crops_ = nullptr; // 20x16x32 (20 KB) cached in PSRAM so shade>0 skips per-pixel xform!
    mutable uint16_t* shaded_props_ = nullptr; // fence+scarecrow+barrel+shipbin (5 KB) cached in PSRAM
    mutable uint16_t* shaded_cow_ = nullptr;   // 4x32x32 (8 KB) cached in PSRAM
    mutable uint16_t* shaded_cat_ = nullptr;   // 3x32x32 (6 KB) cached in PSRAM
    mutable uint16_t* shaded_dog_ = nullptr;   // 3x32x32 (6 KB) cached in PSRAM
    mutable uint16_t* custom_farmer_ = nullptr;      // 6x16x32 (6 KB) live composed farmer in PSRAM
    mutable uint16_t* shaded_chick_breeds_ = nullptr;// 4x4x16x16 (8 KB) in PSRAM
    mutable uint16_t* shaded_duck_ = nullptr;        // 4x16x16 (2 KB) in PSRAM
    mutable uint16_t* shaded_rabbit_ = nullptr;      // 4x16x16 (2 KB) in PSRAM
    mutable uint16_t* shaded_cow_brown_ = nullptr;   // 4x32x32 (8 KB) in PSRAM
    mutable uint16_t* shaded_sheep_ = nullptr;       // 4x32x32 (8 KB) in PSRAM
    mutable uint16_t* shaded_goat_ = nullptr;        // 4x32x32 (8 KB) in PSRAM
    mutable uint16_t* shaded_pig_ = nullptr;         // 4x32x32 (8 KB) in PSRAM
    mutable uint16_t* shaded_horse_ = nullptr;       // 3x32x32 (6 KB) in PSRAM
    mutable uint16_t* shaded_town_ = nullptr;        // 320x176 (112 KB) active season in PSRAM
    mutable uint16_t* shaded_npcs_ = nullptr;        // 4x4x16x32 (16 KB) NPCs in PSRAM
    mutable uint16_t* shaded_coop_ = nullptr;        // 96x112 (21.5 KB) in PSRAM
    mutable uint16_t* shaded_silo_ = nullptr;        // 48x128 (12.3 KB) in PSRAM
    mutable uint16_t* shaded_gh_broken_ = nullptr;   // 112x126 (28.2 KB) in PSRAM
    mutable uint16_t* shaded_gh_fixed_ = nullptr;    // 112x160 (35.8 KB) in PSRAM
    mutable uint16_t* shaded_mine_arch_ = nullptr;   // 64x56 (7.2 KB) in PSRAM
    mutable uint16_t* shaded_stump_ = nullptr;       // 16x32 (1 KB) active season in PSRAM
    mutable uint16_t* shaded_maple_ = nullptr;       // 48x84 (8 KB) active season in PSRAM
    mutable uint16_t* shaded_pine_ = nullptr;        // 48x84 (8 KB) active season in PSRAM
    mutable uint16_t* shaded_debris_ = nullptr;      // weeds(4)+twigs(2)+stones(2)+grass(2) in PSRAM (~6.5 KB)
    mutable uint16_t* shaded_soil_edge_ = nullptr;   // 16x256 (8 KB) active season organic soil borders in PSRAM
    uint16_t* icon_tools_ = nullptr;                 // 5 x 24x24 pre-scaled tool icons in internal SRAM (~5.7 KB)
    mutable uint8_t cached_season_ = 255;
    uint16_t* clock_scaled_ = nullptr;         // 115x102 pre-scaled clock in internal SRAM!
    uint8_t clock_x0_[102]{};
    uint8_t clock_x1_[102]{};
    uint16_t icon_egg_[24 * 24]{};
    uint16_t icon_crops_[kCropCount][24 * 24]{};
#else
    void ensureShadeCache(uint8_t shade, uint8_t season) const;
    SpriteAtlas atlas_{};
    mutable uint16_t shaded_[static_cast<uint8_t>(SpriteId::Count)][kSpriteSize * kSpriteSize]{};
#endif
    mutable uint8_t cached_shade_ = 255;

    // Pre-computed HUD strings, widths, and clock hand trig (zero per-strip formatting/measure!)
    char hud_day_str_[16]{};
    int hud_day_w_ = 0;
    char hud_time_str_[16]{};
    int hud_time_w_ = 0;
    char hud_gold_str_[16]{};
    float hud_hand_cos_ = 0.0f;
    float hud_hand_sin_ = 1.0f;
    char hud_qty_str_[5][8]{};
    int hud_qty_w_[5]{};
    int hud_ai_w_ = 0;
    int hud_e_w_ = 0;
    int hud_tap_w_ = 0;
    char hud_sleep_l1_[24]{};
    int hud_sleep_l1_w_ = 0;
    char hud_sleep_l2_[40]{};
    int hud_sleep_l2_w_ = 0;
    int hud_cache_day_ = -1;
    int hud_cache_min10_ = -1;
    uint32_t hud_cache_gold_ = 0xFFFFFFFFu;
    int hud_cache_rain_ = -1;
    int hud_cache_grown_ = -1;
    int hud_cache_base_ = -1;
    uint32_t hud_cache_qty_sig_ = 0xFFFFFFFFu;

    FarmTile tiles_[kMapW * kMapH]{};

    uint16_t day_ = 1;
    uint32_t gold_ = 120;
    uint32_t earned_today_ = 0;
    int energy_ = 2500;
    int water_ = 16;
    bool raining_ = false;
    ToolKind active_tool_ = ToolKind::Axe;
    float tool_swing_timer_ = 0.0f;
    uint8_t tool_swing_id_ = 0; // 0=Axe,1=Hoe,2=Can,3=Pick,4=Scythe
    uint8_t selected_crop_ = 0;
    uint8_t seeds_[kCropCount] = {6, 2, 0, 2, 2};
    uint8_t harvested_[kCropCount] = {0, 0, 0, 0, 0};
    uint8_t eggs_ = 0;
    uint8_t golden_eggs_ = 0;
    uint8_t milk_ = 0;
    uint8_t egg_active_[kChickenCount]{};
    uint8_t egg_golden_[kChickenCount]{};
    uint8_t egg_tx_[kChickenCount]{};
    uint8_t egg_ty_[kChickenCount]{};
    uint8_t sprinkler_lv_ = 0;
    uint8_t can_lv_ = 0;
    uint16_t fish_caught_ = 0;
    float reset_confirm_timer_ = 0.0f;
    float fish_icon_timer_ = 0.0f;
    uint8_t last_fish_kind_ = 0;
    float fish_wx_ = 0.0f, fish_wy_ = 0.0f;
    enum class FishState : uint8_t { Idle = 0, Casting, Bite, Minigame };
    FishState fish_state_ = FishState::Idle;
    float fish_timer_ = 0.0f;
    int fish_tx_ = 18, fish_ty_ = 11;
    float fish_bar_y_ = 0.55f;
    float fish_bar_vy_ = 0.0f;
    float fish_tgt_y_ = 0.5f;
    float fish_tgt_vy_ = 0.0f;
    float fish_prog_ = 0.30f;
    float fish_good_sec_ = 0.0f;
    float fish_tot_sec_ = 0.0f;
    uint8_t fish_pending_kind_ = 0;
    bool touch_held_ = false;
    bool ai_fishing_ = false;
    float ai_fish_react_ = 0.0f;
    bool ai_fish_report_ready_ = false;
    char ai_fish_report_[48]{};
    uint8_t snacks_ = 2;
    uint8_t meals_ = 1;
    uint8_t tea_ = 2;
    uint8_t drinks_ = 1;
    uint8_t trash_ = 0;
    uint8_t forage_bag_ = 0;
    uint8_t forage_active_[2]{};
    uint8_t forage_tx_[2]{};
    uint8_t forage_ty_[2]{};
    uint8_t mine_floor_ = 1;
    uint8_t bundle_mask_ = 0;
    uint8_t npc_hearts_[4]{};
    uint8_t npc_gifted_mask_ = 0;
    uint8_t npc_gifts_week_[4]{};
    uint16_t skill_xp_[4]{};
    uint16_t skill_xp_combat_ = 0;
    uint8_t prof_lv5_[5]{};
    uint8_t journal_page_ = 0;
    uint8_t farm_map_ = 0;
    uint8_t eggs_by_breed_[4]{};
    uint8_t fish_bag_[4]{};
    uint8_t item_q_[4][4]{};
    LastShipBatch last_ship_{};
    uint8_t hay_ = 8;
    uint8_t animal_hearts_[8]{};
    uint8_t animal_fed_mask_ = 0;
    uint8_t ranch_tools_mask_ = 0;
    uint8_t coop_trough_ = 0;
    int hp_ = 100;
    int max_hp_ = 100;
    int max_energy_ = 2500;
    uint8_t coal_ = 4;
    uint8_t bars_v14_[3]{};
    uint8_t artisan_v14_[3]{};
    uint16_t machine_sec_[4]{};
    uint8_t machine_ready_mask_ = 0;
    uint8_t machine_out_tier_[4]{};
    uint8_t upgrade_tool_ = 0;
    uint8_t upgrade_days_ = 0;
    uint8_t fert_type_ = 0;
    uint8_t fert_stock_[3]{};
    uint8_t stardrops_ = 0;
    GhTile gh_tiles_[kGhW * kGhH]{};
    // Indoor Coop, Playable Mine & Greenhouse state!
    bool in_coop_ = false;
    bool in_mine_ = false;
    bool in_greenhouse_ = false;
    enum class MineGoal : uint8_t { None = 0, Rock, Slime, Ladder, Elevator, Exit };
    MineGoal mine_goal_ = MineGoal::None;
    int mine_goal_idx_ = -1;
    float mine_tx_ = 4.0f, mine_ty_ = 6.0f;
    uint8_t mine_peak_floor_ = 1;
    void startWalkToMine();
    uint8_t mine_rock_active_[6]{};
    uint8_t mine_rock_tx_[6]{};
    uint8_t mine_rock_ty_[6]{};
    uint8_t mine_ladder_open_ = 0;
    uint8_t mine_ladder_tx_ = 5, mine_ladder_ty_ = 4;
    struct MineSlime { float x, y; int hp; bool alive; float hit_flash; };
    MineSlime slimes_[2]{};
    float mine_iframe_ = 0.0f;
    float mine_sword_timer_ = 0.0f;
    uint8_t wood_ = 0;
    uint8_t stone_ = 0;
    uint8_t ore_copper_ = 0;
    uint8_t ore_iron_ = 0;
    uint8_t ore_gold_ = 0;
    uint8_t bars_ = 0;
    uint8_t artisan_ = 0;
    uint8_t machines_mask_ = 0;
    uint8_t tv_checked_ = 0;
    int8_t daily_luck_ = 0;
    uint8_t greenhouse_ = 0;
    uint8_t rock_active_[3]{};
    uint8_t rock_tx_[3]{};
    uint8_t rock_ty_[3]{};
    uint32_t shipped_pending_ = 0;
    uint32_t shipped_total_ = 0;
    uint32_t last_ship_batch_ = 0;
    uint16_t shipped_cats_ = 0;
    uint16_t last_faint_fine_ = 0;
    uint8_t withered_last_ = 0;
    uint8_t crow_ate_last_ = 0;
    uint8_t tree_chops_ = 0;
    int tree_chop_tx_ = -1, tree_chop_ty_ = -1;
    float rest_timer_ = 0.0f;
    uint8_t rest_kind_ = 0; // 0=snack/meal, 1=tea, 2=ale
    Chicken cow_{};
    Chicken cat_{};
    Chicken dog_{};
    Chicken duck_{};
    Chicken rabbit_{};
    Chicken sheep_{};
    Chicken goat_{};
    Chicken pig_{};
    Chicken horse_{};
    enum class UiMode : uint8_t {
        None = 0,
        Settings,
        SettingsMore,
        ResetConfirm,
        CreatorLook,
        CreatorNames,
        Keyboard,
        Ranch,
        NpcDialog,
        RestMenu,
        Journal,
        MapSelect,
    };
    UiMode ui_mode_ = UiMode::None;
    uint8_t active_npc_ = 0;      // 0=Pierre, 1=Robin, 2=Marnie, 3=Lewis
    bool in_town_ = false;
    float town_x_ = 6.0f, town_y_ = 8.8f;
    float town_tx_ = 6.0f, town_ty_ = 8.8f;
    bool town_walking_ = false;
    int town_target_npc_ = -1;
    bool town_exit_on_arrive_ = false;
    bool returning_from_town_ = false;
    enum class FadePhase : uint8_t { None = 0, Out, In };
    enum class FadeAction : uint8_t { None = 0, ToTown, ToFarm };
    FadePhase fade_phase_ = FadePhase::None;
    FadeAction fade_action_ = FadeAction::None;
    float fade_alpha_ = 0.0f;
    void beginSceneFade(FadeAction act);
    float town_cam_x_ = 160.0f;
    uint8_t town_quest_done_ = 0;
    uint8_t quest_fish_start_ = 0;
    // Real city weather & circadian rhythm
    uint8_t city_idx_ = 0;        // 0=Shanghai default
    bool weather_valid_ = false;
    float weather_temp_c_ = 12.0f;
    uint8_t weather_wmo_ = 0;
    int sunrise_min_ = 420;       // 07:00 default
    int sunset_min_ = 1020;       // 17:00 default
    uint8_t took_midday_nap_ = 0;
    uint8_t slept_on_time_ = 1;
    bool nap_is_midday_ = false;
    bool nap_is_night_ = false;
    float night_owl_sec_ = 0.0f;  // "Owl +1h" button: stays awake 1 real hour & blocks AI sleep!
    float ai_idle_sec_ = 0.0f;    // Cozy idle stroll timer when AI has nothing urgent to do!
    int nap_goal_energy_ = 125;
    float drowsy_toast_timer_ = 0.0f;
    uint8_t creator_page_ = 0;    // 0..3 (2 big rows per page!)
    uint8_t ranch_page_ = 0;      // 0..2 (3 big cards per page!)
    uint8_t preview_dir_ = 0;     // 0=down, 1=up, 2=right
    uint8_t edit_field_ = 0;      // 0=farmer, 1=farm, 2=pet
    bool kbd_upper_ = false;
    char kbd_buf_[12]{};
    // V8 Character & Ranch state
    uint8_t char_gender_ = 0;
    uint8_t char_skin_ = 0;
    uint8_t char_hair_ = 0;
    uint8_t char_hair_col_ = 0;
    uint8_t char_shirt_ = 0;
    uint8_t char_hat_ = 1;
    uint8_t char_pants_ = 0;
    uint8_t pet_choice_ = 2;
    char farmer_name_[12] = "Alex";
    char farm_name_[12] = "Pocket";
    char pet_name_[12] = "Mochi";
    uint8_t chicken_breed_[kChickenCount] = {0, 1};
    uint8_t cow_breed_ = 0;
    uint8_t duck_owned_ = 0;
    uint8_t rabbit_owned_ = 0;
    uint8_t pasture_mask_ = 0;
    uint8_t extra_petted_ = 0;
    uint8_t duck_eggs_ = 0;
    uint8_t wool_ = 0;
    uint8_t goat_milk_ = 0;
    uint8_t truffles_ = 0;
    bool realtime_clock_ = false;
    bool time_synced_ = false;
    uint8_t real_month_ = 0;
    uint8_t real_mday_ = 0;
    uint32_t last_real_ymd_ = 0;
    bool sfx_muted_ = false;
    char last_ai_outcome_[24] = "OK";

    // Clock in minutes since midnight (360 = 06:00, 1440 = 24:00)
    float clock_min_ = 360.0f;
    float time_sec_ = 0.0f;
    bool save_dirty_ = false;

    // Interior room state (farmhouse!)
    bool in_house_ = false;
    int room_tx_ = 4, room_ty_ = 6;
    float rx_ = 4.0f, ry_ = 6.0f;
    enum class PendingTarget : uint8_t {
        None = 0,
        Tile,
        Chicken,
        Cow,
        Egg,
        DoorToNap,
        DoorToSleep,
        RoomNap,
        RoomBed,
        RoomExit,
        ToTown,
        ToMine,
    };
    PendingTarget target_kind_ = PendingTarget::None;

    // Sleep & nap transition banner timers (> 0 shows cozy card)
    float sleep_banner_ = 0.0f;
    float nap_banner_ = 0.0f;
    float nap_duration_ = 1200.0f;
    int nap_start_energy_ = 0;
    bool exit_after_nap_ = false;
    int last_nap_gain_ = 0;
    int last_grown_ = 0;

    // Player smooth position in tile coords (outdoor)
    int player_tx_ = 12, player_ty_ = 9;
    float px_ = 12.0f, py_ = 9.0f;
    int dir_ = 0; // 0=down, 1=up, 2=right, 3=left
    float walk_anim_ = 0.0f;

    // Camera center in world px
    float cam_x_ = 12.5f * kTilePx;
    float cam_y_ = 9.5f * kTilePx;

    // Path queue + pending interaction target
    int8_t path_x_[kMaxPathLen]{};
    int8_t path_y_[kMaxPathLen]{};
    int path_head_ = 0, path_len_ = 0;
    int target_tx_ = 0, target_ty_ = 0;

    Particle particles_[kMaxParticles]{};
    Popup popups_[kMaxPopups]{};
    Chicken chickens_[kChickenCount]{};
    uint8_t ai_status_ = 0; // 0=off,1=connecting,2=ready,3=thinking,4=error
    bool ai_enabled_ = false;
    bool ai_toggle_req_ = false;
    bool ai_reset_req_ = false;
    uint8_t ai_fish_streak_ = 0; // Anti-fixation: encourage AI to vary Town/Upgrades/Tea after 3 casts in a row!
    // Boot loading cutscene (smoothly bridges Wi-Fi, SNTP & Open-Meteo sync!)
    bool boot_splash_ = false;
    uint8_t boot_stage_ = 0;
    float boot_elapsed_ = 0.0f;
    float boot_done_timer_ = 0.0f;
    float boot_prog_ = 0.12f;
    char boot_msg_[32] = "Connecting Wi-Fi...";
    char ai_reason_[48]{};
    int ai_reason_w_ = 0;
    float ai_reason_timer_ = 0.0f;
    SfxCallback sfx_cb_ = nullptr;
    uint32_t rng_ = 0xFA241984u;
};

} // namespace farm
