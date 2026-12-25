#include "farm_world.h"
#include "hud_font.h"

#ifdef HAS_MOONLIGHT_ASSETS
#include "generated_assets.h"
#endif

#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#endif
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace farm {

namespace {

using raw_hw::kScreenH;
using raw_hw::kScreenW;
using raw_hw::rgb565be;

constexpr int kBaseMaxEnergy = 2500; // Generous stamina pool (Stardrops grow up to 2700!)
constexpr int kMaxEnergyCap = 2700;
constexpr float kPowerNapSec = 1200.0f; // Real 20-minute human power nap!
constexpr float kLunchNapSec = 3600.0f; // Real 1-hour human lunch nap (11:00-15:30)!
static constexpr const char* kRestNames[4] = {"Snack", "Meal", "Tea", "Ale"};
static constexpr uint16_t kRestCosts[4] = {45, 110, 35, 80};
static constexpr uint16_t kRestGains[4] = {65, 180, 120, 150};
static constexpr const char* kMapNames[4] = {"Standard", "Riverland", "Forest", "Hill-top"};
static constexpr const char* kMapDesc[4] = {"Balanced soil", "Extra fish!", "Forage & wood", "Ore & quarry"};
static constexpr const char* kFertNames[3] = {"Basic", "Speed", "Retain"};
static constexpr uint16_t kFertCosts[3] = {20, 40, 30};
static constexpr uint16_t kBarPrices[3] = {60, 120, 250};     // Copper, Iron, Gold
static constexpr uint16_t kArtisanPrices[3] = {190, 230, 300}; // Mayo, Cheese, Wine
static constexpr uint16_t kMachineTimes[4] = {25, 20, 25, 35}; // Furnace, Mayo, Cheese, Keg (sec)
static constexpr uint8_t kNpcBdaySeason[4] = {0, 2, 2, 0};     // Pierre Spr26, Robin Fal21, Marnie Fal18, Lewis Spr7
static constexpr uint8_t kNpcBdayDay[4] = {26, 21, 18, 7};
constexpr int kHayBundleCost = 50; // 4 Hay at Marnie!
constexpr int kPailCost = 200;
constexpr int kShearsCost = 250;
static constexpr const char* kProfNames[5][2] = {
    {"Tiller", "Rancher"}, {"Fisher", "Trapper"}, {"Forester", "Gatherer"},
    {"Miner", "Geologist"}, {"Fighter", "Scout"}
};
constexpr int kCityCount = 5;
static constexpr const char* kCityNames[kCityCount] = {"Shanghai", "Beijing", "Hangzhou", "Shenzhen", "Tokyo"};
static constexpr const char* kNpcNames[4] = {"Pierre", "Robin", "Marnie", "Lewis"};
static constexpr float kNpcX[4] = {4.0f, 13.8f, 16.6f, 6.6f};
static constexpr float kNpcY[4] = {7.2f, 7.2f, 7.5f, 8.6f};
static constexpr const char* kNpcHello[4] = {
    "20% off seeds!", "Farm upgrades?", "Ranch & pets!", "Daily town quest!"
};
constexpr int kGoldenEggSellPrice = 150;
constexpr int kMilkSellPrice = 125;
constexpr int kDuckEggPrice = 130;
constexpr int kWoolPrice = 160;
constexpr int kGoatMilkPrice = 210;
constexpr int kTrufflePrice = 320;
constexpr int kSprinklerCost = 200;
static constexpr uint16_t kChickenBreedCosts[4] = {0, 120, 350, 600};
static constexpr uint16_t kChickenEggPrices[4] = {50, 65, 100, 180};
static constexpr const char* kChickenBreedNames[4] = {"White", "Brown", "Blue", "Void"};
constexpr int kDuckCost = 300;
constexpr int kRabbitCost = 450;
constexpr int kSheepCost = 500;
constexpr int kGoatCost = 650;
constexpr int kPigCost = 800;
constexpr int kHorseCost = 1200;
constexpr int kSprinklerTx = 11;
constexpr int kSprinklerTy = 13;
static constexpr const char* kFishNames[4] = {"CARP", "TUNA", "BASS", "PUFFER"};
static constexpr uint16_t kFishPrices[4] = {40, 60, 75, 110};
static constexpr const char* kTrashNames[4] = {"NEWS", "GLASS", "CAN", "WOOD"};
static constexpr const char* kForageNames[4] = {"LEEK", "PEA", "SHROOM", "YAM"};
static constexpr uint16_t kForagePrices[4] = {40, 50, 60, 70};
static constexpr const char* kMachineNames[5] = {"Furnace", "Mayo", "Cheese", "Keg", "CrabPot"};
static constexpr const char* kLuckNames[4] = {"Bad", "Okay", "Good", "Great!"};
static constexpr uint16_t kCanCosts[3] = {180, 360, 600};
constexpr int kRoomW = 10;
constexpr int kRoomH = 8;
constexpr int kRoomOx = (kScreenW - kRoomW * kTilePx) / 2; // 74
constexpr int kRoomOy = (kScreenH - kRoomH * kTilePx) / 2; // 105

struct CropSpec {
    const char* name;
    uint16_t seed_cost;
    uint16_t sell_price;
    uint8_t days_to_grow;
    uint8_t season_mask; // bit 0=Spring, 1=Summer, 2=Fall, 3=Winter
};

static constexpr CropSpec kCrops[kCropCount] = {
    {"PARSNIP",  20,  35,  4, 0x01}, // Spring 4d
    {"CAULI",    80, 175, 12, 0x01}, // Spring 12d
    {"BERRY",    80, 120,  7, 0x04}, // Fall 7d
    {"MELON",    80, 250, 12, 0x02}, // Summer 12d
    {"PUMPKIN", 100, 320, 13, 0x04}, // Fall 13d (year-round in Greenhouse!)
};

static constexpr const char* kSeasonNames[4] = {"Spring", "Summer", "Fall", "Winter"};
static constexpr const char* kSeasonShort[4] = {"Spr", "Sum", "Fal", "Win"};
static constexpr const char* kMonthShort[12] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};

enum SfxId : uint8_t {
    kSfxClick = 0,
    kSfxHoe = 1,
    kSfxWater = 2,
    kSfxPlant = 3,
    kSfxHarvest = 4,
    kSfxCoin = 5,
    kSfxPet = 6,
    kSfxEgg = 7,
    kSfxDoor = 8,
    kSfxSleep = 9,
    kSfxError = 10,
    kSfxMeow = 11,
    kSfxWoof = 12,
};

#ifndef HAS_MOONLIGHT_ASSETS
inline uint16_t darken_tint(uint16_t be, uint8_t shade_dim)
{
    if (shade_dim == 0) return be;
    const uint16_t c = static_cast<uint16_t>((be >> 8) | (be << 8));
    const int keep = 256 - shade_dim;
    int r = (((c >> 11) & 31) * keep) >> 8;
    int g = (((c >> 5) & 63) * (keep + (shade_dim >> 4))) >> 8;
    int b = ((c & 31) * (keep + (shade_dim >> 2))) >> 8;
    if (r > 31) r = 31;
    if (g > 63) g = 63;
    if (b > 31) b = 31;
    const uint16_t o = static_cast<uint16_t>((r << 11) | (g << 5) | b);
    return static_cast<uint16_t>((o >> 8) | (o << 8));
}
#endif

inline bool tile_ok_for_chicken(const FarmTile* tiles, int tx, int ty)
{
    if (tx < 1 || tx >= kMapW - 1 || ty < 1 || ty >= kMapH - 1) return false;
    const auto k = static_cast<TileKind>(tiles[ty * kMapW + tx].kind);
    return k == TileKind::GrassA || k == TileKind::GrassB || k == TileKind::Path;
}

} // namespace

void FarmWorld::init(const SaveBlob* saved, bool migrated_v2)
{
#ifdef HAS_MOONLIGHT_ASSETS
#ifdef ESP_PLATFORM
    if (!shaded_house_) shaded_house_ = static_cast<uint16_t*>(heap_caps_malloc(mv_assets::kHouseW * mv_assets::kHouseH * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_tree_)  shaded_tree_  = static_cast<uint16_t*>(heap_caps_malloc(mv_assets::kTreeW * mv_assets::kTreeH * sizeof(uint16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (!shaded_crops_) shaded_crops_ = static_cast<uint16_t*>(heap_caps_malloc(mv_assets::kCropFrames * 16 * 32 * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_props_) shaded_props_ = static_cast<uint16_t*>(heap_caps_malloc((3 * 16 * 32 + 32 * 32) * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_cow_)   shaded_cow_   = static_cast<uint16_t*>(heap_caps_malloc(4 * 32 * 32 * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_cat_)   shaded_cat_   = static_cast<uint16_t*>(heap_caps_malloc(3 * 32 * 32 * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_dog_)   shaded_dog_   = static_cast<uint16_t*>(heap_caps_malloc(3 * 32 * 32 * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!custom_farmer_)       custom_farmer_       = static_cast<uint16_t*>(heap_caps_malloc(6 * 16 * 32 * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_chick_breeds_) shaded_chick_breeds_ = static_cast<uint16_t*>(heap_caps_malloc(4 * 4 * 16 * 16 * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_duck_)         shaded_duck_         = static_cast<uint16_t*>(heap_caps_malloc(4 * 16 * 16 * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_rabbit_)       shaded_rabbit_       = static_cast<uint16_t*>(heap_caps_malloc(4 * 16 * 16 * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_cow_brown_)    shaded_cow_brown_    = static_cast<uint16_t*>(heap_caps_malloc(4 * 32 * 32 * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_sheep_)        shaded_sheep_        = static_cast<uint16_t*>(heap_caps_malloc(4 * 32 * 32 * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_goat_)         shaded_goat_         = static_cast<uint16_t*>(heap_caps_malloc(4 * 32 * 32 * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_pig_)          shaded_pig_          = static_cast<uint16_t*>(heap_caps_malloc(4 * 32 * 32 * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_horse_)        shaded_horse_        = static_cast<uint16_t*>(heap_caps_malloc(3 * 32 * 32 * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_town_)         shaded_town_         = static_cast<uint16_t*>(heap_caps_malloc(mv_assets::kTownW * mv_assets::kTownH * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_npcs_)         shaded_npcs_         = static_cast<uint16_t*>(heap_caps_malloc(mv_assets::kTownNpcCount * 4 * 16 * 32 * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_coop_)         shaded_coop_         = static_cast<uint16_t*>(heap_caps_malloc(mv_assets::kCoopW * mv_assets::kCoopH * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_silo_)         shaded_silo_         = static_cast<uint16_t*>(heap_caps_malloc(mv_assets::kSiloW * mv_assets::kSiloH * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_gh_broken_)    shaded_gh_broken_    = static_cast<uint16_t*>(heap_caps_malloc(mv_assets::kGhExtW * mv_assets::kGhBrokenH * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_gh_fixed_)     shaded_gh_fixed_     = static_cast<uint16_t*>(heap_caps_malloc(mv_assets::kGhExtW * mv_assets::kGhFixedH * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_mine_arch_)    shaded_mine_arch_    = static_cast<uint16_t*>(heap_caps_malloc(mv_assets::kMineArchW * mv_assets::kMineArchH * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_stump_)        shaded_stump_        = static_cast<uint16_t*>(heap_caps_malloc(16 * 32 * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_maple_)        shaded_maple_        = static_cast<uint16_t*>(heap_caps_malloc(mv_assets::kTreeW * mv_assets::kTreeH * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_pine_)         shaded_pine_         = static_cast<uint16_t*>(heap_caps_malloc(mv_assets::kTreeW * mv_assets::kTreeH * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_debris_)       shaded_debris_       = static_cast<uint16_t*>(heap_caps_malloc((8 * 256 + 2 * mv_assets::kGrassTuftW * mv_assets::kGrassTuftH) * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!shaded_soil_edge_)    shaded_soil_edge_    = static_cast<uint16_t*>(heap_caps_malloc(16 * 256 * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!icon_tools_)          icon_tools_          = static_cast<uint16_t*>(heap_caps_malloc(5 * 24 * 24 * sizeof(uint16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (!clock_scaled_) clock_scaled_ = static_cast<uint16_t*>(heap_caps_malloc(115 * 102 * sizeof(uint16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
#else
    if (!shaded_house_) shaded_house_ = new uint16_t[mv_assets::kHouseW * mv_assets::kHouseH];
    if (!shaded_tree_)  shaded_tree_  = new uint16_t[mv_assets::kTreeW * mv_assets::kTreeH];
    if (!shaded_crops_) shaded_crops_ = new uint16_t[mv_assets::kCropFrames * 16 * 32];
    if (!shaded_props_) shaded_props_ = new uint16_t[3 * 16 * 32 + 32 * 32];
    if (!shaded_cow_)   shaded_cow_   = new uint16_t[4 * 32 * 32];
    if (!shaded_cat_)   shaded_cat_   = new uint16_t[3 * 32 * 32];
    if (!shaded_dog_)   shaded_dog_   = new uint16_t[3 * 32 * 32];
    if (!custom_farmer_)       custom_farmer_       = new uint16_t[6 * 16 * 32];
    if (!shaded_chick_breeds_) shaded_chick_breeds_ = new uint16_t[4 * 4 * 16 * 16];
    if (!shaded_duck_)         shaded_duck_         = new uint16_t[4 * 16 * 16];
    if (!shaded_rabbit_)       shaded_rabbit_       = new uint16_t[4 * 16 * 16];
    if (!shaded_cow_brown_)    shaded_cow_brown_    = new uint16_t[4 * 32 * 32];
    if (!shaded_sheep_)        shaded_sheep_        = new uint16_t[4 * 32 * 32];
    if (!shaded_goat_)         shaded_goat_         = new uint16_t[4 * 32 * 32];
    if (!shaded_pig_)          shaded_pig_          = new uint16_t[4 * 32 * 32];
    if (!shaded_horse_)        shaded_horse_        = new uint16_t[3 * 32 * 32];
    if (!shaded_town_)         shaded_town_         = new uint16_t[mv_assets::kTownW * mv_assets::kTownH];
    if (!shaded_npcs_)         shaded_npcs_         = new uint16_t[mv_assets::kTownNpcCount * 4 * 16 * 32];
    if (!shaded_coop_)         shaded_coop_         = new uint16_t[mv_assets::kCoopW * mv_assets::kCoopH];
    if (!shaded_silo_)         shaded_silo_         = new uint16_t[mv_assets::kSiloW * mv_assets::kSiloH];
    if (!shaded_gh_broken_)    shaded_gh_broken_    = new uint16_t[mv_assets::kGhExtW * mv_assets::kGhBrokenH];
    if (!shaded_gh_fixed_)     shaded_gh_fixed_     = new uint16_t[mv_assets::kGhExtW * mv_assets::kGhFixedH];
    if (!shaded_mine_arch_)    shaded_mine_arch_    = new uint16_t[mv_assets::kMineArchW * mv_assets::kMineArchH];
    if (!shaded_stump_)        shaded_stump_        = new uint16_t[16 * 32];
    if (!shaded_maple_)        shaded_maple_        = new uint16_t[mv_assets::kTreeW * mv_assets::kTreeH];
    if (!shaded_pine_)         shaded_pine_         = new uint16_t[mv_assets::kTreeW * mv_assets::kTreeH];
    if (!shaded_debris_)       shaded_debris_       = new uint16_t[8 * 256 + 2 * mv_assets::kGrassTuftW * mv_assets::kGrassTuftH];
    if (!shaded_soil_edge_)    shaded_soil_edge_    = new uint16_t[16 * 256];
    if (!icon_tools_)          icon_tools_          = new uint16_t[5 * 24 * 24];
    if (!clock_scaled_) clock_scaled_ = new uint16_t[115 * 102];
#endif
    if (icon_tools_) {
        for (int t = 0; t < 5; ++t) {
            const uint16_t* src = mv_assets::kToolIcons + t * 256;
            uint16_t* dst_ic = icon_tools_ + t * (24 * 24);
            for (int y = 0; y < 24; ++y) {
                const int sy = (y * 16) / 24;
                for (int x = 0; x < 24; ++x) {
                    const int sx = (x * 16) / 24;
                    dst_ic[y * 24 + x] = src[sy * 16 + sx];
                }
            }
        }
    }
    if (clock_scaled_) {
        for (int y = 0; y < 102; ++y) {
            const int sy = (y * mv_assets::kClockH) / 102;
            uint8_t x0 = 115, x1 = 0;
            for (int x = 0; x < 115; ++x) {
                const int sx = (x * mv_assets::kClockW) / 115;
                const uint16_t px = mv_assets::kClockBg[sy * mv_assets::kClockW + sx];
                clock_scaled_[y * 115 + x] = px;
                if (px != kTransparentBe) {
                    if (x < x0) x0 = static_cast<uint8_t>(x);
                    if (x + 1 > x1) x1 = static_cast<uint8_t>(x + 1);
                }
            }
            clock_x0_[y] = x0;
            clock_x1_[y] = x1;
        }
    }
    auto scale16to24 = [](const uint16_t* ic, uint16_t* dst) {
        for (int y = 0; y < 24; ++y) {
            const int sy = (y * 16) / 24;
            for (int x = 0; x < 24; ++x) {
                const int sx = (x * 16) / 24;
                dst[y * 24 + x] = ic[sy * 16 + sx];
            }
        }
    };
    scale16to24(mv_assets::kEgg, icon_egg_);
    for (int i = 0; i < kCropCount; ++i) {
        scale16to24(mv_assets::kCropIcons + i * 256, icon_crops_[i]);
    }
#else
    atlas_.init();
#endif
    cached_shade_ = 255;
    cached_season_ = 255;
    in_house_ = false;
    in_town_ = false;
    in_coop_ = false;
    in_mine_ = false;
    in_greenhouse_ = false;
    touch_held_ = false;
    mine_iframe_ = 0.0f;
    mine_sword_timer_ = 0.0f;
    town_walking_ = false;
    town_target_npc_ = -1;
    town_exit_on_arrive_ = false;
    returning_from_town_ = false;
    fade_phase_ = FadePhase::None;
    fade_action_ = FadeAction::None;
    fade_alpha_ = 0.0f;
    town_cam_x_ = 234.0f;
    drowsy_toast_timer_ = 0.0f;
    nap_is_midday_ = false;
    nap_is_night_ = false;
    night_owl_sec_ = 0.0f;
    ai_idle_sec_ = 0.0f;
    nap_goal_energy_ = 220;
    fish_state_ = FishState::Idle;
    fish_timer_ = 0.0f;
    ai_fishing_ = false;
    ai_fish_react_ = 0.0f;
    ai_fish_report_ready_ = false;
    ai_fish_report_[0] = '\0';
    rest_timer_ = 0.0f;
    rest_kind_ = 0;
    path_head_ = 0;
    path_len_ = 0;
    target_kind_ = PendingTarget::None;

    chickens_[0] = {4.3f, 10.6f, 4.3f, 10.6f, 0.8f, false, 0.0f, false, 0.0f};
    chickens_[1] = {18.5f, 9.0f, 18.5f, 9.0f, 1.4f, true, 0.5f, false, 0.0f};
    cow_ = {3.8f, 12.2f, 3.8f, 12.2f, 1.2f, false, 0.0f, false, 0.0f};
    cat_ = {9.4f, 8.9f, 9.4f, 8.9f, 2.0f, false, 0.0f, false, 0.0f};
    dog_ = {15.4f, 8.9f, 15.4f, 8.9f, 1.6f, true, 0.0f, false, 0.0f};
    duck_ = {16.9f, 12.6f, 16.9f, 12.6f, 1.5f, false, 0.0f, false, 0.0f};
    rabbit_ = {4.8f, 14.5f, 4.8f, 14.5f, 1.8f, false, 0.0f, false, 0.0f};
    sheep_ = {18.0f, 16.4f, 18.0f, 16.4f, 2.2f, true, 0.0f, false, 0.0f};
    goat_ = {14.0f, 17.0f, 14.0f, 17.0f, 1.9f, false, 0.0f, false, 0.0f};
    pig_ = {9.5f, 17.0f, 9.5f, 17.0f, 2.1f, false, 0.0f, false, 0.0f};
    horse_ = {19.6f, 8.2f, 19.6f, 8.2f, 2.6f, true, 0.0f, false, 0.0f};
    ui_mode_ = UiMode::None;
    preview_dir_ = 0;
    sleep_banner_ = 0.0f;
    nap_banner_ = 0.0f;
    exit_after_nap_ = false;
    reset_confirm_timer_ = 0.0f;
    fish_icon_timer_ = 0.0f;

    if (saved && saved->magic == 0x5046524Du && saved->version == kSaveVersion) {
        day_ = saved->day;
        gold_ = saved->gold;
        const int loaded_max = saved->max_energy ? saved->max_energy : kBaseMaxEnergy;
        max_energy_ = std::clamp<int>(loaded_max, kBaseMaxEnergy, kMaxEnergyCap);
        const int loaded_e = saved->energy_u16 ? saved->energy_u16 : saved->energy;
        if (loaded_max < kBaseMaxEnergy) {
            energy_ = max_energy_;
            save_dirty_ = true;
        } else {
            energy_ = std::clamp<int>(loaded_e, 0, max_energy_);
        }
        hp_ = std::clamp<int>(saved->hp ? saved->hp : 100, 1, 200);
        max_hp_ = std::clamp<int>(saved->max_hp ? saved->max_hp : 100, 100, 200);
        farm_map_ = saved->farm_map & 3u;
        std::memcpy(eggs_by_breed_, saved->eggs_by_breed, sizeof(eggs_by_breed_));
        std::memcpy(fish_bag_, saved->fish_bag, sizeof(fish_bag_));
        std::memcpy(item_q_, saved->item_q, sizeof(item_q_));
        last_ship_ = saved->last_ship;
        hay_ = saved->hay;
        std::memcpy(animal_hearts_, saved->animal_hearts, sizeof(animal_hearts_));
        animal_fed_mask_ = saved->animal_fed_mask;
        ranch_tools_mask_ = saved->ranch_tools_mask;
        coop_trough_ = saved->coop_trough;
        coal_ = saved->coal;
        std::memcpy(bars_v14_, saved->bars_v14, sizeof(bars_v14_));
        std::memcpy(artisan_v14_, saved->artisan_v14, sizeof(artisan_v14_));
        std::memcpy(machine_sec_, saved->machine_sec, sizeof(machine_sec_));
        machine_ready_mask_ = saved->machine_ready_mask;
        std::memcpy(machine_out_tier_, saved->machine_out_tier, sizeof(machine_out_tier_));
        skill_xp_combat_ = saved->skill_xp_combat;
        std::memcpy(prof_lv5_, saved->prof_lv5, sizeof(prof_lv5_));
        std::memcpy(npc_gifts_week_, saved->npc_gifts_week, sizeof(npc_gifts_week_));
        upgrade_tool_ = saved->upgrade_tool;
        upgrade_days_ = saved->upgrade_days;
        fert_type_ = saved->fert_type & 3u;
        std::memcpy(fert_stock_, saved->fert_stock, sizeof(fert_stock_));
        stardrops_ = saved->stardrops;
        std::memcpy(gh_tiles_, saved->gh_tiles, sizeof(gh_tiles_));
        snacks_ = saved->snacks;
        meals_ = saved->meals;
        tea_ = saved->tea;
        drinks_ = saved->drinks;
        trash_ = saved->trash;
        forage_bag_ = saved->forage_bag;
        for (int i = 0; i < 2; ++i) {
            forage_active_[i] = saved->forage_active[i];
            forage_tx_[i] = saved->forage_tx[i];
            forage_ty_[i] = saved->forage_ty[i];
        }
        mine_floor_ = std::max<uint8_t>(1, saved->mine_floor);
        bundle_mask_ = saved->bundle_mask;
        for (int i = 0; i < 4; ++i) {
            npc_hearts_[i] = std::min<uint8_t>(10, saved->npc_hearts[i]);
            skill_xp_[i] = saved->skill_xp[i];
        }
        npc_gifted_mask_ = saved->npc_gifted_mask;
        wood_ = saved->wood;
        stone_ = saved->stone;
        ore_copper_ = saved->ore_copper;
        ore_iron_ = saved->ore_iron;
        ore_gold_ = saved->ore_gold;
        bars_ = saved->bars;
        artisan_ = saved->artisan;
        machines_mask_ = saved->machines_mask;
        tv_checked_ = saved->tv_checked;
        daily_luck_ = std::clamp<int8_t>(saved->daily_luck, -1, 2);
        greenhouse_ = saved->greenhouse ? 1 : 0;
        shipped_pending_ = saved->shipped_pending;
        shipped_total_ = saved->shipped_total;
        last_ship_batch_ = saved->last_ship_batch;
        shipped_cats_ = saved->shipped_cats;
        last_faint_fine_ = saved->last_faint_fine;
        withered_last_ = saved->withered_last;
        crow_ate_last_ = saved->crow_ate_last;
        for (int i = 0; i < 3; ++i) {
            rock_active_[i] = saved->rock_active[i];
            rock_tx_[i] = saved->rock_tx[i];
            rock_ty_[i] = saved->rock_ty[i];
        }
        water_ = saved->water;
        raining_ = saved->raining != 0;
        selected_crop_ = saved->selected_crop % kCropCount;
        std::memcpy(seeds_, saved->seeds, sizeof(seeds_));
        std::memcpy(harvested_, saved->harvested, sizeof(harvested_));
        player_tx_ = std::clamp<int>(saved->player_x, 1, kMapW - 2);
        player_ty_ = std::clamp<int>(saved->player_y, 1, kMapH - 2);
        std::memcpy(tiles_, saved->tiles, sizeof(tiles_));
        eggs_ = saved->eggs;
        golden_eggs_ = saved->golden_eggs;
        milk_ = saved->milk;
        cow_.petted = (saved->cow_petted != 0);
        sprinkler_lv_ = saved->sprinkler_lv;
        can_lv_ = std::min<uint8_t>(3, saved->can_lv);
        fish_caught_ = saved->fish_caught;
        realtime_clock_ = (saved->realtime_clock != 0);
        sfx_muted_ = (saved->sfx_muted != 0);
        last_real_ymd_ = saved->last_real_ymd;
        char_gender_ = saved->char_gender & 1u;
        char_skin_ = saved->char_skin % 6;
        char_hair_ = saved->char_hair % 12;
        char_hair_col_ = saved->char_hair_col % 8;
        char_shirt_ = saved->char_shirt % 12;
        char_hat_ = saved->char_hat % 8;
        char_pants_ = saved->char_pants % 6;
        pet_choice_ = std::min<uint8_t>(2, saved->pet_choice);
        std::snprintf(farmer_name_, sizeof(farmer_name_), "%s", saved->farmer_name[0] ? saved->farmer_name : "Alex");
        std::snprintf(farm_name_, sizeof(farm_name_), "%s", saved->farm_name[0] ? saved->farm_name : "Pocket");
        std::snprintf(pet_name_, sizeof(pet_name_), "%s", saved->pet_name[0] ? saved->pet_name : "Mochi");
        for (int i = 0; i < kChickenCount; ++i) chicken_breed_[i] = saved->chicken_breed[i] & 3u;
        cow_breed_ = saved->cow_breed & 1u;
        duck_owned_ = saved->duck_owned ? 1 : 0;
        rabbit_owned_ = saved->rabbit_owned ? 1 : 0;
        pasture_mask_ = saved->pasture_mask;
        extra_petted_ = saved->extra_petted;
        duck_eggs_ = saved->duck_eggs;
        wool_ = saved->wool;
        goat_milk_ = saved->goat_milk;
        truffles_ = saved->truffles;
        city_idx_ = saved->city_idx % kCityCount;
        took_midday_nap_ = saved->took_midday_nap ? 1 : 0;
        slept_on_time_ = saved->slept_on_time ? 1 : 0;
        town_quest_done_ = saved->quest_done ? 1 : 0;
        quest_fish_start_ = saved->quest_fish_start;
        for (int i = 0; i < kChickenCount; ++i) {
            chickens_[i].petted = (saved->petted_mask & (1u << i)) != 0;
            egg_active_[i] = saved->egg_active[i];
            egg_golden_[i] = saved->egg_golden[i];
            egg_tx_[i] = saved->egg_tx[i];
            egg_ty_[i] = saved->egg_ty[i];
        }
        if (migrated_v2) {
            expandMapBorder();
            if (eggs_ == 0 && !egg_active_[0] && !egg_active_[1]) {
                spawnEggNear(0, false);
            }
            save_dirty_ = true;
        }
#ifdef HAS_MOONLIGHT_ASSETS
        // Ensure existing saves have a clear, unobstructed NE Mine cave entrance & fork path!
        for (int y = 3; y <= 6; ++y) {
            for (int x = 26; x <= 30; ++x) {
                FarmTile& mt = tiles_[y * kMapW + x];
                if (mt.kind == static_cast<uint8_t>(TileKind::Tree)) mt.kind = static_cast<uint8_t>(TileKind::GrassA);
            }
        }
        for (int y = 6; y <= 8; ++y) {
            FarmTile& pt = tiles_[y * kMapW + 26];
            if (pt.kind == static_cast<uint8_t>(TileKind::GrassA) || pt.kind == static_cast<uint8_t>(TileKind::GrassB))
                pt.kind = static_cast<uint8_t>(TileKind::Path);
        }
        for (int x = 27; x <= 28; ++x) {
            FarmTile& pt = tiles_[6 * kMapW + x];
            if (pt.kind == static_cast<uint8_t>(TileKind::GrassA) || pt.kind == static_cast<uint8_t>(TileKind::GrassB))
                pt.kind = static_cast<uint8_t>(TileKind::Path);
        }
#endif
        syncBagTotals();
    } else {
        day_ = 1;
        gold_ = 500;
        max_energy_ = kBaseMaxEnergy;
        energy_ = max_energy_;
        hp_ = 100; max_hp_ = 100;
        water_ = 16;
        raining_ = false;
        active_tool_ = ToolKind::Axe;
        tool_swing_timer_ = 0.0f;
        selected_crop_ = 0;
        seeds_[0] = 15; seeds_[1] = 0; seeds_[2] = 0; seeds_[3] = 0; seeds_[4] = 0;
        std::memset(harvested_, 0, sizeof(harvested_));
        std::memset(eggs_by_breed_, 0, sizeof(eggs_by_breed_));
        std::memset(fish_bag_, 0, sizeof(fish_bag_));
        std::memset(item_q_, 0, sizeof(item_q_));
        last_ship_ = {};
        eggs_ = 0; golden_eggs_ = 0; milk_ = 0;
        duck_eggs_ = 0; wool_ = 0; goat_milk_ = 0; truffles_ = 0;
        hay_ = 8; coop_trough_ = 2; animal_fed_mask_ = 0; ranch_tools_mask_ = 0;
        for (int i = 0; i < 8; ++i) animal_hearts_[i] = 10;
        coal_ = 4;
        std::memset(bars_v14_, 0, sizeof(bars_v14_));
        std::memset(artisan_v14_, 0, sizeof(artisan_v14_));
        std::memset(machine_sec_, 0, sizeof(machine_sec_));
        machine_ready_mask_ = 0;
        std::memset(machine_out_tier_, 0, sizeof(machine_out_tier_));
        skill_xp_combat_ = 0;
        std::memset(prof_lv5_, 0, sizeof(prof_lv5_));
        std::memset(npc_gifts_week_, 0, sizeof(npc_gifts_week_));
        upgrade_tool_ = 0; upgrade_days_ = 0;
        fert_type_ = 0; std::memset(fert_stock_, 0, sizeof(fert_stock_));
        stardrops_ = 0;
        for (int i = 0; i < kGhW * kGhH; ++i) gh_tiles_[i] = {};
        chicken_breed_[0] = 0; chicken_breed_[1] = 1;
        cow_breed_ = 0; duck_owned_ = 0; rabbit_owned_ = 0;
        pasture_mask_ = 0; extra_petted_ = 0;
        sprinkler_lv_ = 0; can_lv_ = 0; fish_caught_ = 0;
        city_idx_ = 0; took_midday_nap_ = 0; slept_on_time_ = 1;
        town_quest_done_ = 0; quest_fish_start_ = 0;
        snacks_ = 2; meals_ = 1; tea_ = 2; drinks_ = 1;
        trash_ = 0; forage_bag_ = 0; mine_floor_ = 1; bundle_mask_ = 0; npc_gifted_mask_ = 0;
        wood_ = 0; stone_ = 0; ore_copper_ = 0; ore_iron_ = 0; ore_gold_ = 0;
        bars_ = 0; artisan_ = 0; machines_mask_ = 0; tv_checked_ = 0; daily_luck_ = 0; greenhouse_ = 0;
        shipped_pending_ = 0; shipped_total_ = 0; last_ship_batch_ = 0;
        shipped_cats_ = 0; last_faint_fine_ = 0; withered_last_ = 0; crow_ate_last_ = 0;
        std::memset(rock_active_, 0, sizeof(rock_active_));
        std::memset(forage_active_, 0, sizeof(forage_active_));
        std::memset(npc_hearts_, 0, sizeof(npc_hearts_));
        std::memset(skill_xp_, 0, sizeof(skill_xp_));
        std::memset(egg_active_, 0, sizeof(egg_active_));
        std::memset(egg_golden_, 0, sizeof(egg_golden_));
        clock_min_ = 360.0f;
        sleep_banner_ = 0.0f;
        earned_today_ = 0;
        buildDefaultMap();
        spawnEggNear(0, false);
    }
    hud_ai_w_ = hud::measureStardewText("AI", 1);
    hud_e_w_ = hud::measureStardewText("E", 1);
    hud_tap_w_ = hud::measureStardewText("Tap to continue", 1);
    hud_cache_day_ = -1;
    hud_cache_min10_ = -1;
    hud_cache_gold_ = 0xFFFFFFFFu;
    hud_cache_rain_ = -1;
    hud_cache_grown_ = -1;
    hud_cache_base_ = -1;
    hud_cache_qty_sig_ = 0xFFFFFFFFu;
    updateHudCache();
    if (!forage_active_[0] && !forage_active_[1]) spawnForage();
    if (!rock_active_[0] && !rock_active_[1] && !rock_active_[2]) spawnRocks();
#ifdef HAS_MOONLIGHT_ASSETS
    composeFarmer();
#endif

    px_ = static_cast<float>(player_tx_);
    py_ = static_cast<float>(player_ty_);
    cam_x_ = (px_ + 0.5f) * kTilePx;
    cam_y_ = (py_ + 0.5f) * kTilePx;
    const float half_w = kScreenW * 0.5f, half_h = kScreenH * 0.5f;
    cam_x_ = std::clamp(cam_x_, half_w, kMapW * kTilePx - half_w);
    cam_y_ = std::clamp(cam_y_, half_h, kMapH * kTilePx - half_h);
}

void FarmWorld::exportSave(SaveBlob& out) const
{
    out = {};
    out.version = kSaveVersion;
    out.day = day_;
    out.gold = gold_;
    out.energy = static_cast<uint8_t>(std::clamp(energy_ / 2, 0, 250));
    out.energy_u16 = static_cast<uint16_t>(std::clamp(energy_, 0, max_energy_));
    out.max_energy = static_cast<uint16_t>(max_energy_);
    out.hp = static_cast<uint16_t>(std::clamp(hp_, 0, max_hp_));
    out.max_hp = static_cast<uint16_t>(max_hp_);
    out.farm_map = farm_map_;
    std::memcpy(out.eggs_by_breed, eggs_by_breed_, sizeof(eggs_by_breed_));
    std::memcpy(out.fish_bag, fish_bag_, sizeof(fish_bag_));
    std::memcpy(out.item_q, item_q_, sizeof(item_q_));
    out.last_ship = last_ship_;
    out.hay = hay_;
    std::memcpy(out.animal_hearts, animal_hearts_, sizeof(animal_hearts_));
    out.animal_fed_mask = animal_fed_mask_;
    out.ranch_tools_mask = ranch_tools_mask_;
    out.coop_trough = coop_trough_;
    out.coal = coal_;
    std::memcpy(out.bars_v14, bars_v14_, sizeof(bars_v14_));
    std::memcpy(out.artisan_v14, artisan_v14_, sizeof(artisan_v14_));
    std::memcpy(out.machine_sec, machine_sec_, sizeof(machine_sec_));
    out.machine_ready_mask = machine_ready_mask_;
    std::memcpy(out.machine_out_tier, machine_out_tier_, sizeof(machine_out_tier_));
    out.skill_xp_combat = skill_xp_combat_;
    std::memcpy(out.prof_lv5, prof_lv5_, sizeof(prof_lv5_));
    std::memcpy(out.npc_gifts_week, npc_gifts_week_, sizeof(npc_gifts_week_));
    out.upgrade_tool = upgrade_tool_;
    out.upgrade_days = upgrade_days_;
    out.fert_type = fert_type_;
    std::memcpy(out.fert_stock, fert_stock_, sizeof(fert_stock_));
    out.stardrops = stardrops_;
    std::memcpy(out.gh_tiles, gh_tiles_, sizeof(gh_tiles_));
    out.snacks = snacks_;
    out.meals = meals_;
    out.tea = tea_;
    out.drinks = drinks_;
    out.trash = trash_;
    out.forage_bag = forage_bag_;
    for (int i = 0; i < 2; ++i) {
        out.forage_active[i] = forage_active_[i];
        out.forage_tx[i] = forage_tx_[i];
        out.forage_ty[i] = forage_ty_[i];
    }
    out.mine_floor = mine_floor_;
    out.bundle_mask = bundle_mask_;
    for (int i = 0; i < 4; ++i) {
        out.npc_hearts[i] = npc_hearts_[i];
        out.skill_xp[i] = skill_xp_[i];
    }
    out.npc_gifted_mask = npc_gifted_mask_;
    out.wood = wood_;
    out.stone = stone_;
    out.ore_copper = ore_copper_;
    out.ore_iron = ore_iron_;
    out.ore_gold = ore_gold_;
    out.bars = bars_;
    out.artisan = artisan_;
    out.machines_mask = machines_mask_;
    out.tv_checked = tv_checked_;
    out.daily_luck = daily_luck_;
    out.greenhouse = greenhouse_;
    out.shipped_pending = shipped_pending_;
    out.shipped_total = shipped_total_;
    out.last_ship_batch = last_ship_batch_;
    out.shipped_cats = shipped_cats_;
    out.last_faint_fine = last_faint_fine_;
    out.withered_last = withered_last_;
    out.crow_ate_last = crow_ate_last_;
    for (int i = 0; i < 3; ++i) {
        out.rock_active[i] = rock_active_[i];
        out.rock_tx[i] = rock_tx_[i];
        out.rock_ty[i] = rock_ty_[i];
    }
    out.water = static_cast<uint8_t>(std::clamp(water_, 0, maxWaterCap()));
    out.raining = raining_ ? 1 : 0;
    out.selected_crop = selected_crop_;
    std::memcpy(out.seeds, seeds_, sizeof(seeds_));
    std::memcpy(out.harvested, harvested_, sizeof(harvested_));
    out.player_x = static_cast<uint8_t>(player_tx_);
    out.player_y = static_cast<uint8_t>(player_ty_);
    out.last_earned = earned_today_;
    std::memcpy(out.tiles, tiles_, sizeof(tiles_));
    out.eggs = eggs_;
    out.golden_eggs = golden_eggs_;
    out.milk = milk_;
    out.cow_petted = cow_.petted ? 1 : 0;
    out.sprinkler_lv = sprinkler_lv_;
    out.can_lv = can_lv_;
    out.fish_caught = fish_caught_;
    out.realtime_clock = realtime_clock_ ? 1 : 0;
    out.sfx_muted = sfx_muted_ ? 1 : 0;
    out.last_real_ymd = last_real_ymd_;
    out.char_gender = char_gender_;
    out.char_skin = char_skin_;
    out.char_hair = char_hair_;
    out.char_hair_col = char_hair_col_;
    out.char_shirt = char_shirt_;
    out.char_hat = char_hat_;
    out.char_pants = char_pants_;
    out.pet_choice = pet_choice_;
    std::snprintf(out.farmer_name, sizeof(out.farmer_name), "%s", farmer_name_);
    std::snprintf(out.farm_name, sizeof(out.farm_name), "%s", farm_name_);
    std::snprintf(out.pet_name, sizeof(out.pet_name), "%s", pet_name_);
    for (int i = 0; i < kChickenCount; ++i) out.chicken_breed[i] = chicken_breed_[i];
    out.cow_breed = cow_breed_;
    out.duck_owned = duck_owned_;
    out.rabbit_owned = rabbit_owned_;
    out.pasture_mask = pasture_mask_;
    out.extra_petted = extra_petted_;
    out.duck_eggs = duck_eggs_;
    out.wool = wool_;
    out.goat_milk = goat_milk_;
    out.truffles = truffles_;
    out.city_idx = city_idx_;
    out.took_midday_nap = took_midday_nap_;
    out.slept_on_time = slept_on_time_;
    out.quest_done = town_quest_done_;
    out.quest_fish_start = quest_fish_start_;
    out.petted_mask = 0;
    for (int i = 0; i < kChickenCount; ++i) {
        if (chickens_[i].petted) out.petted_mask |= static_cast<uint8_t>(1u << i);
        out.egg_active[i] = egg_active_[i];
        out.egg_golden[i] = egg_golden_[i];
        out.egg_tx[i] = egg_tx_[i];
        out.egg_ty[i] = egg_ty_[i];
    }
}

int FarmWorld::maxWaterCap() const
{
    static constexpr int kCaps[4] = {16, 24, 32, 48};
    return kCaps[std::min<int>(3, can_lv_)];
}

void FarmWorld::resetNewGame()
{
    init(nullptr, false);
    ai_reason_[0] = '\0';
    ai_reason_timer_ = 0.0f;
    ai_reset_req_ = true; // Signal main loop to wipe DeepSeek multi-turn memory completely!
    ui_mode_ = UiMode::MapSelect; // Authentic Stardew New Game -> Pick Farm Map!
    save_dirty_ = true;
    emitSfx(kSfxSleep);
}

void FarmWorld::openMapSelect()
{
    ui_mode_ = UiMode::MapSelect;
    emitSfx(kSfxClick);
}

void FarmWorld::selectFarmMapAndStart(uint8_t map_id)
{
    farm_map_ = map_id & 3u;
    buildDefaultMap();
    for (int i = 0; i < 2; ++i) forage_active_[i] = 0;
    for (int i = 0; i < 3; ++i) rock_active_[i] = 0;
    spawnForage();
    spawnRocks();
    spawnEggNear(0, false);
    ui_mode_ = UiMode::None;
    save_dirty_ = true;
    emitSfx(kSfxCoin);
    char msg[16];
    std::snprintf(msg, sizeof(msg), "%s!", kMapNames[farm_map_]);
    spawnPopup(player_tx_, player_ty_, msg, rgb565be(255, 232, 92));
}

void FarmWorld::syncBagTotals()
{
    int te = 0; for (int i = 0; i < 4; ++i) te += eggs_by_breed_[i];
    eggs_ = static_cast<uint8_t>(std::min(255, te));
    int tb = 0; for (int i = 0; i < 3; ++i) tb += bars_v14_[i];
    bars_ = static_cast<uint8_t>(std::min(255, tb));
    int ta = 0; for (int i = 0; i < 3; ++i) ta += artisan_v14_[i];
    artisan_ = static_cast<uint8_t>(std::min(255, ta));
}

void FarmWorld::applyMapVariant()
{
#ifdef HAS_MOONLIGHT_ASSETS
    auto set_open = [&](int tx, int ty, TileKind kind) {
        if (tx < 0 || tx >= kMapW || ty < 0 || ty >= kMapH) return;
        const auto cur = static_cast<TileKind>(tiles_[ty * kMapW + tx].kind);
        if (cur == TileKind::GrassA || cur == TileKind::GrassB || (kind == TileKind::Water && cur == TileKind::Soil)) {
            tiles_[ty * kMapW + tx].kind = static_cast<uint8_t>(kind);
        }
    };
    if (farm_map_ == 1) {
        // Riverland: winding fishing brook across south-east & west bank!
        for (int y = 16; y <= 20; ++y)
            for (int x = 20; x <= 23; ++x) set_open(x, y, TileKind::Water);
        for (int y = 17; y <= 20; ++y)
            for (int x = 3; x <= 5; ++x) set_open(x, y, TileKind::Water);
        for (int y = 11; y <= 15; ++y) set_open(22, y, TileKind::Water);
    } else if (farm_map_ == 2) {
        // Forest: lush western & southern timber groves (+forage & wood bonus!)
        static constexpr int kFTrees[][2] = {{3, 16}, {5, 18}, {7, 20}, {11, 20}, {15, 20}, {24, 17}, {27, 18}, {29, 20}};
        for (const auto& pt : kFTrees) set_open(pt[0], pt[1], TileKind::Tree);
    } else if (farm_map_ == 3) {
        // Hill-top: extra quarry clearing & rocky outcrop ridge!
        for (int y = 18; y <= 21; ++y)
            for (int x = 24; x <= 29; ++x) set_open(x, y, TileKind::Path);
        static constexpr int kHTrees[][2] = {{25, 18}, {29, 17}};
        for (const auto& pt : kHTrees) set_open(pt[0], pt[1], TileKind::Tree);
    }
#endif
}

void FarmWorld::buildDefaultMap()
{
    for (int y = 0; y < kMapH; ++y) {
        for (int x = 0; x < kMapW; ++x) {
            FarmTile& t = tiles_[y * kMapW + x];
            t = {};
            const uint32_t h = (x * 73u + y * 199u) & 15u;
            t.kind = static_cast<uint8_t>(h == 0 ? TileKind::GrassB : TileKind::GrassA);
        }
    }

#ifdef HAS_MOONLIGHT_ASSETS
    for (int x = 2; x < kMapW - 1; x += 3) {
        if ((x < 6 || x > 17) && (x < 25 || x > 30)) tiles_[3 * kMapW + x].kind = static_cast<uint8_t>(TileKind::Tree);
        tiles_[(kMapH - 1) * kMapW + x].kind = static_cast<uint8_t>(TileKind::Tree);
    }
    tiles_[7 * kMapW + 2].kind = static_cast<uint8_t>(TileKind::Tree);
    tiles_[13 * kMapW + 2].kind = static_cast<uint8_t>(TileKind::Tree);
    tiles_[6 * kMapW + 21].kind = static_cast<uint8_t>(TileKind::Tree);
    tiles_[16 * kMapW + 21].kind = static_cast<uint8_t>(TileKind::Tree);

    for (int y = 0; y <= 7; ++y)
        for (int x = 7; x <= 15; ++x)
            tiles_[y * kMapW + x].kind = static_cast<uint8_t>(TileKind::Solid);
    tiles_[7 * kMapW + 10].kind = static_cast<uint8_t>(TileKind::Window);
    tiles_[7 * kMapW + 11].kind = static_cast<uint8_t>(TileKind::Window);
    tiles_[7 * kMapW + 12].kind = static_cast<uint8_t>(TileKind::Door);
    tiles_[8 * kMapW + 7].kind = static_cast<uint8_t>(TileKind::Solid);
    tiles_[8 * kMapW + 8].kind = static_cast<uint8_t>(TileKind::Solid);
    tiles_[8 * kMapW + 9].kind = static_cast<uint8_t>(TileKind::Solid);
    tiles_[8 * kMapW + 14].kind = static_cast<uint8_t>(TileKind::Solid);
    tiles_[8 * kMapW + 15].kind = static_cast<uint8_t>(TileKind::Solid);

    tiles_[7 * kMapW + 17].kind = static_cast<uint8_t>(TileKind::ShipBin);
    tiles_[7 * kMapW + 18].kind = static_cast<uint8_t>(TileKind::ShipBin);
    tiles_[8 * kMapW + 6].kind = static_cast<uint8_t>(TileKind::SeedCrate);

    for (int x = 7; x <= 17; ++x) tiles_[9 * kMapW + x].kind = static_cast<uint8_t>(TileKind::Path);
    tiles_[8 * kMapW + 11].kind = static_cast<uint8_t>(TileKind::Path);
    tiles_[8 * kMapW + 12].kind = static_cast<uint8_t>(TileKind::Path);
    tiles_[10 * kMapW + 12].kind = static_cast<uint8_t>(TileKind::Path);

    for (int y = 10; y <= 17; ++y)
        for (int x = 4; x <= 17; ++x)
            if (tiles_[y * kMapW + x].kind == static_cast<uint8_t>(TileKind::GrassA) ||
                tiles_[y * kMapW + x].kind == static_cast<uint8_t>(TileKind::GrassB))
                if (!((x == 4 || x == 17) && (y == 10 || y == 17)))
                    tiles_[y * kMapW + x].kind = static_cast<uint8_t>(TileKind::Soil);
    // Keep starter Scarecrow neatly beside ShipBin/road corner (no pre-built fences or tilled plots!)
    tiles_[10 * kMapW + 16].kind = static_cast<uint8_t>(TileKind::Scarecrow);
    for (int y = 11; y <= 15; ++y)
        for (int x = 18; x <= 21; ++x)
            tiles_[y * kMapW + x].kind = static_cast<uint8_t>(TileKind::Water);
    expandMapBorder();
    applyMapVariant();

    // v20.5: Authentic wild overgrown Day 1 Stardew start!
    // ZERO pre-tilled dirt, ZERO pre-planted crops; rich mix of Oak/Maple/Pine, stumps,
    // fallen twigs, loose stones, weeds & lush flowering tall grass meadows!
    auto tile_h = [&](int x, int y, uint32_t salt) -> uint32_t {
        uint32_t h = static_cast<uint32_t>(x * 374761393u + y * 668265263u + (farm_map_ + 1u) * 2147483647u + salt);
        h = (h ^ (h >> 13)) * 1274126177u;
        return h ^ (h >> 16);
    };
    // Assign natural Oak(0)/Maple(1)/Pine(2) species to ALL existing trees!
    for (int y = 0; y < kMapH; ++y) {
        for (int x = 0; x < kMapW; ++x) {
            FarmTile& t = tiles_[y * kMapW + x];
            if (t.kind == static_cast<uint8_t>(TileKind::Tree)) {
                t.stage = static_cast<uint8_t>(tile_h(x, y, 17u) % 3u);
            }
        }
    }
    auto is_reserved = [&](int x, int y) -> bool {
        // Keep spawn, porch, Coop door, SeedCrate, East Highway, Pond edge, GH front, Mine path clear!
        if (x >= 10 && x <= 14 && y >= 8 && y <= 10) return true; // porch & front steps
        if (x >= 3 && x <= 6 && y >= 6 && y <= 9) return true;    // Coop, Silo & SeedCrate
        if (x >= 16 && x <= 18 && y >= 7 && y <= 10) return true; // ShipBin & Scarecrow
        if (y == 9 && x >= 7) return true;                        // East Highway to TOWN
        if (x == 17 && y >= 11 && y <= 14) return true;           // pond shore fishing access
        if (x >= 22 && x <= 24 && y >= 5 && y <= 8) return true;  // Greenhouse footprint & door
        if (x >= 26 && x <= 29 && y >= 3 && y <= 8) return true;  // Mine path & cave mouth
        if (x >= 28 && x <= 30 && y >= 8 && y <= 10) return true; // TOWN signpost clearing
        return false;
    };
    // Scatter authentic debris across the sandy clearing (Soil) and lush grass meadows!
    for (int y = 4; y < kMapH - 1; ++y) {
        for (int x = 1; x < kMapW - 1; ++x) {
            if (is_reserved(x, y)) continue;
            FarmTile& t = tiles_[y * kMapW + x];
            const auto k = static_cast<TileKind>(t.kind);
            if (k != TileKind::Soil && k != TileKind::GrassA && k != TileKind::GrassB) continue;
            const uint8_t on_soil = (k == TileKind::Soil) ? 1u : 0u;
            const uint32_t r = tile_h(x, y, 91u) % 100u;
            const uint8_t var = static_cast<uint8_t>((tile_h(x, y, 31u) & 1u) << 1);
            if (on_soil) {
                // Overgrown sandy clearing just like Day 1 screenshot!
                if (r < 18) { t.kind = static_cast<uint8_t>(TileKind::Weed);      t.stage = static_cast<uint8_t>(on_soil | var); }
                else if (r < 32) { t.kind = static_cast<uint8_t>(TileKind::Twig); t.stage = static_cast<uint8_t>(on_soil | var); }
                else if (r < 46) { t.kind = static_cast<uint8_t>(TileKind::Stone);t.stage = static_cast<uint8_t>(on_soil | var); }
                else if (r < 56) { t.kind = static_cast<uint8_t>(TileKind::TallGrass); t.stage = static_cast<uint8_t>(on_soil | var); }
                else if (r == 99) { t.kind = static_cast<uint8_t>(TileKind::Stump); t.stage = 0; }
            } else {
                // Wild meadows: lush flowering TallGrass groves, scattered wild trees, twigs & stones
                const bool meadow_zone = (x >= 1 && x <= 5 && y >= 10 && y <= 17) ||
                                         (x >= 6 && x <= 16 && y >= 17 && y <= 21) ||
                                         (x >= 23 && x <= 30 && y >= 11 && y <= 21);
                if (meadow_zone && r < 42) {
                    t.kind = static_cast<uint8_t>(TileKind::TallGrass); t.stage = static_cast<uint8_t>(var);
                } else if (meadow_zone && r < 52 && (x % 2 == 0) && (y % 2 == 0)) {
                    t.kind = static_cast<uint8_t>(TileKind::Tree); t.stage = static_cast<uint8_t>(tile_h(x, y, 55u) % 3u);
                } else if (r >= 52 && r < 60) {
                    t.kind = static_cast<uint8_t>(TileKind::Weed); t.stage = static_cast<uint8_t>(var);
                } else if (r >= 60 && r < 66) {
                    t.kind = static_cast<uint8_t>(TileKind::Twig); t.stage = static_cast<uint8_t>(var);
                } else if (r >= 66 && r < 72) {
                    t.kind = static_cast<uint8_t>(TileKind::Stone); t.stage = static_cast<uint8_t>(var);
                } else if (r == 98) {
                    t.kind = static_cast<uint8_t>(TileKind::Stump); t.stage = 0;
                }
            }
        }
    }
    // Keep 2 scenic trees & a stump right around the main yard framing (clear of Coop/porch/path!)
    tiles_[13 * kMapW + 10].kind = static_cast<uint8_t>(TileKind::Tree); tiles_[13 * kMapW + 10].stage = 2; // Pine
    tiles_[14 * kMapW + 14].kind = static_cast<uint8_t>(TileKind::Tree); tiles_[14 * kMapW + 14].stage = 1; // Maple
    tiles_[15 * kMapW + 7].kind = static_cast<uint8_t>(TileKind::Stump); tiles_[15 * kMapW + 7].stage = 0;
    player_tx_ = 12;
    player_ty_ = 9;
#else
    for (int x = 0; x < kMapW; ++x) {
        tiles_[0 * kMapW + x].kind = static_cast<uint8_t>(TileKind::Tree);
        tiles_[(kMapH - 1) * kMapW + x].kind = static_cast<uint8_t>(TileKind::Tree);
    }
    for (int y = 0; y < kMapH; ++y) {
        tiles_[y * kMapW + 0].kind = static_cast<uint8_t>(TileKind::Tree);
        tiles_[y * kMapW + (kMapW - 1)].kind = static_cast<uint8_t>(TileKind::Tree);
    }
    tiles_[2 * kMapW + 9].kind  = static_cast<uint8_t>(TileKind::RoofL);
    tiles_[2 * kMapW + 10].kind = static_cast<uint8_t>(TileKind::RoofL);
    tiles_[2 * kMapW + 11].kind = static_cast<uint8_t>(TileKind::RoofR);
    tiles_[2 * kMapW + 12].kind = static_cast<uint8_t>(TileKind::RoofR);
    tiles_[3 * kMapW + 9].kind  = static_cast<uint8_t>(TileKind::RoofL);
    tiles_[3 * kMapW + 10].kind = static_cast<uint8_t>(TileKind::RoofL);
    tiles_[3 * kMapW + 11].kind = static_cast<uint8_t>(TileKind::RoofR);
    tiles_[3 * kMapW + 12].kind = static_cast<uint8_t>(TileKind::RoofR);
    tiles_[4 * kMapW + 9].kind  = static_cast<uint8_t>(TileKind::Wall);
    tiles_[4 * kMapW + 10].kind = static_cast<uint8_t>(TileKind::Window);
    tiles_[4 * kMapW + 11].kind = static_cast<uint8_t>(TileKind::Door);
    tiles_[4 * kMapW + 12].kind = static_cast<uint8_t>(TileKind::Wall);
    tiles_[5 * kMapW + 14].kind = static_cast<uint8_t>(TileKind::ShipBin);
    tiles_[5 * kMapW + 8].kind  = static_cast<uint8_t>(TileKind::SeedCrate);
    for (int y = 5; y <= 7; ++y) tiles_[y * kMapW + 11].kind = static_cast<uint8_t>(TileKind::Path);
    for (int x = 8; x <= 14; ++x) tiles_[6 * kMapW + x].kind = static_cast<uint8_t>(TileKind::Path);
    for (int y = 8; y <= 13; ++y)
        for (int x = 7; x <= 15; ++x)
            tiles_[y * kMapW + x].kind = static_cast<uint8_t>(TileKind::Soil);
    for (int x = 8; x <= 10; ++x) {
        FarmTile& p = tiles_[9 * kMapW + x];
        p.tilled = 2; p.crop = 0; p.stage = (x == 10 ? 3 : 1);
    }
    tiles_[10 * kMapW + 8].tilled = 1;
    tiles_[10 * kMapW + 9].tilled = 1;
    for (int x = 6; x <= 16; ++x) {
        if (x < 10 || x > 12) tiles_[7 * kMapW + x].kind = static_cast<uint8_t>(TileKind::Fence);
        tiles_[14 * kMapW + x].kind = static_cast<uint8_t>(TileKind::Fence);
    }
    for (int y = 8; y <= 12; ++y)
        for (int x = 18; x <= 21; ++x)
            tiles_[y * kMapW + x].kind = static_cast<uint8_t>(TileKind::Water);
    player_tx_ = 11;
    player_ty_ = 7;
#endif
}

void FarmWorld::expandMapBorder()
{
#ifdef HAS_MOONLIGHT_ASSETS
    auto is_grass = [&](int tx, int ty) {
        if (tx < 0 || tx >= kMapW || ty < 0 || ty >= kMapH) return false;
        const auto k = static_cast<TileKind>(tiles_[ty * kMapW + tx].kind);
        return k == TileKind::GrassA || k == TileKind::GrassB;
    };
    auto set_grass = [&](int tx, int ty, TileKind kind) {
        if (is_grass(tx, ty)) tiles_[ty * kMapW + tx].kind = static_cast<uint8_t>(kind);
    };
    // Extend East Cobblestone Highway (row 9 -> TOWN signpost at (29, 9)!)
    for (int x = 18; x < kMapW; ++x) set_grass(x, 9, TileKind::Path);
    // Keep TOWN signpost clearing open at (28..30, 8..10)
    for (int y = 8; y <= 10; ++y)
        for (int x = 28; x <= 30; ++x)
            if (tiles_[y * kMapW + x].kind == static_cast<uint8_t>(TileKind::Tree))
                tiles_[y * kMapW + x].kind = static_cast<uint8_t>(TileKind::GrassA);
    // NE Mine ridge path up from (26, 9) -> (26, 6) -> (28, 6), keep cave arch clearing wide open!
    for (int y = 6; y <= 8; ++y) {
        tiles_[y * kMapW + 26].kind = static_cast<uint8_t>(TileKind::Path);
    }
    tiles_[6 * kMapW + 27].kind = static_cast<uint8_t>(TileKind::Path);
    tiles_[6 * kMapW + 28].kind = static_cast<uint8_t>(TileKind::Path);
    for (int y = 3; y <= 6; ++y)
        for (int x = 26; x <= 30; ++x)
            if (tiles_[y * kMapW + x].kind == static_cast<uint8_t>(TileKind::Tree))
                tiles_[y * kMapW + x].kind = static_cast<uint8_t>(TileKind::GrassA);
    // Scenic perimeter trees along South border (y=23) and East border (x=31, skipping road y=9)
    for (int x = 2; x < kMapW - 1; x += 3) {
        set_grass(x, kMapH - 1, TileKind::Tree);
    }
    for (int y = 3; y < kMapH - 1; y += 4) {
        if (y != 9) set_grass(kMapW - 1, y, TileKind::Tree);
    }
    // East Orchard timber grove (x=25..30, y=14..16, leaving East Highway, TOWN signpost & NE Mine cave wide open!)
    static constexpr int kOrchard[][2] = {{25, 14}, {28, 14}, {30, 14}, {26, 16}, {29, 16}, {25, 2}};
    for (const auto& pt : kOrchard) set_grass(pt[0], pt[1], TileKind::Tree);
    // Bonus Expansion Soil Plot south-east of pond (18..22, 17..20)
    for (int y = 17; y <= 20; ++y)
        for (int x = 18; x <= 22; ++x)
            set_grass(x, y, TileKind::Soil);
#endif
}

bool FarmWorld::isWalkable(int tx, int ty) const
{
    if (tx < 0 || tx >= kMapW || ty < 0 || ty >= kMapH) return false;
    const auto k = static_cast<TileKind>(tiles_[ty * kMapW + tx].kind);
    return k == TileKind::GrassA || k == TileKind::GrassB || k == TileKind::Path ||
           k == TileKind::Soil || k == TileKind::TallGrass;
}

bool FarmWorld::isWalkableRoom(int rx, int ry) const
{
    if (rx < 1 || rx >= kRoomW - 1 || ry < 3 || ry >= kRoomH - 1) return false;
    // Bed (cols 7..8, rows 4..6) and nightstand (col 9) are solid!
    if (rx >= 7 && ry >= 4) return false;
    return true;
}

bool FarmWorld::findPath(int sx, int sy, int gx, int gy, int& out_len)
{
    out_len = 0;
    path_head_ = 0;
    path_len_ = 0;
    if (sx == gx && sy == gy) return true;
    static int8_t visited[kMapW * kMapH];
    static int16_t parent[kMapW * kMapH];
    static uint16_t q[kMapW * kMapH];
    std::memset(visited, 0, sizeof(visited));
    int qh = 0, qt = 0;
    const int sidx = sy * kMapW + sx;
    const int gidx = gy * kMapW + gx;
    q[qt++] = static_cast<uint16_t>(sidx);
    visited[sidx] = 1;
    parent[sidx] = -1;

    static constexpr int dx4[4] = {0, 0, 1, -1};
    static constexpr int dy4[4] = {1, -1, 0, 0};
    bool found = false;
    while (qh < qt) {
        const int cur = q[qh++];
        if (cur == gidx) { found = true; break; }
        const int cx = cur % kMapW, cy = cur / kMapW;
        for (int d = 0; d < 4; ++d) {
            const int nx = cx + dx4[d], ny = cy + dy4[d];
            if (!isWalkable(nx, ny)) continue;
            const int ni = ny * kMapW + nx;
            if (!visited[ni]) {
                visited[ni] = 1;
                parent[ni] = static_cast<int16_t>(cur);
                q[qt++] = static_cast<uint16_t>(ni);
            }
        }
    }
    if (!found) return false;

    static int8_t rev_x[kMaxPathLen];
    static int8_t rev_y[kMaxPathLen];
    int n = 0;
    int cur = gidx;
    for (; cur != sidx && n < kMaxPathLen; cur = parent[cur]) {
        rev_x[n] = static_cast<int8_t>(cur % kMapW);
        rev_y[n] = static_cast<int8_t>(cur / kMapW);
        ++n;
    }
    if (cur != sidx) return false;
    for (int i = 0; i < n; ++i) {
        path_x_[i] = rev_x[n - 1 - i];
        path_y_[i] = rev_y[n - 1 - i];
    }
    path_head_ = 0;
    path_len_ = n;
    out_len = n;
    return true;
}

bool FarmWorld::findPathRoom(int sx, int sy, int gx, int gy, int& out_len)
{
    out_len = 0;
    path_head_ = 0;
    path_len_ = 0;
    if (sx == gx && sy == gy) return true;
    int8_t visited[kRoomW * kRoomH]{};
    int16_t parent[kRoomW * kRoomH]{};
    uint16_t q[kRoomW * kRoomH];
    int qh = 0, qt = 0;
    const int sidx = sy * kRoomW + sx;
    const int gidx = gy * kRoomW + gx;
    q[qt++] = static_cast<uint16_t>(sidx);
    visited[sidx] = 1;
    parent[sidx] = -1;
    static constexpr int dx4[4] = {0, 0, 1, -1};
    static constexpr int dy4[4] = {1, -1, 0, 0};
    bool found = false;
    while (qh < qt) {
        const int cur = q[qh++];
        if (cur == gidx) { found = true; break; }
        const int cx = cur % kRoomW, cy = cur / kRoomW;
        for (int d = 0; d < 4; ++d) {
            const int nx = cx + dx4[d], ny = cy + dy4[d];
            if (!isWalkableRoom(nx, ny)) continue;
            const int ni = ny * kRoomW + nx;
            if (!visited[ni]) {
                visited[ni] = 1;
                parent[ni] = static_cast<int16_t>(cur);
                q[qt++] = static_cast<uint16_t>(ni);
            }
        }
    }
    if (!found) return false;
    int8_t rev_x[kMaxPathLen], rev_y[kMaxPathLen];
    int n = 0;
    int cur = gidx;
    for (; cur != sidx && n < kMaxPathLen; cur = parent[cur]) {
        rev_x[n] = static_cast<int8_t>(cur % kRoomW);
        rev_y[n] = static_cast<int8_t>(cur / kRoomW);
        ++n;
    }
    if (cur != sidx) return false;
    for (int i = 0; i < n; ++i) {
        path_x_[i] = rev_x[n - 1 - i];
        path_y_[i] = rev_y[n - 1 - i];
    }
    path_head_ = 0;
    path_len_ = n;
    out_len = n;
    return true;
}

void FarmWorld::enterHouse()
{
#ifdef HAS_MOONLIGHT_ASSETS
    in_town_ = false;
    town_walking_ = false;
    town_target_npc_ = -1;
    town_exit_on_arrive_ = false;
    in_house_ = true;
    fish_state_ = FishState::Idle;
    room_tx_ = 4;
    room_ty_ = 6;
    rx_ = 4.0f;
    ry_ = 6.0f;
    dir_ = 1; // face inside!
    path_head_ = 0;
    path_len_ = 0;
    target_kind_ = PendingTarget::None;
    emitSfx(kSfxDoor);
#else
    advanceDay();
#endif
}

void FarmWorld::beginSceneFade(FadeAction act)
{
    if (fade_phase_ != FadePhase::None) return;
    fade_phase_ = FadePhase::Out;
    fade_action_ = act;
    fade_alpha_ = 0.0f;
    path_head_ = 0;
    path_len_ = 0;
    target_kind_ = PendingTarget::None;
    town_walking_ = false;
    town_exit_on_arrive_ = false;
    if (act == FadeAction::ToTown) dir_ = 2;
    else if (act == FadeAction::ToFarm) dir_ = 3;
    emitSfx(kSfxDoor);
}

void FarmWorld::enterTown()
{
#ifdef HAS_MOONLIGHT_ASSETS
    in_house_ = false;
    in_town_ = true;
    returning_from_town_ = false;
    fish_state_ = FishState::Idle;
    ui_mode_ = UiMode::None;
    town_x_ = 0.6f;
    town_y_ = 8.6f;
    town_tx_ = 4.6f;
    town_ty_ = 8.6f;
    town_walking_ = true;
    town_target_npc_ = -1;
    town_exit_on_arrive_ = false;
    town_cam_x_ = 234.0f;
    dir_ = 2; // walk into plaza from west farm road!
    path_head_ = 0;
    path_len_ = 0;
    target_kind_ = PendingTarget::None;
    updateHudCache();
    spawnPopupWorld(4.6f * kTilePx + 16.0f, 8.6f * kTilePx - 20.0f, "PELICAN TOWN", rgb565be(255, 232, 92));
#endif
}

void FarmWorld::startWalkToTown()
{
#ifdef HAS_MOONLIGHT_ASSETS
    if (in_town_ || fade_phase_ != FadePhase::None) return;
    ui_mode_ = UiMode::None;
    cancelFishing();
    returning_from_town_ = false;
    if (in_house_) exitHouse();
    if (player_tx_ >= 31 && player_ty_ == 9) {
        beginSceneFade(FadeAction::ToTown);
        return;
    }
    int plen = 0;
    target_kind_ = PendingTarget::ToTown;
    if (!findPath(player_tx_, player_ty_, 31, 9, plen) &&
        !findPath(player_tx_, player_ty_, 30, 9, plen)) {
        target_kind_ = PendingTarget::None;
        beginSceneFade(FadeAction::ToTown);
    }
#endif
}

void FarmWorld::startWalkToFarm()
{
    if (!in_town_ || fade_phase_ != FadePhase::None) return;
    ui_mode_ = UiMode::None;
    if (town_x_ <= 0.7f) {
        beginSceneFade(FadeAction::ToFarm);
        return;
    }
    town_tx_ = 0.5f;
    town_ty_ = 8.6f;
    town_walking_ = true;
    town_exit_on_arrive_ = true;
    town_target_npc_ = -1;
}

void FarmWorld::exitTown()
{
    in_town_ = false;
    town_walking_ = false;
    town_target_npc_ = -1;
    town_exit_on_arrive_ = false;
    ui_mode_ = UiMode::None;
    player_tx_ = 30;
    player_ty_ = 9;
    px_ = 30.8f;
    py_ = 9.0f;
    dir_ = 3; // face farm!
    returning_from_town_ = true;
    path_head_ = 0;
    path_len_ = 0;
    target_kind_ = PendingTarget::None;
    int plen = 0;
    findPath(player_tx_, player_ty_, 28, 9, plen); // walk smoothly past the TOWN sign back into the farm!
    cam_x_ = (px_ + 0.5f) * kTilePx;
    cam_y_ = (py_ + 0.5f) * kTilePx;
    const float half_w = kScreenW * 0.5f, half_h = kScreenH * 0.5f;
    cam_x_ = std::clamp(cam_x_, half_w, kMapW * kTilePx - half_w);
    cam_y_ = std::clamp(cam_y_, half_h, kMapH * kTilePx - half_h);
}

void FarmWorld::setRealWeather(bool valid, uint8_t city, float temp_c, uint8_t wmo_code, int sunrise_min, int sunset_min)
{
    weather_valid_ = valid;
    if (!valid || city != city_idx_) return;
    const bool temp_changed = (std::fabs(temp_c - weather_temp_c_) >= 0.5f) || (wmo_code != weather_wmo_);
    weather_temp_c_ = temp_c;
    weather_wmo_ = wmo_code;
    if (sunrise_min >= 240 && sunrise_min <= 600) sunrise_min_ = sunrise_min;
    if (sunset_min >= 900 && sunset_min <= 1320) sunset_min_ = sunset_min;
    const bool is_rain = (wmo_code >= 51 && wmo_code <= 67) || (wmo_code >= 71 && wmo_code <= 86) || (wmo_code >= 95);
    const bool is_clear = (wmo_code <= 3);
    if (is_rain && !raining_) { raining_ = true; hud_cache_day_ = -1; }
    else if (is_clear && raining_) { raining_ = false; hud_cache_day_ = -1; }
    if (temp_changed) hud_cache_day_ = -1;
}

bool FarmWorld::claimTownQuest()
{
    if (town_quest_done_) {
        spawnPopupWorld(kNpcX[3] * kTilePx + 16.0f, kNpcY[3] * kTilePx - 24.0f, "DONE TODAY", rgb565be(255, 224, 148));
        emitSfx(kSfxClick);
        return false;
    }
    const int qtype = day_ % 3;
    if (qtype == 0) {
        int total = 0;
        for (int c = 0; c < kCropCount; ++c) total += harvested_[c];
        if (total < 2) { emitSfx(kSfxError); return false; }
        int rem = 2;
        for (int c = 0; c < kCropCount && rem > 0; ++c) {
            const int take = std::min<int>(rem, harvested_[c]);
            harvested_[c] = static_cast<uint8_t>(harvested_[c] - take);
            rem -= take;
        }
        gold_ += 500; earned_today_ += 500;
    } else if (qtype == 1) {
        const int caught_today = static_cast<int>((fish_caught_ - quest_fish_start_) & 0xFFu);
        if (caught_today < 2) { emitSfx(kSfxError); return false; }
        gold_ += 450; earned_today_ += 450;
    } else {
        if (eggs_ > 0) --eggs_;
        else if (milk_ > 0) --milk_;
        else if (duck_eggs_ > 0) --duck_eggs_;
        else { emitSfx(kSfxError); return false; }
        gold_ += 400; earned_today_ += 400;
    }
    town_quest_done_ = 1;
    save_dirty_ = true;
    emitSfx(kSfxCoin);
    spawnPopupWorld(kNpcX[3] * kTilePx + 16.0f, kNpcY[3] * kTilePx - 28.0f, "QUEST +GOLD!", rgb565be(255, 232, 72));
    return true;
}

void FarmWorld::handleTownTap(int sx, int sy)
{
#ifdef HAS_MOONLIGHT_ASSETS
    constexpr int kTownOy = (kScreenH - mv_assets::kTownH * 2) / 2; // 57
    const float cam_left = town_cam_x_ - kScreenW * 0.5f;
    const float wx = (static_cast<float>(sx) + cam_left) / kTilePx;
    const float wy = static_cast<float>(sy - kTownOy) / kTilePx;

    // 1. Check FARM exit signpost & west road edge -> walk smoothly out back to Farm!
    if (wx <= 1.9f && wy >= 6.2f && wy <= 10.6f) {
        startWalkToFarm();
        return;
    }
    // 1b. Check Town wooden bench (sit for tea/snacks!) or Stardrop Saloon door (tea/ale/meals!)
    const float tpx = static_cast<float>(sx) + cam_left;
    const float tpy = static_cast<float>(sy - kTownOy);
    if ((tpx >= 14.0f * 2 && tpx <= 58.0f * 2 && tpy >= 142.0f * 2 && tpy <= 172.0f * 2) ||
        (tpx >= 230.0f * 2 && tpx <= 278.0f * 2 && tpy >= 68.0f * 2 && tpy <= 116.0f * 2)) {
        ui_mode_ = UiMode::RestMenu;
        town_walking_ = false;
        town_target_npc_ = -1;
        emitSfx(kSfxClick);
        return;
    }
    // 2. Check the 4 town NPCs
    for (int i = 0; i < 4; ++i) {
        if (std::fabs(wx - (kNpcX[i] + 0.5f)) <= 1.0f && std::fabs(wy - (kNpcY[i] + 0.35f)) <= 1.3f) {
            const float d = std::fabs(town_x_ - kNpcX[i]) + std::fabs(town_y_ - kNpcY[i]);
            if (d <= 2.4f) {
                active_npc_ = static_cast<uint8_t>(i);
                ui_mode_ = UiMode::NpcDialog;
                town_walking_ = false;
                town_target_npc_ = -1;
                emitSfx(kSfxClick);
            } else {
                town_tx_ = std::clamp(kNpcX[i], 1.8f, 18.2f);
                town_ty_ = std::clamp(kNpcY[i] + 0.9f, 6.4f, 9.7f);
                town_walking_ = true;
                town_target_npc_ = i;
                town_exit_on_arrive_ = false;
            }
            return;
        }
    }
    // 3. Free plaza stroll!
    if (wy >= 5.5f && wy <= 10.8f) {
        town_tx_ = std::clamp(wx, 1.5f, 18.8f);
        town_ty_ = std::clamp(wy, 6.4f, 9.8f);
        // Keep destination out of the fountain!
        if (town_tx_ > 7.9f && town_tx_ < 12.1f && town_ty_ > 6.5f && town_ty_ < 9.5f) {
            town_ty_ = 9.75f;
        }
        town_walking_ = true;
        town_target_npc_ = -1;
        town_exit_on_arrive_ = false;
    }
#else
    (void)sx; (void)sy;
#endif
}

void FarmWorld::handleNpcDialogTap(int sx, int sy)
{
    if (sx < 74 || sx > 394 || sy < 112 || sy > 336) {
        ui_mode_ = UiMode::None; emitSfx(kSfxClick); return;
    }
    // Tap portrait on Pierre to cycle seed crop!
    if (active_npc_ == 0 && sx >= 92 && sx <= 196 && sy >= 130 && sy <= 234) {
        selected_crop_ = static_cast<uint8_t>((selected_crop_ + 1) % kCropCount);
        emitSfx(kSfxClick);
        return;
    }
    // Gift button (232..302, y=256..304)
    if (sy >= 252 && sy <= 308 && sx >= 232 && sx <= 304) {
        giftNpc(active_npc_);
        return;
    }
    // Close button (308..376, y=256..304)
    if (sy >= 252 && sy <= 308 && sx >= 306 && sx <= 378) {
        ui_mode_ = UiMode::None; emitSfx(kSfxClick); return;
    }
    // Main action button (96..226, y=256..304)
    if (active_npc_ == 0 && sy >= 220 && sy <= 250 && sx >= 206 && sx <= 370) {
        if (sx < 292) sellGoods(false, static_cast<int>(kNpcX[0]), static_cast<int>(kNpcY[0]));
        else sellFishDirect(static_cast<int>(kNpcX[0]), static_cast<int>(kNpcY[0]));
        return;
    }
    if (active_npc_ == 2 && sy >= 220 && sy <= 250 && sx >= 206 && sx <= 370) {
        if (sx < 268) {
            if (gold_ >= kHayBundleCost) {
                gold_ -= kHayBundleCost; hay_ = static_cast<uint8_t>(std::min(99, hay_ + 4));
                save_dirty_ = true; emitSfx(kSfxCoin);
                spawnPopupWorld(kNpcX[2] * kTilePx + 16.0f, kNpcY[2] * kTilePx - 24.0f, "+4 HAY!", rgb565be(255, 224, 96));
            } else emitSfx(kSfxError);
        } else if (!(ranch_tools_mask_ & 1u)) {
            if (gold_ >= kPailCost) {
                gold_ -= kPailCost; ranch_tools_mask_ |= 1u;
                save_dirty_ = true; emitSfx(kSfxCoin);
                spawnPopupWorld(kNpcX[2] * kTilePx + 16.0f, kNpcY[2] * kTilePx - 24.0f, "MILK PAIL!", rgb565be(210, 238, 255));
            } else emitSfx(kSfxError);
        } else if (!(ranch_tools_mask_ & 2u)) {
            if (gold_ >= kShearsCost) {
                gold_ -= kShearsCost; ranch_tools_mask_ |= 2u;
                save_dirty_ = true; emitSfx(kSfxCoin);
                spawnPopupWorld(kNpcX[2] * kTilePx + 16.0f, kNpcY[2] * kTilePx - 24.0f, "SHEARS!", rgb565be(230, 238, 255));
            } else emitSfx(kSfxError);
        }
        return;
    }
    if (sy >= 252 && sy <= 308 && sx >= 92 && sx <= 228) {
        if (active_npc_ == 0) {
            if (isPierreClosedNow()) {
                spawnPopupWorld(kNpcX[0] * kTilePx + 16.0f, kNpcY[0] * kTilePx - 24.0f,
                                (day_ % 7 == 3) ? "CLOSED WED" : "OPEN 9-5", rgb565be(255, 130, 110));
                emitSfx(kSfxError);
                return;
            }
            const auto& cs = kCrops[selected_crop_];
            const uint16_t disc = static_cast<uint16_t>((cs.seed_cost * 4u) / 5u);
            if (gold_ >= disc) {
                gold_ -= disc;
                seeds_[selected_crop_] = static_cast<uint8_t>(std::min(99, seeds_[selected_crop_] + 4));
                char msg[16];
                std::snprintf(msg, sizeof(msg), "+4 %s", cs.name);
                spawnPopupWorld(kNpcX[0] * kTilePx + 16.0f, kNpcY[0] * kTilePx - 24.0f, msg, rgb565be(110, 255, 130));
                emitSfx(kSfxCoin);
                save_dirty_ = true;
            } else emitSfx(kSfxError);
        } else if (active_npc_ == 1) {
            upgradeFarm();
        } else if (active_npc_ == 2) {
            openRanch();
        } else {
            claimTownQuest();
        }
    }
}

bool FarmWorld::consumeOrBuyRest(int kind)
{
    if (kind < 0 || kind > 3) return false;
    uint8_t* stock[4] = {&snacks_, &meals_, &tea_, &drinks_};
    const float wx = (in_town_ ? town_x_ : (in_house_ ? rx_ : px_)) * kTilePx + 16.0f;
    const float wy = (in_town_ ? town_y_ : (in_house_ ? ry_ : py_)) * kTilePx - 20.0f;
    if (*stock[kind] > 0) {
        --(*stock[kind]);
    } else if (gold_ >= kRestCosts[kind]) {
        gold_ -= kRestCosts[kind];
    } else {
        spawnPopupWorld(wx, wy, "NO GOLD", rgb565be(255, 118, 108));
        emitSfx(kSfxError);
        return false;
    }
    energy_ = std::min(max_energy_, energy_ + kRestGains[kind]);
    char msg[16];
    if (kind == 2) {
        rest_timer_ = 4.5f; rest_kind_ = 1;
        std::snprintf(msg, sizeof(msg), "TEA +%uE", static_cast<unsigned>(kRestGains[kind]));
        emitSfx(kSfxPet);
    } else if (kind == 3) {
        rest_timer_ = 4.5f; rest_kind_ = 2;
        std::snprintf(msg, sizeof(msg), "ALE +%uE", static_cast<unsigned>(kRestGains[kind]));
        emitSfx(kSfxCoin);
    } else {
        rest_timer_ = 2.4f; rest_kind_ = 0;
        std::snprintf(msg, sizeof(msg), "+%uE %s", static_cast<unsigned>(kRestGains[kind]), kRestNames[kind]);
        emitSfx(kSfxHarvest);
    }
    spawnPopupWorld(wx, wy, msg, rgb565be(138, 250, 148));
    save_dirty_ = true;
    return true;
}

void FarmWorld::handleRestMenuTap(int sx, int sy)
{
    if (sx < 74 || sx > 394 || sy < 104 || sy > 368) {
        ui_mode_ = UiMode::None; emitSfx(kSfxClick); return;
    }
    if (sy >= 316 && sy <= 358 && sx >= 140 && sx <= 328) {
        ui_mode_ = UiMode::None; emitSfx(kSfxClick); return;
    }
    const int row = (sy >= 154 && sy < 194) ? 0
                  : (sy >= 194 && sy < 234) ? 1
                  : (sy >= 234 && sy < 274) ? 2
                  : (sy >= 274 && sy < 314) ? 3 : -1;
    if (row >= 0 && sx >= 92 && sx <= 376) {
        if (consumeOrBuyRest(row)) {
            ui_mode_ = UiMode::None; // Close so player watches cozy tea/ale steam animation!
        }
    }
}

void FarmWorld::exitHouse()
{
    in_house_ = false;
    player_tx_ = 12;
    player_ty_ = 8;
    px_ = 12.0f;
    py_ = 8.0f;
    dir_ = 0; // face yard!
    path_head_ = 0;
    path_len_ = 0;
    target_kind_ = PendingTarget::None;
    cam_x_ = (px_ + 0.5f) * kTilePx;
    cam_y_ = (py_ + 0.5f) * kTilePx;
    const float half_w = kScreenW * 0.5f, half_h = kScreenH * 0.5f;
    cam_x_ = std::clamp(cam_x_, half_w, kMapW * kTilePx - half_w);
    cam_y_ = std::clamp(cam_y_, half_h, kMapH * kTilePx - half_h);
    emitSfx(kSfxDoor);
}

int FarmWorld::cropBaseIndex() const
{
    return (selected_crop_ >= 4) ? 1 : 0; // Shows 4 crop slots (0..3 or 1..4) in bottom bar!
}

void FarmWorld::startBedSequence(bool is_nap)
{
    if (in_town_) exitTown();
    if (in_house_) {
        if (std::abs(room_tx_ - 6) + std::abs(room_ty_ - 5) <= 1) {
            if (is_nap) takeNap();
            else {
                slept_on_time_ = (clock_min_ < static_cast<float>(townCurfewMin())) ? 1 : 0;
                advanceDay();
            }
        } else {
            int plen = 0;
            if (findPathRoom(room_tx_, room_ty_, 6, 5, plen)) {
                target_kind_ = is_nap ? PendingTarget::RoomNap : PendingTarget::RoomBed;
            }
        }
        return;
    }
    // Walk to the front porch door (12, 8), enter house, then walk to the bed!
    if (std::abs(player_tx_ - 12) + std::abs(player_ty_ - 8) <= 1) {
        enterHouse();
        int plen = 0;
        if (findPathRoom(room_tx_, room_ty_, 6, 5, plen)) {
            target_kind_ = is_nap ? PendingTarget::RoomNap : PendingTarget::RoomBed;
        }
        return;
    }
    int plen = 0;
    if (findPath(player_tx_, player_ty_, 12, 8, plen)) {
        target_kind_ = is_nap ? PendingTarget::DoorToNap : PendingTarget::DoorToSleep;
    } else if (findPath(player_tx_, player_ty_, 12, 9, plen)) {
        target_kind_ = is_nap ? PendingTarget::DoorToNap : PendingTarget::DoorToSleep;
    }
}

void FarmWorld::takeNap()
{
    const bool night = (clock_min_ >= 1320.0f || clock_min_ < 360.0f); // 22:00..06:00 local time!
    const bool midday = (!night && clock_min_ >= 660.0f && clock_min_ <= 930.0f); // 11:00..15:30 local time!
    nap_is_night_ = night;
    nap_is_midday_ = midday;
    nap_duration_ = night ? ((clock_min_ >= 1320.0f) ? std::max(60.0f, (1440.0f - clock_min_) * 60.0f) : 7200.0f)
                          : (midday ? kLunchNapSec : kPowerNapSec);
    nap_banner_ = nap_duration_;
    nap_goal_energy_ = night ? max_energy_ : (midday ? 1200 : 800);
    nap_start_energy_ = energy_;
    fish_state_ = FishState::Idle;
    last_nap_gain_ = 0;
    exit_after_nap_ = true;
    emitSfx(kSfxSleep);
    save_dirty_ = true;
}

void FarmWorld::activateNightOwl()
{
    night_owl_sec_ = 3600.0f; // 1 full real hour!
    finishNap();
    emitSfx(kSfxCoin);
    spawnPopupWorld((in_house_ ? rx_ : px_) * kTilePx + 16.0f,
                    (in_house_ ? ry_ : py_) * kTilePx - 24.0f,
                    "OWL +1H!", rgb565be(255, 224, 72));
}

bool FarmWorld::startAiRoam()
{
    if (in_coop_ || in_mine_ || in_greenhouse_ || fish_state_ != FishState::Idle) return false;
    if (in_house_) {
        exitHouse();
    }
    if (in_town_) {
        rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
        town_tx_ = 3.2f + static_cast<float>(rng_ % 140u) * 0.1f;
        town_ty_ = 7.4f + static_cast<float>((rng_ >> 8) % 24u) * 0.1f;
        if (town_tx_ > 7.9f && town_tx_ < 12.1f && town_ty_ > 6.5f && town_ty_ < 9.5f) town_ty_ = 9.75f;
        town_walking_ = true;
        town_target_npc_ = -1;
        town_exit_on_arrive_ = false;
        return true;
    }
    static constexpr int kSpots[][2] = {
        {17, 13}, {25, 9}, {28, 9}, {27, 5}, {25, 13},
        {27, 15}, {8, 19}, {14, 19}, {18, 19}, {4, 13}, {5, 10}, {12, 9}
    };
    constexpr int kN = static_cast<int>(sizeof(kSpots) / sizeof(kSpots[0]));
    for (int tries = 0; tries < kN; ++tries) {
        rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
        const int si = static_cast<int>((rng_ + tries) % kN);
        const int gx = kSpots[si][0], gy = kSpots[si][1];
        if (std::abs(gx - player_tx_) + std::abs(gy - player_ty_) <= 2) continue;
        int plen = 0;
        if (isWalkable(gx, gy) && findPath(player_tx_, player_ty_, gx, gy, plen)) {
            target_kind_ = PendingTarget::None;
            return true;
        }
    }
    return false;
}

void FarmWorld::finishNap()
{
    if (nap_duration_ > 0.0f && nap_banner_ <= 0.0f) {
        // Completed full real-time nap (1h lunch +160E or 20m power nap +125E)!
        const int target = std::min(max_energy_, nap_start_energy_ + nap_goal_energy_);
        if (target > energy_) { energy_ = target; save_dirty_ = true; }
        if (nap_is_midday_ && !took_midday_nap_) { took_midday_nap_ = 1; save_dirty_ = true; }
    }
    nap_banner_ = 0.0f;
    last_nap_gain_ = std::max(0, energy_ - nap_start_energy_);
    if (!exit_after_nap_) return;
    exit_after_nap_ = false;
    if (!in_house_) return;
    if (room_tx_ >= 4 && room_tx_ <= 5 && room_ty_ == 6) {
        exitHouse();
        return;
    }
    int plen = 0;
    if (findPathRoom(room_tx_, room_ty_, 4, 6, plen)) {
        target_kind_ = PendingTarget::RoomExit;
    } else {
        exitHouse();
    }
}

void FarmWorld::composeFarmer() const
{
#ifdef HAS_MOONLIGHT_ASSETS
    if (!custom_farmer_) return;
    const uint16_t sk0 = mv_assets::kSkinSrcKeys[0];
    const uint16_t sk1 = mv_assets::kSkinSrcKeys[1];
    const uint16_t sk2 = mv_assets::kSkinSrcKeys[2];
    const uint16_t ns0 = mv_assets::kSkinRamps[(char_skin_ % 6) * 3 + 0];
    const uint16_t ns1 = mv_assets::kSkinRamps[(char_skin_ % 6) * 3 + 1];
    const uint16_t ns2 = mv_assets::kSkinRamps[(char_skin_ % 6) * 3 + 2];
    const uint16_t p_dk = mv_assets::kPantsRamps[(char_pants_ % 6) * 3 + 0];
    const uint16_t p_md = mv_assets::kPantsRamps[(char_pants_ % 6) * 3 + 1];
    const uint16_t p_hi = mv_assets::kPantsRamps[(char_pants_ % 6) * 3 + 2];
    const uint16_t p_ol = rgb565be(32, 18, 20);
    const uint16_t hc_be = mv_assets::kHairColors[char_hair_col_ % 8];
    const uint16_t hc_le = static_cast<uint16_t>((hc_be >> 8) | (hc_be << 8));
    const int hr_t = ((hc_le >> 11) & 31) * 255 / 31;
    const int hg_t = ((hc_le >> 5) & 63) * 255 / 63;
    const int hb_t = (hc_le & 31) * 255 / 31;

    auto remap_skin = [&](uint16_t c) -> uint16_t {
        if (c == sk0) return ns0;
        if (c == sk1) return ns1;
        if (c == sk2) return ns2;
        return c;
    };
    auto tint_hair = [&](uint16_t c) -> uint16_t {
        const uint16_t le = static_cast<uint16_t>((c >> 8) | (c << 8));
        const int r = ((((le >> 11) & 31) * 255 / 31) * hr_t) / 255;
        const int g = ((((le >> 5) & 63) * 255 / 63) * hg_t) / 255;
        const int b = (((le & 31) * 255 / 31) * hb_t) / 255;
        return rgb565be(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255));
    };

    const uint16_t* body_src = (char_gender_ & 1u) ? mv_assets::kFarmerBodyF : mv_assets::kFarmerBodyM;
    const uint16_t* arms_src = (char_gender_ & 1u) ? mv_assets::kFarmerArmsF : mv_assets::kFarmerArmsM;
    const bool is_girl = (char_gender_ & 1u) != 0;

    // Dynamic shirt-matched sleeve 3-shade ramp (dark outline, mid, highlight!)
    const uint16_t sl_src0 = mv_assets::kSleeveSrcKeys[0];
    const uint16_t sl_src1 = mv_assets::kSleeveSrcKeys[1];
    const uint16_t sl_src2 = mv_assets::kSleeveSrcKeys[2];
    const uint16_t sh_be = mv_assets::kShirtSleeveCols[char_shirt_ % 12];
    const uint16_t sh_le = static_cast<uint16_t>((sh_be >> 8) | (sh_be << 8));
    const int sr_c = ((sh_le >> 11) & 31) * 255 / 31;
    const int sg_c = ((sh_le >> 5) & 63) * 255 / 63;
    const int sb_c = (sh_le & 31) * 255 / 31;
    const uint16_t sl_dk = rgb565be((sr_c * 42) / 100, (sg_c * 40) / 100, (sb_c * 44) / 100);
    const uint16_t sl_md = rgb565be((sr_c * 78) / 100, (sg_c * 76) / 100, (sb_c * 80) / 100);
    const uint16_t sl_hi = sh_be;
    auto remap_arm = [&](uint16_t c) -> uint16_t {
        if (c == sl_src0) return sl_dk;
        if (c == sl_src1) return sl_md;
        if (c == sl_src2) return sl_hi;
        return remap_skin(c);
    };

    for (int fi = 0; fi < 6; ++fi) {
        uint16_t* dst = custom_farmer_ + fi * (16 * 32);
        for (int i = 0; i < 16 * 32; ++i) dst[i] = kTransparentBe;
        const int view = fi / 2; // 0=Down, 1=Up, 2=Right
        const int bob = fi & 1;

        // 1. Pants/shorts (Boy: sturdy x=4..11; Girl: slimmer x=5..10 matching Stardew base!)
        if (view == 2) {
            const int x0 = is_girl ? 5 : 4, x1 = is_girl ? 10 : 11;
            for (int y = 22; y < 29; ++y)
                for (int x = x0; x < x1; ++x)
                    dst[y * 16 + x] = (x == x0 || x == x1 - 1) ? p_ol : ((x == 7 || x == 8) ? p_hi : p_md);
        } else {
            const int x0 = is_girl ? 5 : 4, x1 = is_girl ? 11 : 12;
            for (int y = 23; y < 29; ++y)
                for (int x = x0; x < x1; ++x) {
                    if (y >= 27 && (x == 7 || x == 8)) continue;
                    dst[y * 16 + x] = (x == x0 || x == x1 - 1) ? p_ol
                                    : (y >= 26 && (x == 7 || x == 8)) ? p_dk
                                    : (x == 6 || x == 9) ? p_hi : p_md;
                }
        }
        // 2. Body (boots + torso + head, skin remapped; zero chopped chins!)
        const uint16_t* bf = body_src + fi * (16 * 32);
        for (int i = 0; i < 16 * 32; ++i) {
            if (bf[i] != kTransparentBe) dst[i] = remap_skin(bf[i]);
        }
        // 3. Shirt (8x8 centered neatly on torso at (4, 17))
        const uint16_t* sh = mv_assets::kShirts + ((char_shirt_ % 12) * 3 + view) * 64;
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x) {
                const uint16_t p = sh[y * 8 + x];
                if (p != kTransparentBe) dst[(17 + y) * 16 + (4 + x)] = p;
            }
        // 4. Arms on top of shirt (hands skin-remapped, sleeves MATCH shirt color!)
        const uint16_t* af = arms_src + fi * (16 * 32);
        for (int i = 0; i < 16 * 32; ++i) {
            if (af[i] != kTransparentBe) dst[i] = remap_arm(af[i]);
        }
        // 5. Hair (16x16 aligned directly to normalized head eyes at y=13..15 + natural 1px walk bob!)
        const uint16_t* hr = mv_assets::kHairStyles + ((char_hair_ % 12) * 3 + view) * 256;
        for (int y = 0; y < 16; ++y) {
            const int dy = 4 + bob + y;
            if (dy < 0 || dy >= 32) continue;
            for (int x = 0; x < 16; ++x) {
                const uint16_t p = hr[y * 16 + x];
                if (p != kTransparentBe) dst[dy * 16 + x] = tint_hair(p);
            }
        }
        // 6. Optional Hat (20x20 seated snugly over hair brow!)
        if (char_hat_ > 0) {
            const uint16_t* ht = mv_assets::kHats + (((char_hat_ - 1) % 7) * 3 + view) * 400;
            for (int y = 0; y < 20; ++y) {
                const int dy = bob + y;
                if (dy < 0 || dy >= 32) continue;
                for (int x = 0; x < 20; ++x) {
                    const int dx = -2 + x;
                    if (dx < 0 || dx >= 16) continue;
                    const uint16_t p = ht[y * 20 + x];
                    if (p != kTransparentBe) dst[dy * 16 + dx] = p;
                }
            }
        }
    }
#endif
}

void FarmWorld::openCreator() { ui_mode_ = UiMode::CreatorLook; creator_page_ = 0; preview_dir_ = 0; emitSfx(kSfxClick); }
void FarmWorld::openRanch() { ui_mode_ = UiMode::Ranch; ranch_page_ = 0; emitSfx(kSfxClick); }
void FarmWorld::openJournal() { ui_mode_ = UiMode::Journal; journal_page_ = 0; emitSfx(kSfxClick); }
void FarmWorld::closeUi() { ui_mode_ = UiMode::None; reset_confirm_timer_ = 0.0f; emitSfx(kSfxClick); }

void FarmWorld::spawnForage()
{
    static constexpr int kSpots[10][2] = {
        {3, 9}, {5, 13}, {19, 7}, {4, 15}, {16, 17}, {10, 17},
        {25, 13}, {29, 17}, {8, 21}, {14, 21}
    };
    for (int i = 0; i < 2; ++i) {
        if (forage_active_[i]) continue;
        for (int tries = 0; tries < 10; ++tries) {
            rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
            const int si = (rng_ + tries) % 10;
            const int fx = kSpots[si][0], fy = kSpots[si][1];
            if (!tile_ok_for_chicken(tiles_, fx, fy)) continue;
            if (i == 1 && forage_active_[0] && forage_tx_[0] == fx && forage_ty_[0] == fy) continue;
            forage_active_[i] = 1;
            forage_tx_[i] = static_cast<uint8_t>(fx);
            forage_ty_[i] = static_cast<uint8_t>(fy);
            break;
        }
    }
}

void FarmWorld::pickupForage(int idx)
{
    if (idx < 0 || idx >= 2 || !forage_active_[idx]) return;
    const int fx = forage_tx_[idx], fy = forage_ty_[idx];
    forage_active_[idx] = 0;
    forage_bag_ = static_cast<uint8_t>(std::min(99, forage_bag_ + 1));
    skill_xp_[2] = static_cast<uint16_t>(std::min(999, skill_xp_[2] + 2));
    char msg[16];
    std::snprintf(msg, sizeof(msg), "+1 %s", kForageNames[currentSeason()]);
    spawnBurst(fx, fy, rgb565be(128, 246, 148), 7);
    spawnPopup(fx, fy, msg, rgb565be(164, 252, 168));
    emitSfx(kSfxHarvest);
    save_dirty_ = true;
}

bool FarmWorld::recycleTrash()
{
    if (trash_ < 3) { emitSfx(kSfxError); return false; }
    trash_ -= 3;
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    const uint32_t kind = rng_ & 3u;
    const char* msg = "+90G QUARTZ";
    if (kind == 0) {
        gold_ += 90; earned_today_ += 90;
        msg = "+90G QUARTZ";
    } else if (kind == 1) {
        ore_iron_ = static_cast<uint8_t>(std::min(99, ore_iron_ + 2));
        msg = "+2 IRON ORE";
    } else if (kind == 2) {
        wool_ = static_cast<uint8_t>(std::min(99, wool_ + 1));
        msg = "+1 WOOL";
    } else {
        snacks_ = static_cast<uint8_t>(std::min(99, snacks_ + 1));
        gold_ += 45; earned_today_ += 45;
        msg = "+SNACK +45G";
    }
    spawnPopupWorld((in_town_ ? town_x_ : px_) * kTilePx + 16.0f,
                    (in_town_ ? town_y_ : py_) * kTilePx - 20.0f,
                    msg, rgb565be(164, 252, 178));
    emitSfx(kSfxCoin);
    save_dirty_ = true;
    return true;
}

bool FarmWorld::claimBundle(int idx)
{
    if (idx < 0 || idx > 3) return false;
    const uint8_t bit = static_cast<uint8_t>(1u << idx);
    if (bundle_mask_ & bit) { emitSfx(kSfxClick); return false; }
    if (idx == 0) {
        int tot = 0; for (int c = 0; c < kCropCount; ++c) tot += harvested_[c];
        if (tot < 2) { emitSfx(kSfxError); return false; }
        int rem = 2;
        for (int c = 0; c < kCropCount && rem > 0; ++c) {
            const int take = std::min<int>(rem, harvested_[c]);
            harvested_[c] = static_cast<uint8_t>(harvested_[c] - take);
            rem -= take;
        }
        gold_ += 300; snacks_ = static_cast<uint8_t>(std::min(99, snacks_ + 2));
    } else if (idx == 1) {
        if (eggs_ > 0) {
            for (int b = 0; b < 4; ++b) if (eggs_by_breed_[b] > 0) { --eggs_by_breed_[b]; break; }
            syncBagTotals();
        } else if (milk_ > 0) --milk_;
        else if (duck_eggs_ > 0) --duck_eggs_;
        else { emitSfx(kSfxError); return false; }
        gold_ += 350; tea_ = static_cast<uint8_t>(std::min(99, tea_ + 2));
    } else if (idx == 2) {
        if (fish_caught_ < 3) { emitSfx(kSfxError); return false; }
        gold_ += 400; meals_ = static_cast<uint8_t>(std::min(99, meals_ + 1));
    } else {
        if (trash_ < 3) { emitSfx(kSfxError); return false; }
        trash_ -= 3;
        gold_ += 450; snacks_ = static_cast<uint8_t>(std::min(99, snacks_ + 1));
    }
    bundle_mask_ |= bit;
    const float wx = (in_town_ ? town_x_ : px_) * kTilePx + 16.0f;
    const float wy = (in_town_ ? town_y_ : py_) * kTilePx - 24.0f;
    if (bundle_mask_ == 0x0Fu) {
        gold_ += 1000;
        greenhouse_ = 1;
        if (stardrops_ < 2) {
            ++stardrops_;
            max_energy_ = std::min(kMaxEnergyCap, max_energy_ + 100);
            energy_ = max_energy_;
        }
        spawnPopupWorld(wx, wy, "GREENHOUSE!", rgb565be(255, 232, 64));
    } else {
        spawnPopupWorld(wx, wy, "BUNDLE DONE!", rgb565be(255, 224, 96));
    }
    emitSfx(kSfxCoin);
    save_dirty_ = true;
    return true;
}

bool FarmWorld::giftNpc(int idx)
{
    if (idx < 0 || idx > 3) return false;
    const uint8_t bit = static_cast<uint8_t>(1u << idx);
    if ((npc_gifted_mask_ & bit) || npc_gifts_week_[idx] >= 2) {
        spawnPopupWorld((in_town_ ? kNpcX[idx] : px_) * kTilePx + 16.0f,
                        (in_town_ ? kNpcY[idx] : py_) * kTilePx - 28.0f,
                        npc_gifts_week_[idx] >= 2 ? "2/WK LIMIT" : "GIFTED!", rgb565be(232, 198, 138));
        emitSfx(kSfxClick);
        return false;
    }
    int delta = 1; // 0=neutral, 1=like, 2=love, -1=dislike
    const char* react = "LIKE! +1";
    bool paid = false;
    if (idx == 0 && artisan_v14_[2] > 0) { --artisan_v14_[2]; delta = 2; react = "LOVE! +2"; paid = true; syncBagTotals(); }
    else if (idx == 1 && bars_v14_[0] > 0) { --bars_v14_[0]; delta = 2; react = "LOVE! +2"; paid = true; syncBagTotals(); }
    else if (idx == 2 && (milk_ > 0 || eggs_ > 0)) {
        if (milk_ > 0) --milk_;
        else { for (int b = 0; b < 4; ++b) if (eggs_by_breed_[b] > 0) { --eggs_by_breed_[b]; break; } syncBagTotals(); }
        delta = 2; react = "LOVE! +2"; paid = true;
    } else if (idx == 3 && forage_bag_ > 0) { --forage_bag_; delta = 2; react = "LOVE! +2"; paid = true; }
    else if (forage_bag_ > 0) { --forage_bag_; delta = 1; paid = true; }
    else if (eggs_ > 0) {
        for (int b = 0; b < 4; ++b) if (eggs_by_breed_[b] > 0) { --eggs_by_breed_[b]; break; }
        syncBagTotals(); delta = 1; paid = true;
    } else if (snacks_ > 0) { --snacks_; delta = 1; paid = true; }
    else {
        for (int c = 0; c < kCropCount; ++c) {
            if (harvested_[c] > 0) { --harvested_[c]; delta = 1; paid = true; break; }
        }
    }
    if (!paid && trash_ > 0) {
        --trash_; delta = -1; react = "EW! -1"; paid = true;
    }
    if (!paid) { emitSfx(kSfxError); return false; }
    const bool is_bday = (currentSeason() == kNpcBdaySeason[idx] && seasonDay() == kNpcBdayDay[idx]);
    if (is_bday && delta > 0) { delta *= 2; react = "BDAY!! +4"; }
    npc_gifted_mask_ |= bit;
    ++npc_gifts_week_[idx];
    npc_hearts_[idx] = static_cast<uint8_t>(std::clamp<int>(static_cast<int>(npc_hearts_[idx]) + delta, 0, 10));
    spawnPopupWorld((in_town_ ? kNpcX[idx] : px_) * kTilePx + 16.0f,
                    (in_town_ ? kNpcY[idx] : py_) * kTilePx - 28.0f,
                    react, delta > 0 ? rgb565be(255, 132, 178) : rgb565be(186, 172, 198));
    emitSfx(delta > 0 ? kSfxPet : kSfxError);
    save_dirty_ = true;
    return true;
}

bool FarmWorld::delveMine()
{
    if (energy_ < 15) { emitSfx(kSfxError); return false; }
    energy_ -= 12;
    mine_floor_ = static_cast<uint8_t>(std::min(120, mine_floor_ + 1));
    skill_xp_[3] = static_cast<uint16_t>(std::min(999, skill_xp_[3] + 2));
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    const int luck_bonus = daily_luck_ * 6;
    const int r = static_cast<int>(rng_ % 100u) + luck_bonus;
    const float wx = (in_town_ ? town_x_ : px_) * kTilePx + 16.0f;
    const float wy = (in_town_ ? town_y_ : py_) * kTilePx - 24.0f;
    stone_ = static_cast<uint8_t>(std::min(99, stone_ + 2));
    if ((rng_ & 3u) == 0u) coal_ = static_cast<uint8_t>(std::min(99, coal_ + 1));
    if (r < 18) {
        hp_ = std::max(0, hp_ - 12);
        skill_xp_combat_ = static_cast<uint16_t>(std::min(999, skill_xp_combat_ + 2));
        if (hp_ <= 0) {
            const uint16_t fine = static_cast<uint16_t>(std::min<uint32_t>(1000u, gold_ / 10u));
            gold_ -= fine; last_faint_fine_ = fine; hp_ = max_hp_ / 2; energy_ = max_energy_ / 2;
            spawnPopupWorld(wx, wy, "KO! -10%G", rgb565be(255, 108, 96));
        } else {
            spawnPopupWorld(wx, wy, "SLIME -12HP", rgb565be(128, 255, 132));
        }
        emitSfx(kSfxError);
    } else if (r < 54) {
        const uint8_t qty = (mine_floor_ >= 5) ? 2 : 1;
        ore_copper_ = static_cast<uint8_t>(std::min(99, ore_copper_ + qty));
        gold_ += 20; earned_today_ += 20;
        spawnPopupWorld(wx, wy, qty > 1 ? "+2 COPPER" : "+1 COPPER", rgb565be(238, 162, 86));
        emitSfx(kSfxHoe);
    } else if (r < 78) {
        ore_iron_ = static_cast<uint8_t>(std::min(99, ore_iron_ + 1));
        gold_ += 40; earned_today_ += 40;
        spawnPopupWorld(wx, wy, "+1 IRON ORE", rgb565be(210, 224, 240));
        emitSfx(kSfxHoe);
    } else if (r < 91) {
        ore_gold_ = static_cast<uint8_t>(std::min(99, ore_gold_ + 1));
        gold_ += 75; earned_today_ += 75;
        spawnPopupWorld(wx, wy, "+1 GOLD ORE!", rgb565be(255, 220, 72));
        emitSfx(kSfxCoin);
    } else {
        const uint32_t gem = (skillLevel(3) >= 5) ? 195u : 150u;
        gold_ += gem; earned_today_ += gem;
        spawnPopupWorld(wx, wy, gem > 150u ? "GEM +195G!" : "GEM +150G!", rgb565be(160, 232, 255));
        emitSfx(kSfxCoin);
    }
    save_dirty_ = true;
    return true;
}

int FarmWorld::rollQualityTier(int skill_idx, int extra_bonus_pct) const
{
    uint32_t h = rng_ ^ (static_cast<uint32_t>(day_) * 2654435761u)
               ^ (static_cast<uint32_t>(time_sec_ * 100.0f) << 3)
               ^ (static_cast<uint32_t>(skill_idx + 1) * 97u)
               ^ (static_cast<uint32_t>(extra_bonus_pct) * 31u);
    h ^= h << 13; h ^= h >> 17; h ^= h << 5;
    const int lv = skillLevel(skill_idx);
    const int r = static_cast<int>(h % 100u);
    const int luck = std::max(0, static_cast<int>(daily_luck_)) * 3;
    const int irid_thr = (lv >= 10 ? 12 : (lv >= 5 ? 5 : 0)) + luck + (extra_bonus_pct / 4);
    const int gold_thr = irid_thr + 6 + lv * 3 + luck + (extra_bonus_pct / 2);
    const int silv_thr = gold_thr + 16 + lv * 3 + luck + extra_bonus_pct;
    if (r < irid_thr) return 3;
    if (r < gold_thr) return 2;
    if (r < silv_thr) return 1;
    return 0;
}

int FarmWorld::rollQualityMultPct(int skill_idx) const
{
    static constexpr int kMult[4] = {100, 125, 150, 200};
    return kMult[rollQualityTier(skill_idx, 0) & 3];
}

void FarmWorld::addQualityItem(int cat, int skill_idx, int extra_bonus_pct)
{
    if (cat < 0 || cat > 3) return;
    const int tier = rollQualityTier(skill_idx, extra_bonus_pct) & 3;
    item_q_[cat][tier] = static_cast<uint8_t>(std::min(255, item_q_[cat][tier] + 1));
}

uint32_t FarmWorld::calcQualityValue(int cat, uint32_t raw_total, int count, int prof_pct) const
{
    if (raw_total == 0 || count <= 0) return 0;
    const uint8_t* q = item_q_[cat & 3];
    const int q_sum = q[0] + q[1] + q[2] + q[3];
    uint32_t mult_pct = 100u;
    if (q_sum > 0) {
        mult_pct = static_cast<uint32_t>((q[0] * 100 + q[1] * 125 + q[2] * 150 + q[3] * 200) / q_sum);
    }
    return (((raw_total * mult_pct) / 100u) * static_cast<uint32_t>(prof_pct)) / 100u;
}

bool FarmWorld::isPierreClosedNow() const
{
    return !greenhouse_ && !realtime_clock_ && ((day_ % 7 == 3) || clock_min_ < 540.0f || clock_min_ >= 1020.0f);
}

uint32_t FarmWorld::sellFishDirect(int tx, int ty)
{
    int fcnt = 0;
    uint32_t fish_raw = 0;
    for (int f = 0; f < 4; ++f) { fcnt += fish_bag_[f]; fish_raw += static_cast<uint32_t>(fish_bag_[f]) * kFishPrices[f]; }
    if (fcnt == 0) { spawnPopup(tx, ty, "NO FISH", rgb565be(200, 200, 210)); emitSfx(kSfxError); return 0; }
    const int flv = skillLevel(1);
    const int fprof = (flv >= 10) ? 150 : ((flv >= 5 && prof_lv5_[1] != 2) ? 125 : 100);
    const uint32_t val = calcQualityValue(1, fish_raw, fcnt, fprof);
    std::memset(fish_bag_, 0, sizeof(fish_bag_));
    std::memset(item_q_[1], 0, sizeof(item_q_[1]));
    gold_ += val;
    earned_today_ += val;
    char msg[16];
    std::snprintf(msg, sizeof(msg), "FISH +%luG", static_cast<unsigned long>(std::min<uint32_t>(val, 999999u)));
    spawnPopup(tx, ty, msg, rgb565be(148, 238, 255));
    emitSfx(kSfxCoin);
    save_dirty_ = true;
    return val;
}

uint32_t FarmWorld::sellGoods(bool to_shipping_bin, int tx, int ty)
{
    if (!to_shipping_bin && isPierreClosedNow()) {
        spawnPopup(tx, ty, (day_ % 7 == 3) ? "CLOSED WED" : "OPEN 9-5", rgb565be(255, 130, 110));
        emitSfx(kSfxError);
        return 0;
    }
    syncBagTotals();
    const int farm_lv = skillLevel(0);
    const int mine_lv = skillLevel(3);
    const int fish_lv = skillLevel(1);
    const int crop_prof = (farm_lv >= 5 && prof_lv5_[0] != 2) ? 110 : 100;
    const int art_prof  = (farm_lv >= 10 || (farm_lv >= 5 && prof_lv5_[0] == 2)) ? 140 : 100;
    const int bar_prof  = (mine_lv >= 5 && prof_lv5_[3] != 1) ? 130 : 100;
    const int fish_prof = (fish_lv >= 10) ? 150 : ((fish_lv >= 5 && prof_lv5_[1] != 2) ? 125 : 100);

    uint16_t cats = 0;
    uint32_t egg_raw = static_cast<uint32_t>(golden_eggs_) * kGoldenEggSellPrice + static_cast<uint32_t>(duck_eggs_) * kDuckEggPrice;
    int egg_cnt = golden_eggs_ + duck_eggs_;
    for (int b = 0; b < 4; ++b) {
        egg_raw += static_cast<uint32_t>(eggs_by_breed_[b]) * kChickenEggPrices[b];
        egg_cnt += eggs_by_breed_[b];
    }
    const uint32_t milk_raw = static_cast<uint32_t>(milk_) * kMilkSellPrice
                            + static_cast<uint32_t>(goat_milk_) * kGoatMilkPrice
                            + static_cast<uint32_t>(wool_) * kWoolPrice
                            + static_cast<uint32_t>(truffles_) * kTrufflePrice;
    const int milk_cnt = milk_ + goat_milk_ + wool_ + truffles_;
    const uint32_t for_raw = static_cast<uint32_t>(forage_bag_) * kForagePrices[currentSeason()];
    uint32_t bar_raw = 0;
    for (int b = 0; b < 3; ++b) bar_raw += static_cast<uint32_t>(bars_v14_[b]) * kBarPrices[b];
    uint32_t art_raw = 0;
    for (int a = 0; a < 3; ++a) art_raw += static_cast<uint32_t>(artisan_v14_[a]) * kArtisanPrices[a];
    uint32_t crop_raw = 0; int crop_cnt = 0;
    for (int c = 0; c < kCropCount; ++c) {
        crop_raw += static_cast<uint32_t>(harvested_[c]) * kCrops[c].sell_price;
        crop_cnt += harvested_[c];
    }
    uint32_t fish_raw = 0; int fish_cnt = 0;
    for (int f = 0; f < 4; ++f) {
        fish_raw += static_cast<uint32_t>(fish_bag_[f]) * kFishPrices[f];
        fish_cnt += fish_bag_[f];
    }

    uint32_t sum = 0;
    if (egg_raw > 0)  { cats |= (1u << 2); sum += calcQualityValue(2, egg_raw, egg_cnt, 100); }
    if (milk_raw > 0) { cats |= (1u << 3); sum += calcQualityValue(3, milk_raw, milk_cnt, 100); }
    if (for_raw > 0)  { cats |= (1u << 1); sum += for_raw; }
    if (bar_raw > 0)  { cats |= (1u << 5); sum += (bar_raw * static_cast<uint32_t>(bar_prof)) / 100u; }
    if (art_raw > 0)  { cats |= (1u << 6); sum += (art_raw * static_cast<uint32_t>(art_prof)) / 100u; }
    if (crop_raw > 0) { cats |= (1u << 0); sum += calcQualityValue(0, crop_raw, crop_cnt, crop_prof); }
    if (fish_raw > 0) { cats |= (1u << 4); sum += calcQualityValue(1, fish_raw, fish_cnt, fish_prof); }

    if (sum == 0) {
        if (to_shipping_bin && last_ship_.value > 0) {
            const uint32_t undo = std::min(last_ship_.value, shipped_pending_);
            shipped_pending_ -= undo;
            for (int b = 0; b < 4; ++b) eggs_by_breed_[b] = static_cast<uint8_t>(std::min(255, eggs_by_breed_[b] + last_ship_.eggs_by_breed[b]));
            golden_eggs_ = static_cast<uint8_t>(std::min(99, golden_eggs_ + last_ship_.golden_eggs));
            milk_ = static_cast<uint8_t>(std::min(99, milk_ + last_ship_.milk));
            duck_eggs_ = static_cast<uint8_t>(std::min(99, duck_eggs_ + last_ship_.duck_eggs));
            wool_ = static_cast<uint8_t>(std::min(99, wool_ + last_ship_.wool));
            goat_milk_ = static_cast<uint8_t>(std::min(99, goat_milk_ + last_ship_.goat_milk));
            truffles_ = static_cast<uint8_t>(std::min(99, truffles_ + last_ship_.truffles));
            forage_bag_ = static_cast<uint8_t>(std::min(99, forage_bag_ + last_ship_.forage_bag));
            for (int b = 0; b < 3; ++b) bars_v14_[b] = static_cast<uint8_t>(std::min(99, bars_v14_[b] + last_ship_.bars[b]));
            for (int a = 0; a < 3; ++a) artisan_v14_[a] = static_cast<uint8_t>(std::min(99, artisan_v14_[a] + last_ship_.artisan[a]));
            for (int c = 0; c < kCropCount; ++c) harvested_[c] = static_cast<uint8_t>(std::min(99, harvested_[c] + last_ship_.harvested[c]));
            for (int f = 0; f < 4; ++f) fish_bag_[f] = static_cast<uint8_t>(std::min(99, fish_bag_[f] + last_ship_.fish_bag[f]));
            for (int k = 0; k < 4; ++k)
                for (int q = 0; q < 4; ++q)
                    item_q_[k][q] = static_cast<uint8_t>(std::min(255, item_q_[k][q] + last_ship_.item_q[k][q]));
            shipped_cats_ &= static_cast<uint16_t>(~last_ship_.cats_added);
            last_ship_ = {};
            last_ship_batch_ = 0;
            syncBagTotals();
            spawnPopup(tx, ty, "ITEM BACK!", rgb565be(168, 224, 255));
            emitSfx(kSfxClick);
            save_dirty_ = true;
            return undo;
        }
        spawnPopup(tx, ty, "EMPTY", rgb565be(200, 200, 210));
        emitSfx(kSfxError);
        return 0;
    }

    if (to_shipping_bin) {
        last_ship_ = {};
        last_ship_.value = sum;
        last_ship_.cats_added = static_cast<uint16_t>(cats & ~shipped_cats_);
        std::memcpy(last_ship_.eggs_by_breed, eggs_by_breed_, 4);
        last_ship_.golden_eggs = golden_eggs_;
        last_ship_.milk = milk_; last_ship_.duck_eggs = duck_eggs_;
        last_ship_.wool = wool_; last_ship_.goat_milk = goat_milk_;
        last_ship_.truffles = truffles_; last_ship_.forage_bag = forage_bag_;
        std::memcpy(last_ship_.bars, bars_v14_, 3);
        std::memcpy(last_ship_.artisan, artisan_v14_, 3);
        std::memcpy(last_ship_.harvested, harvested_, kCropCount);
        std::memcpy(last_ship_.fish_bag, fish_bag_, 4);
        std::memcpy(last_ship_.item_q, item_q_, sizeof(item_q_));
        last_ship_batch_ = sum;
        shipped_pending_ += sum;
        shipped_cats_ |= cats;
    }

    std::memset(eggs_by_breed_, 0, sizeof(eggs_by_breed_));
    std::memset(fish_bag_, 0, sizeof(fish_bag_));
    std::memset(bars_v14_, 0, sizeof(bars_v14_));
    std::memset(artisan_v14_, 0, sizeof(artisan_v14_));
    std::memset(item_q_, 0, sizeof(item_q_));
    eggs_ = 0; golden_eggs_ = 0; milk_ = 0; duck_eggs_ = 0;
    wool_ = 0; goat_milk_ = 0; truffles_ = 0; forage_bag_ = 0;
    bars_ = 0; artisan_ = 0;
    std::memset(harvested_, 0, sizeof(harvested_));

    const uint32_t shown = std::min<uint32_t>(sum, 999999u);
    char msg[16];
    if (to_shipping_bin) {
        std::snprintf(msg, sizeof(msg), "SHIP +%luG", static_cast<unsigned long>(shown));
        spawnBurst(tx, ty, rgb565be(255, 220, 96), 10);
        spawnPopup(tx, ty, msg, rgb565be(255, 232, 118));
    } else {
        gold_ += sum;
        earned_today_ += sum;
        std::snprintf(msg, sizeof(msg), "SOLD +%luG", static_cast<unsigned long>(shown));
        spawnBurst(tx, ty, rgb565be(110, 255, 130), 10);
        spawnPopup(tx, ty, msg, rgb565be(128, 255, 148));
    }
    emitSfx(kSfxCoin);
    save_dirty_ = true;
    return sum;
}

void FarmWorld::spawnRocks()
{
    static constexpr int kRSpots[10][2] = {
        {3, 14}, {5, 11}, {17, 16}, {16, 10}, {4, 10}, {19, 8},
        {25, 19}, {28, 19}, {27, 21}, {29, 20}
    };
    for (int i = 0; i < 3; ++i) {
        if (rock_active_[i]) continue;
        for (int tries = 0; tries < 10; ++tries) {
            rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
            const int si = (rng_ + tries) % 10;
            const int rx = kRSpots[si][0], ry = kRSpots[si][1];
            if (!tile_ok_for_chicken(tiles_, rx, ry)) continue;
            bool dup = false;
            for (int j = 0; j < 3; ++j) if (j != i && rock_active_[j] && rock_tx_[j] == rx && rock_ty_[j] == ry) dup = true;
            if (dup) continue;
            rock_active_[i] = 1;
            rock_tx_[i] = static_cast<uint8_t>(rx);
            rock_ty_[i] = static_cast<uint8_t>(ry);
            break;
        }
    }
}

void FarmWorld::smashRock(int idx)
{
    if (idx < 0 || idx >= 3 || !rock_active_[idx]) return;
    if (energy_ < 4) { emitSfx(kSfxError); return; }
    energy_ -= 4;
    const int rx = rock_tx_[idx], ry = rock_ty_[idx];
    rock_active_[idx] = 0;
    const uint8_t st = static_cast<uint8_t>(2 + (rng_ & 1u) + (daily_luck_ > 0 ? 1 : 0));
    stone_ = static_cast<uint8_t>(std::min(99, stone_ + st));
    skill_xp_[3] = static_cast<uint16_t>(std::min(999, skill_xp_[3] + 1));
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    if ((rng_ & 3u) == 0u) coal_ = static_cast<uint8_t>(std::min(99, coal_ + 1));
    if ((rng_ & 1u) == 0u || daily_luck_ >= 1 || farm_map_ == 3) {
        ore_copper_ = static_cast<uint8_t>(std::min(99, ore_copper_ + 1));
        spawnPopup(rx, ry, "+STONE +CU", rgb565be(238, 178, 108));
    } else {
        char m[16]; std::snprintf(m, sizeof(m), "+%u STONE", static_cast<unsigned>(st));
        spawnPopup(rx, ry, m, rgb565be(210, 218, 228));
    }
    spawnBurst(rx, ry, rgb565be(182, 188, 196), 8);
    emitSfx(kSfxHoe);
    save_dirty_ = true;
}

void FarmWorld::chopTree(int tx, int ty)
{
    if (tx < 0 || tx >= kMapW || ty < 0 || ty >= kMapH) return;
    FarmTile& t = tiles_[ty * kMapW + tx];
    const auto tk = static_cast<TileKind>(t.kind);
    if (tk != TileKind::Tree && tk != TileKind::Stump) return;
    if (energy_ < 4) { spawnPopup(tx, ty, "TIRED", rgb565be(255, 120, 90)); emitSfx(kSfxError); return; }
    energy_ -= 4;
    if (tree_chop_tx_ != tx || tree_chop_ty_ != ty) {
        tree_chop_tx_ = tx; tree_chop_ty_ = ty; tree_chops_ = 0;
    }
    ++tree_chops_;
    spawnBurst(tx, ty, rgb565be(162, 112, 62), 6);
    emitSfx(kSfxHoe);
    if (tk == TileKind::Tree && tree_chops_ >= 3) {
        tree_chops_ = 0;
        t.kind = static_cast<uint8_t>(TileKind::Stump);
        t.growth_days = 0;
        const uint8_t w_gain = static_cast<uint8_t>(6 + (daily_luck_ > 0 ? 2 : 0) + (farm_map_ == 2 ? 2 : 0));
        wood_ = static_cast<uint8_t>(std::min(99, wood_ + w_gain));
        skill_xp_[2] = static_cast<uint16_t>(std::min(999, skill_xp_[2] + 2));
        char m[16]; std::snprintf(m, sizeof(m), "+%u WOOD!", static_cast<unsigned>(w_gain));
        spawnPopup(tx, ty, m, rgb565be(224, 176, 98));
        emitSfx(kSfxHarvest);
        save_dirty_ = true;
    } else if (tk == TileKind::Stump && tree_chops_ >= 2) {
        tree_chops_ = 0;
        t.kind = static_cast<uint8_t>(TileKind::GrassA);
        t.growth_days = 0;
        wood_ = static_cast<uint8_t>(std::min(99, wood_ + 2));
        spawnPopup(tx, ty, "+2 STUMP!", rgb565be(214, 168, 92));
        emitSfx(kSfxHarvest);
        save_dirty_ = true;
    } else {
        char m[16]; std::snprintf(m, sizeof(m), tk == TileKind::Tree ? "CHOP %u/3" : "STUMP %u/2", static_cast<unsigned>(tree_chops_));
        spawnPopup(tx, ty, m, rgb565be(236, 204, 138));
    }
}

bool FarmWorld::checkTv()
{
    if (tv_checked_) {
        char m[16]; std::snprintf(m, sizeof(m), "LUCK: %s", kLuckNames[std::clamp<int>(daily_luck_ + 1, 0, 3)]);
        spawnPopupWorld((in_house_ ? rx_ : px_) * kTilePx + 16.0f, (in_house_ ? ry_ : py_) * kTilePx - 24.0f, m, rgb565be(168, 232, 255));
        emitSfx(kSfxClick);
        return false;
    }
    tv_checked_ = 1;
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    daily_luck_ = static_cast<int8_t>(static_cast<int>(rng_ % 4u) - 1); // -1..+2!
    const bool recipe_day = ((day_ % 7 == 0) || (day_ % 7 == 3));
    if (recipe_day) snacks_ = static_cast<uint8_t>(std::min(99, snacks_ + 1));
    char m[16];
    std::snprintf(m, sizeof(m), recipe_day ? "%s +SNACK" : "LUCK:%s", kLuckNames[std::clamp<int>(daily_luck_ + 1, 0, 3)]);
    spawnPopupWorld((in_house_ ? rx_ : px_) * kTilePx + 16.0f, (in_house_ ? ry_ : py_) * kTilePx - 24.0f, m, rgb565be(255, 236, 128));
    emitSfx(kSfxCoin);
    save_dirty_ = true;
    return true;
}

bool FarmWorld::craftMachine(int idx)
{
    if (idx < 0 || idx > 4) return false;
    const uint8_t bit = static_cast<uint8_t>(1u << idx);
    if (machines_mask_ & bit) { return runMachines(); }
    bool ok = false;
    if (idx == 0 && stone_ >= 15 && ore_copper_ >= 5) { stone_ -= 15; ore_copper_ -= 5; ok = true; }
    else if (idx == 1 && wood_ >= 15 && stone_ >= 15) { wood_ -= 15; stone_ -= 15; ok = true; }
    else if (idx == 2 && wood_ >= 20 && stone_ >= 15) { wood_ -= 20; stone_ -= 15; ok = true; }
    else if (idx == 3 && wood_ >= 25 && bars_ >= 2) {
        wood_ -= 25;
        int rem = 2;
        for (int b = 0; b < 3 && rem > 0; ++b) { const int tk = std::min<int>(rem, bars_v14_[b]); bars_v14_[b] -= static_cast<uint8_t>(tk); rem -= tk; }
        syncBagTotals(); ok = true;
    } else if (idx == 4 && wood_ >= 15 && bars_ >= 1) {
        wood_ -= 15;
        for (int b = 0; b < 3; ++b) { if (bars_v14_[b] > 0) { --bars_v14_[b]; break; } }
        syncBagTotals(); ok = true;
    }
    if (!ok) { emitSfx(kSfxError); return false; }
    machines_mask_ |= bit;
    char m[16]; std::snprintf(m, sizeof(m), "BUILT %s", kMachineNames[idx]);
    spawnPopupWorld(px_ * kTilePx + 16.0f, py_ * kTilePx - 24.0f, m, rgb565be(255, 232, 92));
    emitSfx(kSfxCoin);
    save_dirty_ = true;
    return true;
}

bool FarmWorld::collectMachines()
{
    int got = 0;
    for (int m = 0; m < 4; ++m) {
        if ((machine_ready_mask_ & (1u << m)) == 0) continue;
        machine_ready_mask_ &= static_cast<uint8_t>(~(1u << m));
        const uint8_t tier = machine_out_tier_[m] % 3;
        if (m == 0) bars_v14_[tier] = static_cast<uint8_t>(std::min(99, bars_v14_[tier] + 1));
        else artisan_v14_[tier] = static_cast<uint8_t>(std::min(99, artisan_v14_[tier] + 1));
        ++got;
    }
    if (got == 0) { emitSfx(kSfxClick); return false; }
    syncBagTotals();
    spawnPopupWorld(px_ * kTilePx + 16.0f, py_ * kTilePx - 24.0f, "COLLECTED!", rgb565be(164, 252, 168));
    emitSfx(kSfxCoin);
    save_dirty_ = true;
    return true;
}

bool FarmWorld::runMachines()
{
    if (machine_ready_mask_) return collectMachines();
    int started = 0;
    if ((machines_mask_ & 1u) && machine_sec_[0] == 0 && coal_ > 0) {
        if (ore_copper_ >= 5)      { ore_copper_ -= 5; --coal_; machine_sec_[0] = kMachineTimes[0]; machine_out_tier_[0] = 0; ++started; }
        else if (ore_iron_ >= 5)   { ore_iron_ -= 5;   --coal_; machine_sec_[0] = kMachineTimes[0]; machine_out_tier_[0] = 1; ++started; }
        else if (ore_gold_ >= 5)   { ore_gold_ -= 5;   --coal_; machine_sec_[0] = kMachineTimes[0]; machine_out_tier_[0] = 2; ++started; }
    }
    if ((machines_mask_ & 2u) && machine_sec_[1] == 0 && eggs_ > 0) {
        for (int b = 0; b < 4; ++b) if (eggs_by_breed_[b] > 0) { --eggs_by_breed_[b]; break; }
        syncBagTotals();
        machine_sec_[1] = kMachineTimes[1]; machine_out_tier_[1] = 0; ++started;
    }
    if ((machines_mask_ & 4u) && machine_sec_[2] == 0 && milk_ > 0) {
        --milk_; machine_sec_[2] = kMachineTimes[2]; machine_out_tier_[2] = 1; ++started;
    }
    if ((machines_mask_ & 8u) && machine_sec_[3] == 0) {
        for (int c = 0; c < kCropCount; ++c) {
            if (harvested_[c] > 0) {
                --harvested_[c]; machine_sec_[3] = kMachineTimes[3]; machine_out_tier_[3] = 2; ++started; break;
            }
        }
    }
    if (started == 0) { emitSfx(kSfxError); return false; }
    spawnPopupWorld(px_ * kTilePx + 16.0f, py_ * kTilePx - 24.0f, "STARTED!", rgb565be(255, 224, 118));
    emitSfx(kSfxHoe);
    save_dirty_ = true;
    return true;
}

void FarmWorld::handleJournalTap(int sx, int sy)
{
    if (sx < 74 || sx > 394 || sy < 94 || sy > 376) {
        ui_mode_ = UiMode::None; emitSfx(kSfxClick); return;
    }
    if (sy >= 302 && sy <= 350) {
        if (sx < 182) { journal_page_ = static_cast<uint8_t>((journal_page_ + 4) % 5); emitSfx(kSfxClick); }
        else if (sx < 286) { ui_mode_ = UiMode::None; emitSfx(kSfxClick); }
        else { journal_page_ = static_cast<uint8_t>((journal_page_ + 1) % 5); emitSfx(kSfxClick); }
        return;
    }
    if (journal_page_ == 0) {
        const int row = (sy >= 138 && sy < 178) ? 0
                      : (sy >= 178 && sy < 218) ? 1
                      : (sy >= 218 && sy < 258) ? 2
                      : (sy >= 258 && sy < 298) ? 3 : -1;
        if (row >= 0) claimBundle(row);
    } else if (journal_page_ == 1) {
        // Skills (tap row to pick Lv5 Profession branch A/B!) + TV button!
        if (sy >= 140 && sy < 240) {
            const int s = (sy < 190 ? 0 : 2) + (sx >= 234 ? 1 : 0);
            if (skillLevel(s) >= 5) {
                prof_lv5_[s] = (prof_lv5_[s] == 1) ? 2 : 1;
                save_dirty_ = true; emitSfx(kSfxCoin);
                spawnPopupWorld(px_ * kTilePx + 16.0f, py_ * kTilePx - 24.0f, kProfNames[s][prof_lv5_[s] - 1], rgb565be(255, 232, 96));
            } else emitSfx(kSfxClick);
        } else if (sy >= 244 && sy <= 298) {
            if (sx >= 92 && sx < 248) { ui_mode_ = UiMode::None; enterMine(); }
            else if (sx >= 248 && sx <= 376) checkTv();
        }
    } else if (journal_page_ == 2) {
        if (sy >= 170 && sy < 214) craftMachine(sx < 234 ? 0 : 1);
        else if (sy >= 214 && sy < 256) craftMachine(sx < 234 ? 2 : 3);
        else if (sy >= 256 && sy <= 298) {
            if (sx < 234) craftMachine(4);
            else runMachines();
        }
    } else if (journal_page_ == 3) {
        const int row = (sy >= 138 && sy < 178) ? 0
                      : (sy >= 178 && sy < 218) ? 1
                      : (sy >= 218 && sy < 258) ? 2
                      : (sy >= 258 && sy < 298) ? 3 : -1;
        if (row >= 0) giftNpc(row);
    } else {
        // Page 5: Farm Hubs (Coop | Mine | Greenhouse | Map | Hay/Recycle)
        if (sy >= 140 && sy < 188) {
            ui_mode_ = UiMode::None;
            if (sx < 234) enterCoop();
            else enterMine();
        } else if (sy >= 194 && sy < 242) {
            if (sx < 234) { ui_mode_ = UiMode::None; enterGreenhouse(); }
            else openMapSelect();
        } else if (sy >= 248 && sy < 296) {
            if (sx < 234) recycleTrash();
            else sellFishDirect(player_tx_, player_ty_);
        }
    }
}

void FarmWorld::handleMapSelectTap(int sx, int sy)
{
    if (sx < 74 || sx > 394 || sy < 94 || sy > 376) return;
    const int col = (sx < 234) ? 0 : 1;
    const int row = (sy >= 142 && sy < 224) ? 0 : ((sy >= 232 && sy < 314) ? 1 : -1);
    if (row >= 0) {
        selectFarmMapAndStart(static_cast<uint8_t>(row * 2 + col));
    } else if (sy >= 318 && sy <= 360) {
        selectFarmMapAndStart(farm_map_);
    }
}

void FarmWorld::enterCoop()
{
#ifdef HAS_MOONLIGHT_ASSETS
    in_house_ = false; in_town_ = false; in_mine_ = false; in_greenhouse_ = false;
    in_coop_ = true; fish_state_ = FishState::Idle; ai_fishing_ = false; ui_mode_ = UiMode::None;
    for (auto& pp : popups_) pp.life = 0.0f;
    room_tx_ = 4; room_ty_ = 6; rx_ = 4.0f; ry_ = 6.0f;
    path_head_ = 0; path_len_ = 0; target_kind_ = PendingTarget::None;
    emitSfx(kSfxDoor);
    spawnPopupWorld(4.5f * kTilePx, 5.5f * kTilePx, "COOP & BARN", rgb565be(255, 232, 118));
#endif
}

void FarmWorld::exitCoop()
{
    in_coop_ = false;
    player_tx_ = 4; player_ty_ = 9; px_ = 4.0f; py_ = 9.0f; dir_ = 0;
    path_head_ = 0; path_len_ = 0; target_kind_ = PendingTarget::None;
    emitSfx(kSfxDoor);
}

void FarmWorld::feedCoopHay()
{
    if (hay_ == 0) {
        spawnPopupWorld(4.5f * kTilePx, 2.2f * kTilePx, "NO HAY!", rgb565be(255, 130, 110));
        emitSfx(kSfxError);
        return;
    }
    const int need = std::max(0, 8 - static_cast<int>(coop_trough_));
    const int put = std::min<int>(std::max(1, need), hay_);
    hay_ = static_cast<uint8_t>(hay_ - put);
    coop_trough_ = static_cast<uint8_t>(std::min(8, coop_trough_ + put));
    // Immediately mark animals fed for today & +2 heart points!
    for (int i = 0; i < 8; ++i) {
        if ((animal_fed_mask_ & (1u << i)) == 0 && coop_trough_ > 0) {
            animal_fed_mask_ |= static_cast<uint8_t>(1u << i);
            animal_hearts_[i] = static_cast<uint8_t>(std::min(50, animal_hearts_[i] + 2));
        }
    }
    spawnPopupWorld(4.5f * kTilePx, 2.0f * kTilePx, "FED HAY +2!", rgb565be(164, 252, 168));
    emitSfx(kSfxPet);
    save_dirty_ = true;
}

void FarmWorld::handleCoopTap(int sx, int sy)
{
    const int rx = (sx - kRoomOx) / kTilePx;
    const int ry = (sy - kRoomOy) / kTilePx;
    if (rx < 0 || rx >= kRoomW || ry < 0 || ry >= kRoomH) return;
    if (rx >= 4 && rx <= 5 && ry >= 7) { exitCoop(); return; }
    if (rx >= 2 && rx <= 7 && ry >= 1 && ry <= 3) { feedCoopHay(); return; }
    if (rx <= 3 && ry >= 4 && ry <= 6) { interactChicken(0); return; }
    if (rx >= 4 && rx <= 6 && ry >= 4 && ry <= 6) { interactChicken(1); return; }
    if (rx >= 7 && ry >= 4 && ry <= 6) { interactCow(); return; }
}

void FarmWorld::setupMineFloor(int floor)
{
    mine_floor_ = static_cast<uint8_t>(std::clamp(floor, 1, 120));
    if (mine_floor_ > mine_peak_floor_) mine_peak_floor_ = mine_floor_;
    mine_ladder_open_ = 0;
    mine_goal_ = MineGoal::None;
    mine_goal_idx_ = -1;
    static constexpr int kRPos[6][2] = {{2, 4}, {4, 3}, {7, 3}, {3, 5}, {6, 5}, {8, 4}};
    for (int i = 0; i < 6; ++i) {
        mine_rock_active_[i] = 1;
        mine_rock_tx_[i] = static_cast<uint8_t>(kRPos[i][0]);
        mine_rock_ty_[i] = static_cast<uint8_t>(kRPos[i][1]);
    }
    const int scnt = (mine_floor_ >= 5) ? 2 : 1;
    const int base_hp = (mine_floor_ >= 80) ? 6 : (mine_floor_ >= 40 ? 4 : 2);
    for (int i = 0; i < 2; ++i) {
        slimes_[i].alive = (i < scnt);
        slimes_[i].x = (i == 0) ? 5.6f : 2.4f;
        slimes_[i].y = (i == 0) ? 4.2f : 5.4f;
        slimes_[i].hp = base_hp + ((mine_floor_ % 40) / 15);
        slimes_[i].hit_flash = 0.0f;
    }
    room_tx_ = 4; room_ty_ = 6; rx_ = 4.0f; ry_ = 6.0f;
    mine_tx_ = 4.0f; mine_ty_ = 6.0f; dir_ = 1; // face inward toward rocks & elevator!
    for (auto& pt : particles_) pt.life = 0.0f;
}

void FarmWorld::startWalkToMine()
{
#ifdef HAS_MOONLIGHT_ASSETS
    if (in_mine_) return;
    if (in_town_ || in_house_ || in_coop_ || in_greenhouse_) return;
    ui_mode_ = UiMode::None;
    cancelFishing();
    if (std::abs(player_tx_ - 28) + std::abs(player_ty_ - 6) <= 1) {
        enterMine();
        return;
    }
    int plen = 0;
    target_kind_ = PendingTarget::ToMine;
    if (!findPath(player_tx_, player_ty_, 28, 6, plen) &&
        !findPath(player_tx_, player_ty_, 27, 6, plen)) {
        target_kind_ = PendingTarget::None;
        enterMine();
    }
#endif
}

void FarmWorld::enterMine()
{
#ifdef HAS_MOONLIGHT_ASSETS
    in_house_ = false; in_town_ = false; in_coop_ = false; in_greenhouse_ = false;
    in_mine_ = true; fish_state_ = FishState::Idle; ai_fishing_ = false; ui_mode_ = UiMode::None;
    path_head_ = 0; path_len_ = 0; target_kind_ = PendingTarget::None;
    for (auto& pp : popups_) pp.life = 0.0f;
    setupMineFloor(mine_floor_);
    emitSfx(kSfxDoor);
    const char* zname = (mine_floor_ >= 80) ? "LAVA" : (mine_floor_ >= 40 ? "ICE" : "MINE");
    char msg[16]; std::snprintf(msg, sizeof(msg), "%s FL.%u", zname, static_cast<unsigned>(mine_floor_));
    spawnPopupWorld(4.5f * kTilePx, 5.2f * kTilePx, msg,
                    (mine_floor_ >= 80) ? rgb565be(255, 168, 96) : (mine_floor_ >= 40 ? rgb565be(164, 226, 255) : rgb565be(232, 224, 180)));
#endif
}

void FarmWorld::exitMine()
{
    in_mine_ = false;
    mine_goal_ = MineGoal::None;
    mine_goal_idx_ = -1;
    player_tx_ = 28; player_ty_ = 6; px_ = 28.0f; py_ = 6.0f; dir_ = 0;
    path_head_ = 0; path_len_ = 0; target_kind_ = PendingTarget::None;
    for (auto& pt : particles_) pt.life = 0.0f;
    emitSfx(kSfxDoor);
}

void FarmWorld::attackMineSlime(int idx)
{
    if (idx < 0 || idx > 1 || !slimes_[idx].alive) return;
    if (energy_ < 2) { emitSfx(kSfxError); return; }
    energy_ -= 2;
    mine_sword_timer_ = 0.28f;
    const float kdx = slimes_[idx].x - rx_, kdy = slimes_[idx].y - ry_;
    const float kd = std::max(0.01f, std::sqrt(kdx * kdx + kdy * kdy));
    dir_ = (std::fabs(kdx) > std::fabs(kdy)) ? (kdx > 0 ? 2 : 3) : (kdy > 0 ? 0 : 1);
    const int dmg = 1 + (skillLevel(4) >= 5 ? 1 : 0);
    slimes_[idx].hp -= dmg;
    slimes_[idx].hit_flash = 0.25f;
    // Authentic Stardew sword knockback!
    slimes_[idx].x = std::clamp(slimes_[idx].x + (kdx / kd) * 0.65f, 1.3f, 8.2f);
    slimes_[idx].y = std::clamp(slimes_[idx].y + (kdy / kd) * 0.65f, 2.6f, 6.8f);
    const uint16_t scol = (mine_floor_ >= 80) ? rgb565be(255, 108, 72)
                        : (mine_floor_ >= 40) ? rgb565be(128, 224, 255) : rgb565be(118, 240, 108);
    spawnBurst(static_cast<int>(slimes_[idx].x), static_cast<int>(slimes_[idx].y), scol, 7);
    skill_xp_combat_ = static_cast<uint16_t>(std::min(999, skill_xp_combat_ + 2));
    if (slimes_[idx].hp <= 0) {
        slimes_[idx].alive = false;
        gold_ += 35; earned_today_ += 35;
        if ((rng_ & 1u) == 0u) coal_ = static_cast<uint8_t>(std::min(99, coal_ + 1));
        spawnPopupWorld(slimes_[idx].x * kTilePx + 16.0f, slimes_[idx].y * kTilePx - 16.0f, "KO! +35G", rgb565be(148, 255, 168));
        emitSfx(kSfxCoin);
        // Slaying monsters can also reveal the Ladder down!
        if (!mine_ladder_open_ && (rng_ % 3u) == 0u) {
            mine_ladder_open_ = 1;
            mine_ladder_tx_ = static_cast<uint8_t>(std::clamp(static_cast<int>(slimes_[idx].x + 0.5f), 2, 7));
            mine_ladder_ty_ = static_cast<uint8_t>(std::clamp(static_cast<int>(slimes_[idx].y + 0.5f), 3, 6));
            spawnPopupWorld(mine_ladder_tx_ * kTilePx + 16.0f, mine_ladder_ty_ * kTilePx - 24.0f, "LADDER!", rgb565be(255, 238, 112));
        }
    } else {
        spawnPopupWorld(slimes_[idx].x * kTilePx + 16.0f, slimes_[idx].y * kTilePx - 16.0f, "HIT!", rgb565be(255, 224, 96));
        emitSfx(kSfxHoe);
    }
    save_dirty_ = true;
}

void FarmWorld::smashMineRock(int idx)
{
    if (idx < 0 || idx >= 6 || !mine_rock_active_[idx]) return;
    if (energy_ < 4) { emitSfx(kSfxError); return; }
    energy_ -= 4;
    const int tx = mine_rock_tx_[idx], ty = mine_rock_ty_[idx];
    dir_ = (std::fabs(tx - rx_) > std::fabs(ty - ry_)) ? (tx > rx_ ? 2 : 3) : (ty > ry_ ? 0 : 1);
    tool_swing_id_ = 3;
    tool_swing_timer_ = 0.25f;
    mine_rock_active_[idx] = 0;
    stone_ = static_cast<uint8_t>(std::min(99, stone_ + 2));
    skill_xp_[3] = static_cast<uint16_t>(std::min(999, skill_xp_[3] + 2));
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    if ((rng_ & 3u) == 0u) coal_ = static_cast<uint8_t>(std::min(99, coal_ + 1));
    const int r = static_cast<int>(rng_ % 100u) + daily_luck_ * 6;
    uint16_t spark_col = rgb565be(190, 198, 208);
    if (mine_floor_ >= 80 && r > 32) {
        if (r > 88) {
            gold_ += 45; earned_today_ += 45; spark_col = rgb565be(255, 132, 212);
            spawnPopupWorld(tx * kTilePx + 16.0f, ty * kTilePx - 8.0f, "GEM! +45G", spark_col);
        } else {
            ore_gold_ = static_cast<uint8_t>(std::min(99, ore_gold_ + 1)); spark_col = rgb565be(255, 220, 72);
            spawnPopupWorld(tx * kTilePx + 16.0f, ty * kTilePx - 8.0f, "+GOLD ORE", spark_col);
        }
    } else if (mine_floor_ >= 40 && r > 35) {
        ore_iron_ = static_cast<uint8_t>(std::min(99, ore_iron_ + 1)); spark_col = rgb565be(186, 226, 255);
        spawnPopupWorld(tx * kTilePx + 16.0f, ty * kTilePx - 8.0f, "+IRON ORE", spark_col);
    } else if (mine_floor_ >= 10 && r > 72) {
        ore_gold_ = static_cast<uint8_t>(std::min(99, ore_gold_ + 1)); spark_col = rgb565be(255, 220, 72);
        spawnPopupWorld(tx * kTilePx + 16.0f, ty * kTilePx - 8.0f, "+GOLD ORE", spark_col);
    } else if (mine_floor_ >= 5 && r > 55) {
        ore_iron_ = static_cast<uint8_t>(std::min(99, ore_iron_ + 1)); spark_col = rgb565be(210, 224, 240);
        spawnPopupWorld(tx * kTilePx + 16.0f, ty * kTilePx - 8.0f, "+IRON ORE", spark_col);
    } else {
        ore_copper_ = static_cast<uint8_t>(std::min(99, ore_copper_ + 1)); spark_col = rgb565be(238, 162, 86);
        spawnPopupWorld(tx * kTilePx + 16.0f, ty * kTilePx - 8.0f, "+CU +COAL", spark_col);
    }
    spawnBurst(tx, ty, spark_col, 9);
    // Open Ladder Down if lucky or last rock cleared!
    int left = 0; for (int i = 0; i < 6; ++i) left += mine_rock_active_[i];
    if (!mine_ladder_open_ && (left == 0 || (rng_ % 3u) == 0u)) {
        mine_ladder_open_ = 1; mine_ladder_tx_ = static_cast<uint8_t>(tx); mine_ladder_ty_ = static_cast<uint8_t>(ty);
        spawnPopupWorld(tx * kTilePx + 16.0f, ty * kTilePx - 26.0f, "LADDER!", rgb565be(255, 238, 112));
    }
    emitSfx(kSfxHoe);
    save_dirty_ = true;
}

void FarmWorld::handleMineTap(int sx, int sy)
{
    const int rx = (sx - kRoomOx) / kTilePx;
    const int ry = (sy - kRoomOy) / kTilePx;
    if (rx < 0 || rx >= kRoomW || ry < 0 || ry >= kRoomH) return;
    if (rx >= 4 && rx <= 5 && ry >= 7) {
        mine_goal_ = MineGoal::Exit; mine_goal_idx_ = -1;
        mine_tx_ = 4.5f; mine_ty_ = 6.7f;
        return;
    }
    // Top Elevator jumps to next unlocked 5-floor checkpoint!
    if (rx >= 4 && rx <= 5 && ry <= 2) {
        mine_goal_ = MineGoal::Elevator; mine_goal_idx_ = -1;
        mine_tx_ = 4.5f; mine_ty_ = 2.8f;
        return;
    }
    if (mine_ladder_open_ && rx == mine_ladder_tx_ && ry == mine_ladder_ty_) {
        mine_goal_ = MineGoal::Ladder; mine_goal_idx_ = -1;
        mine_tx_ = static_cast<float>(mine_ladder_tx_);
        mine_ty_ = static_cast<float>(mine_ladder_ty_);
        return;
    }
    for (int i = 0; i < 2; ++i) {
        if (!slimes_[i].alive) continue;
        if (std::fabs(rx - slimes_[i].x) <= 1.2f && std::fabs(ry - slimes_[i].y) <= 1.2f) {
            mine_goal_ = MineGoal::Slime; mine_goal_idx_ = i;
            mine_tx_ = slimes_[i].x; mine_ty_ = slimes_[i].y;
            return;
        }
    }
    for (int i = 0; i < 6; ++i) {
        if (mine_rock_active_[i] && mine_rock_tx_[i] == rx && mine_rock_ty_[i] == ry) {
            if (active_tool_ != ToolKind::Pickaxe) {
                spawnPopupWorld(rx * kTilePx + 16.0f, ry * kTilePx - 12.0f, "USE PICKAXE!", rgb565be(255, 196, 96));
                emitSfx(kSfxError);
                return;
            }
            mine_goal_ = MineGoal::Rock; mine_goal_idx_ = i;
            mine_tx_ = static_cast<float>(rx); mine_ty_ = static_cast<float>(ry);
            return;
        }
    }
    if (isWalkableRoom(rx, ry)) {
        mine_goal_ = MineGoal::None; mine_goal_idx_ = -1;
        mine_tx_ = static_cast<float>(rx); mine_ty_ = static_cast<float>(ry);
    }
}

void FarmWorld::enterGreenhouse()
{
    if (!greenhouse_) {
        spawnPopupWorld(px_ * kTilePx + 16.0f, py_ * kTilePx - 20.0f, "DO BUNDLES!", rgb565be(255, 196, 96));
        emitSfx(kSfxError);
        return;
    }
    in_house_ = false; in_town_ = false; in_coop_ = false; in_mine_ = false;
    in_greenhouse_ = true; fish_state_ = FishState::Idle; ai_fishing_ = false; ui_mode_ = UiMode::None;
    for (auto& pp : popups_) pp.life = 0.0f;
    emitSfx(kSfxDoor);
    spawnPopupWorld(4.5f * kTilePx, 5.2f * kTilePx, "GREENHOUSE", rgb565be(148, 255, 168));
}

void FarmWorld::exitGreenhouse()
{
    in_greenhouse_ = false;
    player_tx_ = 22; player_ty_ = 8; px_ = 22.0f; py_ = 8.0f; dir_ = 0;
    emitSfx(kSfxDoor);
}

void FarmWorld::handleGreenhouseTap(int sx, int sy)
{
    const int rx = (sx - kRoomOx) / kTilePx;
    const int ry = (sy - kRoomOy) / kTilePx;
    if (rx < 0 || rx >= kRoomW || ry < 0 || ry >= kRoomH) return;
    if (rx >= 4 && rx <= 5 && ry >= 7) { exitGreenhouse(); return; }
    const int gx = rx - 1, gy = ry - 1;
    if (gx < 0 || gx >= kGhW || gy < 0 || gy >= kGhH) return;
    GhTile& gt = gh_tiles_[gy * kGhW + gx];
    if (gt.crop != 0xFF && gt.stage >= 3) {
        const int ci = std::min<int>(kCropCount - 1, gt.crop);
        harvested_[ci] = static_cast<uint8_t>(std::min(99, harvested_[ci] + 1));
        addQualityItem(0, 0, gt.fert == 1 ? 25 : 0);
        skill_xp_[0] = static_cast<uint16_t>(std::min(999, skill_xp_[0] + 1));
        gt.crop = 0xFF; gt.stage = 0; gt.growth = 0;
        spawnPopupWorld(rx * kTilePx + 16.0f, ry * kTilePx - 8.0f, "+1 GH CROP", rgb565be(148, 255, 168));
        emitSfx(kSfxHarvest);
        save_dirty_ = true;
    } else if (gt.crop == 0xFF && seeds_[selected_crop_] > 0) {
        --seeds_[selected_crop_];
        gt.crop = selected_crop_; gt.stage = 0; gt.growth = 0;
        if (fert_type_ > 0 && fert_stock_[fert_type_ - 1] > 0) {
            gt.fert = fert_type_; --fert_stock_[fert_type_ - 1];
        }
        emitSfx(kSfxPlant);
        save_dirty_ = true;
    } else {
        emitSfx(kSfxError);
    }
}

void FarmWorld::handleCreatorTap(int sx, int sy)
{
    if (sx < 74 || sx > 394 || sy < 94 || sy > 376) {
        ui_mode_ = UiMode::None;
        save_dirty_ = true;
        emitSfx(kSfxClick);
        return;
    }
    // Tap live preview to rotate facing or cycle pet!
    if (sy >= 128 && sy <= 200) {
        if (sx >= 96 && sx <= 224) {
            preview_dir_ = static_cast<uint8_t>((preview_dir_ + 1) % 3);
            emitSfx(kSfxClick);
        } else if (sx >= 226 && sx <= 372) {
            pet_choice_ = static_cast<uint8_t>((pet_choice_ + 1) % 3);
            save_dirty_ = true;
            emitSfx(pet_choice_ == 1 ? kSfxWoof : kSfxMeow);
        }
        return;
    }
    // Big bottom nav bar: Prev | Names | Next/Done! (y=302..346, h=42)
    if (sy >= 300 && sy <= 350) {
        if (sx < 180) {
            creator_page_ = static_cast<uint8_t>((creator_page_ + 3) % 4);
            emitSfx(kSfxClick);
        } else if (sx < 278) {
            ui_mode_ = UiMode::CreatorNames;
            emitSfx(kSfxClick);
        } else {
            if (creator_page_ < 3) {
                ++creator_page_;
                emitSfx(kSfxClick);
            } else {
                ui_mode_ = UiMode::None;
                save_dirty_ = true;
                emitSfx(kSfxCoin);
                spawnPopupWorld((in_house_ ? rx_ : px_) * kTilePx + 16.0f,
                                (in_house_ ? ry_ : py_) * kTilePx - 18.0f,
                                "LOOK SAVED!", rgb565be(255, 232, 92));
            }
        }
        return;
    }
    // 2 HUGE 276x38 option rows per page! (left half = -1, right half = +1)
    auto step_mod = [](uint8_t& v, int n, int delta) {
        v = static_cast<uint8_t>((static_cast<int>(v) + delta + n) % n);
    };
    const int row = (sy >= 204 && sy <= 246) ? 0
                  : (sy >= 248 && sy <= 294) ? 1 : -1;
    if (row >= 0 && sx >= 92 && sx <= 376) {
        const int delta = (sx >= 234) ? 1 : -1;
        if (creator_page_ == 0) {
            if (row == 0) step_mod(char_gender_, 2, delta);
            else step_mod(char_skin_, 6, delta);
        } else if (creator_page_ == 1) {
            if (row == 0) step_mod(char_hair_, 12, delta);
            else step_mod(char_hair_col_, 8, delta);
        } else if (creator_page_ == 2) {
            if (row == 0) step_mod(char_shirt_, 12, delta);
            else step_mod(char_hat_, 8, delta);
        } else {
            if (row == 0) step_mod(char_pants_, 6, delta);
            else step_mod(pet_choice_, 3, delta);
        }
        composeFarmer();
        save_dirty_ = true;
        emitSfx(kSfxClick);
    }
}

void FarmWorld::handleNamesTap(int sx, int sy)
{
    if (sx < 80 || sx > 388 || sy < 98 || sy > 370) {
        ui_mode_ = UiMode::None;
        save_dirty_ = true;
        emitSfx(kSfxClick);
        return;
    }
    if (sy >= 146 && sy <= 192) {
        edit_field_ = 0;
        std::snprintf(kbd_buf_, sizeof(kbd_buf_), "%s", farmer_name_);
        kbd_upper_ = (kbd_buf_[0] == '\0');
        ui_mode_ = UiMode::Keyboard;
        emitSfx(kSfxClick);
    } else if (sy >= 196 && sy <= 242) {
        edit_field_ = 1;
        std::snprintf(kbd_buf_, sizeof(kbd_buf_), "%s", farm_name_);
        kbd_upper_ = (kbd_buf_[0] == '\0');
        ui_mode_ = UiMode::Keyboard;
        emitSfx(kSfxClick);
    } else if (sy >= 246 && sy <= 292) {
        edit_field_ = 2;
        std::snprintf(kbd_buf_, sizeof(kbd_buf_), "%s", pet_name_);
        kbd_upper_ = (kbd_buf_[0] == '\0');
        ui_mode_ = UiMode::Keyboard;
        emitSfx(kSfxClick);
    } else if (sy >= 300 && sy <= 350) {
        if (sx < 234) { ui_mode_ = UiMode::CreatorLook; emitSfx(kSfxClick); }
        else { ui_mode_ = UiMode::None; save_dirty_ = true; emitSfx(kSfxCoin); }
    }
}

void FarmWorld::handleKeyboardTap(int sx, int sy)
{
    static constexpr const char* kRows[3] = {"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
    size_t len = std::strlen(kbd_buf_);
    if (sy >= 168 && sy <= 202) {
        const int idx = (sx - 84) / 30;
        if (idx >= 0 && idx < 10 && len < 10) {
            char ch = kRows[0][idx];
            if (!kbd_upper_ && len > 0) ch = static_cast<char>(ch + 32);
            kbd_buf_[len] = ch; kbd_buf_[len + 1] = '\0';
            emitSfx(kSfxClick);
        }
    } else if (sy >= 204 && sy <= 238) {
        const int idx = (sx - 99) / 30;
        if (idx >= 0 && idx < 9 && len < 10) {
            char ch = kRows[1][idx];
            if (!kbd_upper_ && len > 0) ch = static_cast<char>(ch + 32);
            kbd_buf_[len] = ch; kbd_buf_[len + 1] = '\0';
            emitSfx(kSfxClick);
        }
    } else if (sy >= 240 && sy <= 274) {
        if (sx >= 312 && sx <= 378) {
            if (len > 0) kbd_buf_[len - 1] = '\0';
            emitSfx(kSfxClick);
        } else {
            const int idx = (sx - 99) / 30;
            if (idx >= 0 && idx < 7 && len < 10) {
                char ch = kRows[2][idx];
                if (!kbd_upper_ && len > 0) ch = static_cast<char>(ch + 32);
                kbd_buf_[len] = ch; kbd_buf_[len + 1] = '\0';
                emitSfx(kSfxClick);
            }
        }
    } else if (sy >= 280 && sy <= 318) {
        if (sx >= 84 && sx < 158) {
            kbd_buf_[0] = '\0';
            emitSfx(kSfxClick);
        } else if (sx >= 162 && sx < 236) {
            kbd_upper_ = !kbd_upper_;
            emitSfx(kSfxClick);
        } else if (sx >= 240 && sx < 296) {
            if (len > 0 && len < 10) { kbd_buf_[len] = ' '; kbd_buf_[len + 1] = '\0'; }
            emitSfx(kSfxClick);
        } else if (sx >= 300 && sx <= 382) {
            if (kbd_buf_[0]) {
                if (edit_field_ == 0) std::snprintf(farmer_name_, sizeof(farmer_name_), "%s", kbd_buf_);
                else if (edit_field_ == 1) std::snprintf(farm_name_, sizeof(farm_name_), "%s", kbd_buf_);
                else std::snprintf(pet_name_, sizeof(pet_name_), "%s", kbd_buf_);
                save_dirty_ = true;
            }
            ui_mode_ = UiMode::CreatorNames;
            emitSfx(kSfxCoin);
        }
    }
}

void FarmWorld::handleRanchTap(int sx, int sy)
{
    if (sx < 76 || sx > 392 || sy < 96 || sy > 372) {
        ui_mode_ = UiMode::None;
        emitSfx(kSfxClick);
        return;
    }
    // Bottom nav bar: Prev | Close | Next (y=298..344, h=42)
    if (sy >= 294 && sy <= 348) {
        if (sx < 186) { ranch_page_ = static_cast<uint8_t>((ranch_page_ + 2) % 3); emitSfx(kSfxClick); }
        else if (sx < 282) { ui_mode_ = UiMode::None; emitSfx(kSfxClick); }
        else { ranch_page_ = static_cast<uint8_t>((ranch_page_ + 1) % 3); emitSfx(kSfxClick); }
        return;
    }
    // 3 HUGE 272x42 animal cards per page!
    const int row = (sy >= 142 && sy < 188) ? 0
                  : (sy >= 190 && sy < 236) ? 1
                  : (sy >= 238 && sy < 284) ? 2 : -1;
    if (row < 0 || sx < 92 || sx > 376) return;
    if (ranch_page_ == 0 && (row == 0 || row == 1)) {
        uint8_t& br = chicken_breed_[row];
        const uint8_t next = static_cast<uint8_t>((br + 1) & 3u);
        if (next == 0 || gold_ >= kChickenBreedCosts[next]) {
            if (next != 0) gold_ -= kChickenBreedCosts[next];
            br = next; save_dirty_ = true; emitSfx(kSfxCoin);
        } else emitSfx(kSfxError);
    } else if (ranch_page_ == 0 && row == 2) {
        if (!duck_owned_ && gold_ >= kDuckCost) { gold_ -= kDuckCost; duck_owned_ = 1; save_dirty_ = true; emitSfx(kSfxCoin); }
        else emitSfx(duck_owned_ ? kSfxClick : kSfxError);
    } else if (ranch_page_ == 1 && row == 0) {
        if (!rabbit_owned_ && gold_ >= kRabbitCost) { gold_ -= kRabbitCost; rabbit_owned_ = 1; save_dirty_ = true; emitSfx(kSfxCoin); }
        else emitSfx(rabbit_owned_ ? kSfxClick : kSfxError);
    } else if (ranch_page_ == 1 && row == 1) {
        cow_breed_ ^= 1u; save_dirty_ = true; emitSfx(kSfxClick);
    } else if (ranch_page_ == 1 && row == 2) {
        if (!(pasture_mask_ & 1u) && gold_ >= kSheepCost) { gold_ -= kSheepCost; pasture_mask_ |= 1u; save_dirty_ = true; emitSfx(kSfxCoin); }
        else emitSfx((pasture_mask_ & 1u) ? kSfxClick : kSfxError);
    } else if (ranch_page_ == 2 && row == 0) {
        if (!(pasture_mask_ & 2u) && gold_ >= kGoatCost) { gold_ -= kGoatCost; pasture_mask_ |= 2u; save_dirty_ = true; emitSfx(kSfxCoin); }
        else emitSfx((pasture_mask_ & 2u) ? kSfxClick : kSfxError);
    } else if (ranch_page_ == 2 && row == 1) {
        if (!(pasture_mask_ & 4u) && gold_ >= kPigCost) { gold_ -= kPigCost; pasture_mask_ |= 4u; save_dirty_ = true; emitSfx(kSfxCoin); }
        else emitSfx((pasture_mask_ & 4u) ? kSfxClick : kSfxError);
    } else if (ranch_page_ == 2 && row == 2) {
        if (!(pasture_mask_ & 8u) && gold_ >= kHorseCost) {
            gold_ -= kHorseCost; pasture_mask_ |= 8u; save_dirty_ = true; emitSfx(kSfxCoin);
            spawnPopupWorld(horse_.x * kTilePx + 16.0f, horse_.y * kTilePx - 20.0f, "HORSE!", rgb565be(255, 224, 96));
        } else emitSfx((pasture_mask_ & 8u) ? kSfxClick : kSfxError);
    }
}

void FarmWorld::handleSettingsMoreTap(int sx, int sy)
{
    if (sx < 84 || sx > 384 || sy < 114 || sy > 350) {
        ui_mode_ = UiMode::None; emitSfx(kSfxClick); return;
    }
    if (sy >= 158 && sy <= 200) {
        city_idx_ = static_cast<uint8_t>((city_idx_ + 1) % kCityCount);
        weather_valid_ = false;
        hud_cache_day_ = -1;
        save_dirty_ = true;
        emitSfx(kSfxClick);
    } else if (sy >= 202 && sy <= 244) {
        ui_mode_ = UiMode::Settings; emitSfx(kSfxClick);
    } else if (sy >= 246 && sy <= 288) {
        ui_mode_ = UiMode::None; emitSfx(kSfxClick);
    } else if (sy >= 292 && sy <= 332 && sx >= 120 && sx <= 348) {
        // Safe dedicated Reset confirmation dialog (never accidentally wipes save!)
        ui_mode_ = UiMode::ResetConfirm;
        emitSfx(kSfxClick);
    }
}

void FarmWorld::handleResetConfirmTap(int sx, int sy)
{
    if (sy >= 204 && sy <= 254 && sx >= 96 && sx <= 372) {
        ui_mode_ = UiMode::SettingsMore;
        emitSfx(kSfxClick);
    } else if (sy >= 268 && sy <= 308 && sx >= 134 && sx <= 334) {
        resetNewGame();
        ui_mode_ = UiMode::CreatorLook;
        creator_page_ = 0;
    } else if (sx < 84 || sx > 384 || sy < 122 || sy > 336) {
        ui_mode_ = UiMode::SettingsMore;
        emitSfx(kSfxClick);
    }
}

void FarmWorld::interactRanchAnimal(int slot)
{
    Chicken* arr[6] = {&duck_, &rabbit_, &sheep_, &goat_, &pig_, &horse_};
    const uint8_t bit = static_cast<uint8_t>(1u << slot);
    Chicken& a = *arr[slot];
    a.heart_timer = 1.7f;
    a.wait = std::max(a.wait, 1.8f);
    spawnBurst(static_cast<int>(a.x + 0.5f), static_cast<int>(a.y + 0.5f), rgb565be(255, 138, 174), 7);
    if ((extra_petted_ & bit) == 0) {
        const bool need_shears = (slot == 2 && (ranch_tools_mask_ & 2u) == 0u);
        const bool need_pail = (slot == 3 && (ranch_tools_mask_ & 1u) == 0u);
        if (slot < 5) animal_hearts_[3 + slot] = static_cast<uint8_t>(std::min(50, animal_hearts_[3 + slot] + 2));
        if (need_shears || need_pail) {
            spawnPopupWorld((a.x + 0.5f) * kTilePx, a.y * kTilePx - 22.0f, need_shears ? "NEED SHEARS" : "NEED PAIL", rgb565be(255, 196, 110));
            emitSfx(kSfxPet); save_dirty_ = true; return;
        }
        extra_petted_ |= bit;
        const char* txt = "LOVE!";
        if (slot == 0) { duck_eggs_ = std::min<uint8_t>(99, duck_eggs_ + 1); addQualityItem(2, 0, animal_hearts_[3]); txt = "+1 DUCK EGG"; }
        else if (slot == 1) { wool_ = std::min<uint8_t>(99, wool_ + 1); addQualityItem(3, 0, animal_hearts_[4]); txt = "+1 WOOL"; }
        else if (slot == 2) { wool_ = std::min<uint8_t>(99, wool_ + 1); addQualityItem(3, 0, animal_hearts_[5]); txt = "+1 WOOL"; }
        else if (slot == 3) { goat_milk_ = std::min<uint8_t>(99, goat_milk_ + 1); addQualityItem(3, 0, animal_hearts_[6]); txt = "+1 GOAT MILK"; }
        else if (slot == 4) { truffles_ = std::min<uint8_t>(99, truffles_ + 1); addQualityItem(3, 0, animal_hearts_[7]); txt = "+1 TRUFFLE"; }
        else { txt = "NEIGH! +SPD"; }
        spawnPopupWorld((a.x + 0.5f) * kTilePx, a.y * kTilePx - 22.0f, txt, rgb565be(255, 240, 172));
        emitSfx(kSfxPet);
        save_dirty_ = true;
    } else {
        const char* snd = (slot == 0) ? "QUACK!" : (slot == 1) ? "HOP!" : (slot == 2) ? "BAA!"
                        : (slot == 3) ? "MEH!" : (slot == 4) ? "OINK!" : "NEIGH!";
        spawnPopupWorld((a.x + 0.5f) * kTilePx, a.y * kTilePx - 22.0f, snd, rgb565be(255, 240, 172));
        emitSfx(kSfxClick);
    }
}

void FarmWorld::startBootSplash()
{
    boot_splash_ = true;
    boot_stage_ = 0;
    boot_elapsed_ = 0.0f;
    boot_done_timer_ = 0.0f;
    boot_prog_ = 0.10f;
    std::snprintf(boot_msg_, sizeof(boot_msg_), "Connecting Wi-Fi...");
}

void FarmWorld::updateBootStatus(uint8_t stage, const char* msg)
{
    if (!boot_splash_) return;
    if (stage > boot_stage_) boot_stage_ = stage;
    if (msg && msg[0]) std::snprintf(boot_msg_, sizeof(boot_msg_), "%s", msg);
}

void FarmWorld::dismissBootSplash()
{
    if (!boot_splash_) return;
    boot_splash_ = false;
    boot_done_timer_ = 0.0f;
    emitSfx(kSfxHarvest);
}

void FarmWorld::onTapScreen(int sx, int sy)
{
    if (boot_splash_) {
        if (boot_elapsed_ >= 0.4f) dismissBootSplash();
        return;
    }
    if (sleep_banner_ > 0.0f) {
        sleep_banner_ = 0.0f;
        emitSfx(kSfxClick);
        return;
    }
    if (nap_banner_ > 0.0f) {
        // Right button on sleep card: "Owl +1h" (234..372, y=248..302) wakes up for 1 full real hour!
        if (sx >= 234 && sx <= 372 && sy >= 248 && sy <= 302) {
            activateNightOwl();
        } else {
            finishNap();
            emitSfx(kSfxClick);
        }
        return;
    }

#ifdef HAS_MOONLIGHT_ASSETS
    if (ui_mode_ == UiMode::CreatorLook) { handleCreatorTap(sx, sy); return; }
    if (ui_mode_ == UiMode::CreatorNames) { handleNamesTap(sx, sy); return; }
    if (ui_mode_ == UiMode::Keyboard) { handleKeyboardTap(sx, sy); return; }
    if (ui_mode_ == UiMode::Ranch) { handleRanchTap(sx, sy); return; }
    if (ui_mode_ == UiMode::Journal) { handleJournalTap(sx, sy); return; }
    if (ui_mode_ == UiMode::MapSelect) { handleMapSelectTap(sx, sy); return; }
    if (ui_mode_ == UiMode::NpcDialog) { handleNpcDialogTap(sx, sy); return; }
    if (ui_mode_ == UiMode::RestMenu) { handleRestMenuTap(sx, sy); return; }
    if (ui_mode_ == UiMode::SettingsMore) { handleSettingsMoreTap(sx, sy); return; }
    if (ui_mode_ == UiMode::ResetConfirm) { handleResetConfirmTap(sx, sy); return; }
    // Settings Dialog handling (NO reset button on Page 1 — safe big thumb targets!)
    if (ui_mode_ == UiMode::Settings) {
        if (sx >= 102 && sx <= 366 && sy >= 156 && sy <= 198) {
            if (sx < 234) openCreator();
            else if (in_town_) startWalkToFarm();
            else startWalkToTown();
            return;
        }
        if (sx >= 102 && sx <= 366 && sy >= 200 && sy <= 242) {
            if (sx < 234) openRanch();
            else openJournal();
            return;
        }
        if (sx >= 102 && sx <= 366 && sy >= 244 && sy <= 286) {
            setRealtimeClock(!realtime_clock_);
            emitSfx(kSfxClick);
            return;
        }
        if (sy >= 288 && sy <= 332 && sx >= 102 && sx <= 366) {
            if (sx < 252) {
                setSfxMuted(!sfx_muted_);
                if (!sfx_muted_) emitSfx(kSfxClick);
            } else {
                ui_mode_ = UiMode::SettingsMore;
                emitSfx(kSfxClick);
            }
            return;
        }
        ui_mode_ = UiMode::None;
        reset_confirm_timer_ = 0.0f;
        emitSfx(kSfxClick);
        return;
    }

    // Top 12 o'clock clock widget -> open Settings dialog!
    if (sx >= 170 && sx <= 298 && sy >= 12 && sy <= 118) {
        ui_mode_ = UiMode::Settings;
        reset_confirm_timer_ = 0.0f;
        emitSfx(kSfxClick);
        return;
    }

    // Right 3 o'clock: vertical E Energy bar -> open cozy Rest & Eat menu (snacks/meals/tea/ale)!
    if (sx >= 412 && sx <= 462 && sy >= 166 && sy <= 300) {
        ui_mode_ = UiMode::RestMenu;
        emitSfx(kSfxClick);
        return;
    }

    // AI toggle badge neatly beside top Clock widget (clear of Left Tool Dock & Energy bar!)
    if (sx >= 296 && sx <= 346 && sy >= 40 && sy <= 82) {
        ai_toggle_req_ = true;
        emitSfx(kSfxClick);
        spawnPopupWorld((in_house_ ? rx_ : px_) * kTilePx + 16.0f,
                        (in_house_ ? ry_ : py_) * kTilePx - 18.0f,
                        ai_enabled_ ? "AI OFF" : "AI ON",
                        ai_enabled_ ? rgb565be(224, 196, 132) : rgb565be(96, 246, 128));
        return;
    }
    // Left curved vertical 5-slot Stardew Tool Dock (Axe, Hoe, WaterCan, Pickaxe, Scythe)!
    static constexpr int kToolX[5] = {32, 20, 16, 20, 32};
    static constexpr int kToolY[5] = {130, 172, 214, 256, 298};
    static constexpr const char* kToolNames[5] = {"AXE", "HOE", "WATER CAN", "PICKAXE", "SCYTHE"};
    for (int i = 0; i < 5; ++i) {
        if (sx >= kToolX[i] && sx <= kToolX[i] + 40 && sy >= kToolY[i] && sy <= kToolY[i] + 40) {
            active_tool_ = static_cast<ToolKind>(i);
            emitSfx(kSfxClick);
            spawnPopupWorld((in_house_ ? rx_ : px_) * kTilePx + 16.0f,
                            (in_house_ ? ry_ : py_) * kTilePx - 16.0f,
                            kToolNames[i], rgb565be(255, 232, 118));
            return;
        }
    }
    // Option B: Classic straight horizontal 5-slot Stardew Seed/Bag dock (4 crops + Sell basket)
    constexpr int kBarW = 5 * 42 + 10; // 220
    constexpr int kBarX = 234 - kBarW / 2; // 124
    constexpr int kBarY = 382;
    const int base = cropBaseIndex();
    for (int i = 0; i < 5; ++i) {
        const int scx = kBarX + 26 + i * 42;
        const int scy = kBarY + 24;
        if (std::abs(sx - scx) <= 21 && std::abs(sy - scy) <= 24) {
            if (i < 4) {
                const uint8_t slot_crop = static_cast<uint8_t>(base + i);
                if (active_tool_ == ToolKind::Seed && selected_crop_ == slot_crop) {
                    selected_crop_ = static_cast<uint8_t>((selected_crop_ + 1) % kCropCount);
                } else {
                    selected_crop_ = slot_crop;
                }
                active_tool_ = ToolKind::Seed;
                emitSfx(kSfxClick);
                spawnPopupWorld((in_house_ ? rx_ : px_) * kTilePx + 16.0f,
                                (in_house_ ? ry_ : py_) * kTilePx - 16.0f,
                                kCrops[selected_crop_].name, rgb565be(255, 224, 96));
            } else {
                emitSfx(kSfxClick);
                executeAiCommand("CMD SELL");
            }
            return;
        }
    }
#endif

    // Farmhouse interior tap handling!
    if (in_house_) {
        const int rx = (sx - kRoomOx) / kTilePx;
        const int ry = (sy - kRoomOy) / kTilePx;
        if (rx < 0 || rx >= kRoomW || ry < 0 || ry >= kRoomH) {
            return;
        }
        int plen = 0;
        // Tapped the wooden bed (cols 7..9, rows 3..6) -> walk next to bed & nap (real-time) or sleep (fast mode)!
        if (rx >= 7 && ry >= 3 && ry <= 6) {
            if (std::abs(room_tx_ - 6) + std::abs(room_ty_ - 5) <= 1) {
                if (realtime_clock_) takeNap();
                else {
                    slept_on_time_ = (clock_min_ < static_cast<float>(townCurfewMin())) ? 1 : 0;
                    advanceDay();
                }
            } else if (findPathRoom(room_tx_, room_ty_, 6, 5, plen)) {
                target_kind_ = realtime_clock_ ? PendingTarget::RoomNap : PendingTarget::RoomBed;
            }
            return;
        }
        // Tapped the welcome exit mat (cols 4..5, row 7) -> walk to mat & exit!
        if (rx >= 4 && rx <= 5 && ry >= 7) {
            if (room_tx_ >= 4 && room_tx_ <= 5 && room_ty_ == 6) {
                exitHouse();
            } else if (findPathRoom(room_tx_, room_ty_, 4, 6, plen)) {
                target_kind_ = PendingTarget::RoomExit;
            }
            return;
        }
        // Tapped the cozy rug/chair area (cols 1..3, rows 4..6) -> sit down for tea/meal/ale!
        if (rx >= 1 && rx <= 3 && ry >= 4 && ry <= 6) {
            ui_mode_ = UiMode::RestMenu;
            emitSfx(kSfxClick);
            return;
        }
        // Tapped the back-wall bookshelf (cols 4..5, rows 0..2) twice -> New Game Reset!
        if (rx >= 4 && rx <= 5 && ry <= 2) {
            if (reset_confirm_timer_ > 0.0f) {
                resetNewGame();
            } else {
                reset_confirm_timer_ = 4.0f;
                emitSfx(kSfxClick);
                spawnPopupWorld(rx_ * kTilePx + 16.0f, ry_ * kTilePx - 18.0f, "TAP=RESET", rgb565be(255, 196, 86));
            }
            return;
        }
        if (isWalkableRoom(rx, ry)) {
            target_kind_ = PendingTarget::None;
            findPathRoom(room_tx_, room_ty_, rx, ry, plen);
        }
        return;
    }

    if (in_town_) {
        handleTownTap(sx, sy);
        return;
    }
    if (in_coop_) {
        handleCoopTap(sx, sy);
        return;
    }
    if (in_mine_) {
        handleMineTap(sx, sy);
        return;
    }
    if (in_greenhouse_) {
        handleGreenhouseTap(sx, sy);
        return;
    }
    // Tapping during Fishing Minigame gives a crisp upward nudge & hands control to human!
    if (fish_state_ == FishState::Minigame) {
        ai_fishing_ = false;
        fish_bar_vy_ = -1.65f;
        return;
    }

    const int world_x = static_cast<int>(cam_x_ - kScreenW * 0.5f) + sx;
    const int world_y = static_cast<int>(cam_y_ - kScreenH * 0.5f) + sy;
    const int tx = world_x / kTilePx;
    const int ty = world_y / kTilePx;
    if (tx < 0 || tx >= kMapW || ty < 0 || ty >= kMapH) return;

    // If actively fishing, tapping the pond (or near bobber) reels/cancels immediately!
    if (fish_state_ != FishState::Idle) {
        const auto tk_f = static_cast<TileKind>(tiles_[ty * kMapW + tx].kind);
        if (tk_f == TileKind::Water || (std::abs(tx - fish_tx_) <= 1 && std::abs(ty - fish_ty_) <= 1)) {
            goFishing(fish_tx_, fish_ty_);
            return;
        }
        cancelFishing();
    }

    // 0. Farm east-road TOWN signpost (on north shoulder y=8) or east exit road (x=30..31, y=9) -> walk past the sign into Town!
    if ((tx >= 28 && tx <= 30 && ty == 8) || (tx >= 30 && tx <= 31 && ty == 9)) {
        startWalkToTown();
        return;
    }
    // 0a. NE Mine cave arch (2x at (28, 6)) & road-fork MINE signpost (27, 8) -> walk up & enter playable Mine Floor!
    if ((tx >= 26 && tx <= 30 && ty >= 3 && ty <= 6) || (tx == 27 && ty == 8)) {
        startWalkToMine();
        return;
    }
    // 0a-ii. Coop & Silo landmark at (3..5, 7..8) -> enter Coop interior!
    if (tx >= 3 && tx <= 5 && ty >= 7 && ty <= 8) {
        enterCoop();
        return;
    }
    // 0a-iii. Greenhouse glasshouse landmark at (22..24, 6..7) -> enter year-round Greenhouse!
    if (tx >= 22 && tx <= 24 && ty >= 6 && ty <= 7) {
        enterGreenhouse();
        return;
    }

    // 0b. Wild seasonal forage pickup on grass!
    for (int i = 0; i < 2; ++i) {
        if (!forage_active_[i]) continue;
        if (std::abs(tx - forage_tx_[i]) <= 1 && std::abs(ty - forage_ty_[i]) <= 1) {
            pickupForage(i);
            return;
        }
    }
    // 0c. Farm debris boulders -> require Pickaxe!
    for (int i = 0; i < 3; ++i) {
        if (!rock_active_[i]) continue;
        if (std::abs(tx - rock_tx_[i]) <= 1 && std::abs(ty - rock_ty_[i]) <= 1) {
            if (active_tool_ != ToolKind::Pickaxe) {
                spawnPopup(rock_tx_[i], rock_ty_[i], "USE PICKAXE!", rgb565be(255, 196, 96));
                emitSfx(kSfxError);
                return;
            }
            tool_swing_id_ = 3; tool_swing_timer_ = 0.25f;
            smashRock(i);
            return;
        }
    }

    // 1. Check if user tapped a ground Egg!
    for (int i = 0; i < kChickenCount; ++i) {
        if (!egg_active_[i]) continue;
        const float ex = (egg_tx_[i] + 0.5f) * kTilePx;
        const float ey = (egg_ty_[i] + 0.5f) * kTilePx;
        if (std::fabs(world_x - ex) <= 20.0f && std::fabs(world_y - ey) <= 20.0f) {
            if (std::abs(egg_tx_[i] - player_tx_) + std::abs(egg_ty_[i] - player_ty_) <= 1) {
                pickupEgg(i);
                target_kind_ = PendingTarget::None;
            } else {
                int plen = 0;
                target_tx_ = i;
                target_kind_ = PendingTarget::Egg;
                if (!findPath(player_tx_, player_ty_, egg_tx_[i], egg_ty_[i], plen)) {
                    target_kind_ = PendingTarget::None;
                }
            }
            return;
        }
    }

    // 2. Check if user tapped a Chicken (pet for floating heart love)!
    for (int i = 0; i < kChickenCount; ++i) {
        const float cx = (chickens_[i].x + 0.5f) * kTilePx;
        const float cy = (chickens_[i].y + 0.5f) * kTilePx;
        if (std::fabs(world_x - cx) <= 22.0f && std::fabs(world_y - cy) <= 22.0f) {
            const int ctx = static_cast<int>(std::floor(chickens_[i].x + 0.5f));
            const int cty = static_cast<int>(std::floor(chickens_[i].y + 0.5f));
            if (std::abs(ctx - player_tx_) + std::abs(cty - player_ty_) <= 2) {
                interactChicken(i);
                target_kind_ = PendingTarget::None;
            } else {
                int plen = 0;
                target_tx_ = i;
                target_kind_ = PendingTarget::Chicken;
                if (!findPath(player_tx_, player_ty_, ctx, cty, plen)) {
                    static constexpr int dx4[4] = {0, 0, -1, 1};
                    static constexpr int dy4[4] = {1, -1, 0, 0};
                    bool ok = false;
                    for (int d = 0; d < 4; ++d) {
                        if (isWalkable(ctx + dx4[d], cty + dy4[d]) &&
                            findPath(player_tx_, player_ty_, ctx + dx4[d], cty + dy4[d], plen)) {
                            ok = true;
                            break;
                        }
                    }
                    if (!ok) target_kind_ = PendingTarget::None;
                }
            }
            return;
        }
    }

    // 2b. Check if user tapped the cute Cat or Dog companions (respects pet_choice_)!
    {
        if (pet_choice_ == 0 || pet_choice_ == 2) {
            const float cat_x = (cat_.x + 0.5f) * kTilePx, cat_y = (cat_.y + 0.35f) * kTilePx;
            if (std::fabs(world_x - cat_x) <= 28.0f && std::fabs(world_y - cat_y) <= 28.0f) {
                interactPet(false);
                return;
            }
        }
        if (pet_choice_ == 1 || pet_choice_ == 2) {
            const float dog_x = (dog_.x + 0.5f) * kTilePx, dog_y = (dog_.y + 0.35f) * kTilePx;
            if (std::fabs(world_x - dog_x) <= 28.0f && std::fabs(world_y - dog_y) <= 28.0f) {
                interactPet(true);
                return;
            }
        }
    }
    // 2b-ii. Check Phase 2 Ranch animals (Duck, Rabbit, Sheep, Goat, Pig, Horse)!
    {
        auto hit_ranch = [&](const Chicken& a, float off, float rad) {
            const float ax = (a.x + off) * kTilePx, ay = (a.y + off) * kTilePx;
            return std::fabs(world_x - ax) <= rad && std::fabs(world_y - ay) <= rad;
        };
        if (duck_owned_ && hit_ranch(duck_, 0.5f, 22.0f)) { interactRanchAnimal(0); return; }
        if (rabbit_owned_ && hit_ranch(rabbit_, 0.5f, 22.0f)) { interactRanchAnimal(1); return; }
        if ((pasture_mask_ & 1u) && hit_ranch(sheep_, 1.0f, 32.0f)) { interactRanchAnimal(2); return; }
        if ((pasture_mask_ & 2u) && hit_ranch(goat_, 1.0f, 32.0f)) { interactRanchAnimal(3); return; }
        if ((pasture_mask_ & 4u) && hit_ranch(pig_, 1.0f, 32.0f)) { interactRanchAnimal(4); return; }
        if ((pasture_mask_ & 8u) && hit_ranch(horse_, 1.0f, 34.0f)) { interactRanchAnimal(5); return; }
    }

    // 2c. Check if user tapped the friendly Dairy Cow (pet & milk daily!)
    {
        const float cx = (cow_.x + 1.0f) * kTilePx;
        const float cy = (cow_.y + 1.0f) * kTilePx;
        if (std::fabs(world_x - cx) <= 32.0f && std::fabs(world_y - cy) <= 30.0f) {
            const int ctx = static_cast<int>(std::floor(cow_.x + 1.0f));
            const int cty = static_cast<int>(std::floor(cow_.y + 1.0f));
            if (std::abs(ctx - player_tx_) + std::abs(cty - player_ty_) <= 3) {
                interactCow();
                target_kind_ = PendingTarget::None;
            } else {
                int plen = 0;
                target_kind_ = PendingTarget::Cow;
                if (!findPath(player_tx_, player_ty_, ctx, cty, plen)) {
                    target_kind_ = PendingTarget::None;
                }
            }
            return;
        }
    }

    const int dist = std::abs(tx - player_tx_) + std::abs(ty - player_ty_);
    if (dist <= 1) {
        interactTile(tx, ty);
        target_kind_ = PendingTarget::None;
        return;
    }

    target_tx_ = tx;
    target_ty_ = ty;
    target_kind_ = PendingTarget::Tile;

    int plen = 0;
    if (isWalkable(tx, ty) && findPath(player_tx_, player_ty_, tx, ty, plen)) {
        return;
    }
    static constexpr int dx4[4] = {0, 0, -1, 1};
    static constexpr int dy4[4] = {1, -1, 0, 0};
    int best_d = 9999, bx = -1, by = -1;
    for (int d = 0; d < 4; ++d) {
        const int nx = tx + dx4[d], ny = ty + dy4[d];
        if (!isWalkable(nx, ny)) continue;
        const int dd = std::abs(nx - player_tx_) + std::abs(ny - player_ty_);
        if (dd < best_d) { best_d = dd; bx = nx; by = ny; }
    }
    if (bx >= 0 && findPath(player_tx_, player_ty_, bx, by, plen)) return;
    target_kind_ = PendingTarget::None;
}

void FarmWorld::onCycleSeed()
{
    if (boot_splash_) { dismissBootSplash(); return; }
    selected_crop_ = static_cast<uint8_t>((selected_crop_ + 1) % kCropCount);
    emitSfx(kSfxClick);
    spawnPopupWorld((in_house_ ? rx_ : px_) * kTilePx + 16.0f,
                    (in_house_ ? ry_ : py_) * kTilePx - 12.0f,
                    kCrops[selected_crop_].name, rgb565be(255, 224, 96));
}

void FarmWorld::onSleepAction()
{
    if (boot_splash_) { dismissBootSplash(); return; }
    if (sleep_banner_ > 0.0f) {
        sleep_banner_ = 0.0f;
        emitSfx(kSfxClick);
        return;
    }
    if (nap_banner_ > 0.0f) {
        finishNap();
        emitSfx(kSfxClick);
        return;
    }
    // Walk to porch -> enter house -> walk to bed (nap in real-time sync, overnight sleep in fast mode)!
    startBedSequence(realtime_clock_);
}

void FarmWorld::spawnBurst(int tx, int ty, uint16_t col_be, int count)
{
    const float cx = (tx + 0.5f) * kTilePx;
    const float cy = (ty + 0.5f) * kTilePx;
    int spawned = 0;
    for (int i = 0; i < kMaxParticles && spawned < count; ++i) {
        if (particles_[i].life > 0.0f) continue;
        rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
        const float a = static_cast<float>(rng_ & 255) * (6.28318f / 256.0f);
        const float sp = 28.0f + static_cast<float>((rng_ >> 8) & 31);
        particles_[i] = {cx, cy, std::cos(a) * sp, std::sin(a) * sp - 24.0f, 0.45f, col_be};
        ++spawned;
    }
}

void FarmWorld::spawnPopupWorld(float wx, float wy, const char* txt, uint16_t col_be)
{
    for (int i = 0; i < kMaxPopups; ++i) {
        if (popups_[i].life > 0.0f) continue;
        popups_[i].x = wx;
        popups_[i].y = wy;
        popups_[i].life = 1.2f;
        popups_[i].color_be = col_be;
        std::snprintf(popups_[i].text, sizeof(popups_[i].text), "%s", txt);
        return;
    }
}

void FarmWorld::spawnPopup(int tx, int ty, const char* txt, uint16_t col_be)
{
    spawnPopupWorld((tx + 0.5f) * kTilePx, ty * kTilePx - 12.0f, txt, col_be);
}

void FarmWorld::interactChicken(int idx)
{
    if (idx < 0 || idx >= kChickenCount) return;
    Chicken& c = chickens_[idx];
    const bool first_today = !c.petted;
    c.petted = true;
    c.heart_timer = 1.7f;
    c.wait = std::max(c.wait, 1.4f);
    spawnBurst(static_cast<int>(c.x + 0.5f), static_cast<int>(c.y + 0.5f), rgb565be(255, 112, 146), 7);
    emitSfx(kSfxPet);
    if (first_today) {
        animal_hearts_[idx & 1] = static_cast<uint8_t>(std::min(50, animal_hearts_[idx & 1] + 2));
        save_dirty_ = true;
    }
}

void FarmWorld::interactPet(bool is_dog)
{
    Chicken& p = is_dog ? dog_ : cat_;
    p.heart_timer = 1.6f;
    p.wait = std::max(p.wait, 1.8f);
    spawnBurst(static_cast<int>(p.x + 0.5f), static_cast<int>(p.y + 0.2f), rgb565be(255, 132, 166), 6);
    char msg[16];
    if ((pet_choice_ == 0 && !is_dog) || (pet_choice_ == 1 && is_dog)) {
        std::snprintf(msg, sizeof(msg), "%s!", pet_name_);
    } else {
        std::snprintf(msg, sizeof(msg), "%s", is_dog ? "WOOF!" : "MEOW!");
    }
    spawnPopupWorld((p.x + 0.5f) * kTilePx, p.y * kTilePx - 24.0f, msg, rgb565be(255, 240, 172));
    emitSfx(is_dog ? kSfxWoof : kSfxMeow);
}

void FarmWorld::setRealClock(bool synced, int year, int mon, int mday, float minutes)
{
    time_synced_ = synced;
    if (synced && year >= 2020 && mon >= 1 && mon <= 12 && mday >= 1 && mday <= 31) {
        const uint32_t ymd = static_cast<uint32_t>(year * 10000 + mon * 100 + mday);
        if (real_month_ != mon || real_mday_ != mday) {
            real_month_ = static_cast<uint8_t>(mon);
            real_mday_ = static_cast<uint8_t>(mday);
            hud_cache_day_ = -1;
        }
        if (last_real_ymd_ == 0) {
            last_real_ymd_ = ymd;
            save_dirty_ = true;
        } else if (realtime_clock_ && ymd > last_real_ymd_) {
            // Real-world calendar crossed midnight! Cozy overnight settlement (never penalize real workers!).
            last_real_ymd_ = ymd;
            slept_on_time_ = 1;
            advanceDay();
        }
    }
    if (realtime_clock_ && synced) {
        clock_min_ = std::clamp(minutes, 0.0f, 1439.9f);
    }
}

void FarmWorld::setRealtimeClock(bool on)
{
    realtime_clock_ = on;
    hud_cache_day_ = -1;
    hud_cache_min10_ = -1;
    save_dirty_ = true;
}

void FarmWorld::setSfxMuted(bool muted)
{
    sfx_muted_ = muted;
    save_dirty_ = true;
}

void FarmWorld::interactCow()
{
    if (!cow_.petted) {
        if ((ranch_tools_mask_ & 1u) == 0u) {
            cow_.heart_timer = 1.4f;
            animal_hearts_[2] = static_cast<uint8_t>(std::min(50, animal_hearts_[2] + 2));
            spawnPopup(static_cast<int>(cow_.x + 0.5f), static_cast<int>(cow_.y + 0.5f), "NEED PAIL!", rgb565be(255, 196, 110));
            emitSfx(kSfxPet);
            save_dirty_ = true;
            return;
        }
        cow_.petted = true;
        cow_.heart_timer = 1.9f;
        cow_.wait = std::max(cow_.wait, 1.8f);
        animal_hearts_[2] = static_cast<uint8_t>(std::min(50, animal_hearts_[2] + 2));
        milk_ = static_cast<uint8_t>(std::min(99, milk_ + 1));
        addQualityItem(3, 0, animal_hearts_[2]);
        spawnBurst(static_cast<int>(cow_.x + 1.0f), static_cast<int>(cow_.y + 1.0f), rgb565be(255, 148, 178), 8);
        spawnPopup(static_cast<int>(cow_.x + 0.5f), static_cast<int>(cow_.y + 0.5f), "+1 MILK", rgb565be(255, 248, 224));
        emitSfx(kSfxPet);
        save_dirty_ = true;
    } else {
        cow_.heart_timer = 1.2f;
        emitSfx(kSfxClick);
        spawnPopup(static_cast<int>(cow_.x + 0.5f), static_cast<int>(cow_.y + 0.5f), "MOO!", rgb565be(255, 224, 168));
    }
}

void FarmWorld::cancelFishing()
{
    if (fish_state_ != FishState::Idle) {
        fish_state_ = FishState::Idle;
        fish_timer_ = 0.0f;
        ai_fishing_ = false;
        ai_fish_react_ = 0.0f;
    }
}

void FarmWorld::goFishing(int tx, int ty)
{
    if (fish_state_ == FishState::Idle) {
        if (energy_ < 6) {
            spawnPopup(tx, ty, "TIRED", rgb565be(255, 120, 90));
            emitSfx(kSfxError);
            return;
        }
        fish_state_ = FishState::Casting;
        fish_tx_ = tx;
        fish_ty_ = ty;
        rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
        // Riverland map bites faster!
        const float base_w = (farm_map_ == 1) ? 1.8f : 2.6f;
        fish_timer_ = base_w + static_cast<float>(rng_ % 320u) * 0.01f;
        spawnBurst(tx, ty, rgb565be(160, 226, 255), 5);
        spawnPopup(tx, ty, "CASTING...", rgb565be(196, 238, 255));
        emitSfx(kSfxWater);
        return;
    }
    if (fish_state_ == FishState::Casting) {
        fish_state_ = FishState::Idle;
        fish_timer_ = 0.0f;
        spawnPopup(fish_tx_, fish_ty_, "TOO EARLY", rgb565be(224, 210, 168));
        emitSfx(kSfxClick);
        return;
    }
    if (fish_state_ == FishState::Minigame) {
        fish_bar_vy_ = -1.75f;
        return;
    }
    // FishState::Bite -> Trash check OR enter interactive Stardew green-bar Minigame!
    const int rtx = fish_tx_, rty = fish_ty_;
    energy_ = std::max(0, energy_ - 6);
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    const uint32_t outcome_roll = rng_ % 100u;
    const uint32_t trash_pct = static_cast<uint32_t>(std::clamp<int>((farm_map_ == 1 ? 22 : 35) - daily_luck_ * 8, 12, 46));
    if (outcome_roll < trash_pct) {
        const bool was_ai = ai_fishing_;
        fish_state_ = FishState::Idle; fish_timer_ = 0.0f; ai_fishing_ = false;
        ++trash_;
        char tmsg[16]; std::snprintf(tmsg, sizeof(tmsg), "TRASH:%s", kTrashNames[(rng_ >> 8) & 3u]);
        if (was_ai) {
            std::snprintf(ai_fish_report_, sizeof(ai_fish_report_), "TRASH:%s", kTrashNames[(rng_ >> 8) & 3u]);
            ai_fish_report_ready_ = true;
        }
        spawnBurst(rtx, rty, rgb565be(162, 174, 186), 6);
        spawnPopup(rtx, rty, tmsg, rgb565be(204, 212, 222));
        emitSfx(kSfxError); save_dirty_ = true; return;
    }
    // Pick fish species & start live catch bar!
    const uint32_t roll = (rng_ >> 4) & 15u;
    const bool winter = (currentSeason() == 3);
    int fk = 0;
    if (roll == 0 || (winter && roll == 1)) fk = 3;
    else if (roll <= (winter ? 5u : 3u)) fk = 2;
    else if (roll <= (winter ? 10u : 8u)) fk = 1;
    fish_pending_kind_ = static_cast<uint8_t>(fk);
    fish_state_ = FishState::Minigame;
    fish_bar_y_ = 0.55f; fish_bar_vy_ = 0.0f;
    fish_tgt_y_ = 0.50f; fish_tgt_vy_ = 0.0f;
    fish_prog_ = 0.32f; fish_good_sec_ = 0.0f; fish_tot_sec_ = 0.0f;
    spawnPopup(rtx, rty, "HOLD BAR!", rgb565be(164, 255, 168));
    emitSfx(kSfxEgg);
}

void FarmWorld::upgradeFarm()
{
    if (sprinkler_lv_ == 0) {
        if (gold_ < kSprinklerCost) {
            spawnPopup(15, 11, "NEED 200G", rgb565be(255, 120, 110));
            emitSfx(kSfxError);
            return;
        }
        gold_ -= kSprinklerCost;
        sprinkler_lv_ = 1;
        spawnBurst(kSprinklerTx, kSprinklerTy, rgb565be(96, 220, 255), 12);
        spawnPopup(kSprinklerTx, kSprinklerTy, "SPRINKLER!", rgb565be(110, 232, 255));
        emitSfx(kSfxCoin);
        save_dirty_ = true;
        return;
    }
    if (upgrade_days_ > 0) {
        char m[16]; std::snprintf(m, sizeof(m), "FORGE %ud", static_cast<unsigned>(upgrade_days_));
        spawnPopup(15, 11, m, rgb565be(255, 210, 128));
        emitSfx(kSfxClick);
        return;
    }
    if (can_lv_ >= 3) {
        spawnPopup(15, 11, "MAX CAN!", rgb565be(255, 224, 96));
        emitSfx(kSfxClick);
        return;
    }
    const uint16_t cost = kCanCosts[can_lv_];
    if (gold_ < cost) {
        char msg[16];
        std::snprintf(msg, sizeof(msg), "NEED %uG", static_cast<unsigned>(cost));
        spawnPopup(15, 11, msg, rgb565be(255, 120, 110));
        emitSfx(kSfxError);
        return;
    }
    gold_ -= cost;
    upgrade_tool_ = static_cast<uint8_t>(can_lv_ + 1);
    upgrade_days_ = 2; // Authentic Clint 2-day blacksmith forge wait!
    spawnBurst(15, 11, rgb565be(255, 198, 72), 10);
    spawnPopup(15, 11, "READY IN 2D", rgb565be(255, 224, 96));
    emitSfx(kSfxCoin);
    save_dirty_ = true;
}

void FarmWorld::spawnEggNear(int idx, bool allow_gold)
{
    if (idx < 0 || idx >= kChickenCount || egg_active_[idx]) return;
    const Chicken& c = chickens_[idx];
    const int bx = static_cast<int>(std::floor(c.x + 0.5f));
    const int by = static_cast<int>(std::floor(c.y + 0.5f));
    static constexpr int off_x[5] = {0, 1, -1, 0, 0};
    static constexpr int off_y[5] = {0, 0, 0, 1, -1};
    for (int k = 0; k < 5; ++k) {
        const int ex = bx + off_x[k], ey = by + off_y[k];
        if (tile_ok_for_chicken(tiles_, ex, ey)) {
            egg_active_[idx] = 1;
            rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
            // Authentic rare Golden Egg: 1% normally, 5% at 5 hearts, 25% after Perfection (all bundles+GH)!
            const uint32_t g_thr = (greenhouse_ && bundle_mask_ == 0x0Fu) ? 25u : (animal_hearts_[idx & 1] >= 50 ? 5u : 1u);
            egg_golden_[idx] = (allow_gold && (rng_ % 100u) < g_thr) ? 1 : 0;
            egg_tx_[idx] = static_cast<uint8_t>(ex);
            egg_ty_[idx] = static_cast<uint8_t>(ey);
            return;
        }
    }
}

void FarmWorld::pickupEgg(int idx)
{
    if (idx < 0 || idx >= kChickenCount || !egg_active_[idx]) return;
    const int ex = egg_tx_[idx], ey = egg_ty_[idx];
    const bool gold = (egg_golden_[idx] != 0);
    egg_active_[idx] = 0;
    egg_golden_[idx] = 0;
    if (gold) {
        golden_eggs_ = static_cast<uint8_t>(std::min(99, golden_eggs_ + 1));
        addQualityItem(2, 0, animal_hearts_[idx & 1]);
        spawnBurst(ex, ey, rgb565be(255, 224, 64), 10);
        spawnPopup(ex, ey, "GOLD EGG!", rgb565be(255, 232, 72));
    } else {
        const uint8_t br = chicken_breed_[idx] & 3u;
        eggs_by_breed_[br] = static_cast<uint8_t>(std::min(255, eggs_by_breed_[br] + 1));
        syncBagTotals();
        addQualityItem(2, 0, animal_hearts_[idx & 1]);
        spawnBurst(ex, ey, rgb565be(255, 240, 168), 8);
        spawnPopup(ex, ey, "+1 EGG", rgb565be(255, 244, 180));
    }
    emitSfx(kSfxEgg);
    save_dirty_ = true;
}

void FarmWorld::interactTile(int tx, int ty)
{
    FarmTile& t = tiles_[ty * kMapW + tx];
    const auto k = static_cast<TileKind>(t.kind);

    if (tx > player_tx_) dir_ = 2;
    else if (tx < player_tx_) dir_ = 3;
    else if (ty < player_ty_) dir_ = 1;
    else if (ty > player_ty_) dir_ = 0;

    if (tx >= 27 && tx <= 29 && ty >= 4 && ty <= 6) {
        enterMine();
        return;
    }
    if (tx >= 3 && tx <= 5 && ty >= 7 && ty <= 8) {
        enterCoop();
        return;
    }
    if (tx >= 22 && tx <= 24 && ty >= 6 && ty <= 7) {
        enterGreenhouse();
        return;
    }
    if (k == TileKind::Door || k == TileKind::Window) {
        enterHouse();
        return;
    }
    if (k == TileKind::Wall) {
        if (clock_min_ >= static_cast<float>(townCurfewMin())) slept_on_time_ = 0;
        advanceDay();
        return;
    }
    if (k == TileKind::Tree || k == TileKind::Stump) {
        if (active_tool_ != ToolKind::Axe) {
            spawnPopup(tx, ty, "USE AXE!", rgb565be(255, 196, 96));
            emitSfx(kSfxError);
            return;
        }
        tool_swing_id_ = 0; tool_swing_timer_ = 0.25f;
        chopTree(tx, ty);
        return;
    }
    if (k == TileKind::Weed || k == TileKind::TallGrass) {
        if (active_tool_ != ToolKind::Scythe) {
            spawnPopup(tx, ty, "USE SCYTHE!", rgb565be(255, 196, 96));
            emitSfx(kSfxError);
            return;
        }
        tool_swing_id_ = 4; tool_swing_timer_ = 0.25f;
        const uint8_t restore = (t.stage & 1u) ? static_cast<uint8_t>(TileKind::Soil) : static_cast<uint8_t>(TileKind::GrassA);
        t.kind = restore; t.tilled = 0; t.crop = 0xFF; t.stage = 0; t.growth_days = 0;
        if (k == TileKind::TallGrass) {
            hay_ = static_cast<uint8_t>(std::min(99, hay_ + 1));
            spawnBurst(tx, ty, rgb565be(128, 214, 72), 6);
            spawnPopup(tx, ty, "+1 HAY", rgb565be(255, 232, 112));
        } else {
            rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
            if ((rng_ & 3u) == 0u) {
                seeds_[0] = static_cast<uint8_t>(std::min(99, seeds_[0] + 1));
                spawnPopup(tx, ty, "+1 SEED!", rgb565be(164, 252, 168));
            } else {
                wood_ = static_cast<uint8_t>(std::min(99, wood_ + 1));
                spawnPopup(tx, ty, "+1 FIBER", rgb565be(148, 232, 118));
            }
            spawnBurst(tx, ty, rgb565be(86, 186, 62), 6);
        }
        emitSfx(kSfxHoe);
        save_dirty_ = true;
        return;
    }
    if (k == TileKind::Twig) {
        if (active_tool_ != ToolKind::Axe) {
            spawnPopup(tx, ty, "USE AXE!", rgb565be(255, 196, 96));
            emitSfx(kSfxError);
            return;
        }
        if (energy_ < 2) { spawnPopup(tx, ty, "TIRED", rgb565be(255, 120, 90)); emitSfx(kSfxError); return; }
        tool_swing_id_ = 0; tool_swing_timer_ = 0.25f;
        energy_ -= 2;
        const uint8_t restore = (t.stage & 1u) ? static_cast<uint8_t>(TileKind::Soil) : static_cast<uint8_t>(TileKind::GrassA);
        t.kind = restore; t.tilled = 0; t.crop = 0xFF; t.stage = 0; t.growth_days = 0;
        wood_ = static_cast<uint8_t>(std::min(99, wood_ + 1));
        skill_xp_[2] = static_cast<uint16_t>(std::min(999, skill_xp_[2] + 1));
        spawnBurst(tx, ty, rgb565be(168, 108, 48), 6);
        spawnPopup(tx, ty, "+1 WOOD", rgb565be(238, 186, 112));
        emitSfx(kSfxHoe);
        save_dirty_ = true;
        return;
    }
    if (k == TileKind::Stone) {
        if (active_tool_ != ToolKind::Pickaxe) {
            spawnPopup(tx, ty, "USE PICKAXE!", rgb565be(255, 196, 96));
            emitSfx(kSfxError);
            return;
        }
        if (energy_ < 2) { spawnPopup(tx, ty, "TIRED", rgb565be(255, 120, 90)); emitSfx(kSfxError); return; }
        tool_swing_id_ = 3; tool_swing_timer_ = 0.25f;
        energy_ -= 2;
        const uint8_t restore = (t.stage & 1u) ? static_cast<uint8_t>(TileKind::Soil) : static_cast<uint8_t>(TileKind::GrassA);
        t.kind = restore; t.tilled = 0; t.crop = 0xFF; t.stage = 0; t.growth_days = 0;
        stone_ = static_cast<uint8_t>(std::min(99, stone_ + 1));
        skill_xp_[3] = static_cast<uint16_t>(std::min(999, skill_xp_[3] + 1));
        rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
        if ((rng_ % 5u) == 0u) {
            ore_copper_ = static_cast<uint8_t>(std::min(99, ore_copper_ + 1));
            spawnPopup(tx, ty, "+STN +CU", rgb565be(242, 168, 92));
        } else {
            spawnPopup(tx, ty, "+1 STONE", rgb565be(210, 220, 232));
        }
        spawnBurst(tx, ty, rgb565be(158, 162, 174), 6);
        emitSfx(kSfxHoe);
        save_dirty_ = true;
        return;
    }
    if (k == TileKind::Scarecrow) {
        upgradeFarm();
        return;
    }
    if (k == TileKind::Water) {
        if (active_tool_ == ToolKind::WaterCan && water_ < maxWaterCap()) {
            tool_swing_id_ = 2; tool_swing_timer_ = 0.25f;
            water_ = maxWaterCap();
            spawnBurst(tx, ty, rgb565be(110, 210, 255), 8);
            spawnPopup(tx, ty, "FULL CAN", rgb565be(110, 220, 255));
            emitSfx(kSfxWater);
            save_dirty_ = true;
        } else {
            goFishing(tx, ty);
        }
        return;
    }
    if (k == TileKind::ShipBin) {
        sellGoods(true, tx, ty);
        return;
    }
    if (k == TileKind::SeedCrate) {
        const auto& cs = kCrops[selected_crop_];
        if (gold_ >= cs.seed_cost) {
            gold_ -= cs.seed_cost;
            seeds_[selected_crop_] = static_cast<uint8_t>(std::min(99, seeds_[selected_crop_] + 4));
            char msg[12];
            std::snprintf(msg, sizeof(msg), "+4 %s", cs.name);
            spawnPopup(tx, ty, msg, rgb565be(110, 255, 130));
            emitSfx(kSfxCoin);
            save_dirty_ = true;
        } else {
            spawnPopup(tx, ty, "NO GOLD", rgb565be(255, 110, 110));
            emitSfx(kSfxError);
        }
        return;
    }
    if (k != TileKind::Soil) return;

    if (t.crop != 0xFF && t.stage >= 3) {
        const int ci = std::min<int>(kCropCount - 1, t.crop);
        harvested_[ci] = static_cast<uint8_t>(std::min(99, harvested_[ci] + 1));
        addQualityItem(0, 0, tileFert(t) == 1 ? 25 : 0);
        skill_xp_[0] = static_cast<uint16_t>(std::min(999, skill_xp_[0] + 1));
        spawnBurst(tx, ty, rgb565be(255, 220, 72), 9);
        spawnPopup(tx, ty, "+1 CROP", rgb565be(255, 232, 92));
        emitSfx(kSfxHarvest);
        t.crop = 0xFF; t.stage = 0; t.growth_days = 0;
        save_dirty_ = true;
        return;
    }
    if (tileWet(t) == 0) {
        if (active_tool_ != ToolKind::Hoe) {
            spawnPopup(tx, ty, "USE HOE!", rgb565be(255, 196, 96));
            emitSfx(kSfxError);
            return;
        }
        if (energy_ < 3) { spawnPopup(tx, ty, "TIRED", rgb565be(255, 120, 90)); emitSfx(kSfxError); return; }
        tool_swing_id_ = 1; tool_swing_timer_ = 0.25f;
        energy_ -= 3;
        setTileWet(t, raining_ ? 2 : 1);
        spawnBurst(tx, ty, rgb565be(186, 128, 72), 6);
        emitSfx(kSfxHoe);
        save_dirty_ = true;
        return;
    }
    if (t.crop == 0xFF && active_tool_ == ToolKind::Seed) {
        if (seeds_[selected_crop_] > 0) {
            --seeds_[selected_crop_];
            t.crop = selected_crop_;
            t.stage = 0;
            t.growth_days = 0;
            if (fert_type_ > 0 && fert_stock_[fert_type_ - 1] > 0) {
                setTileFert(t, fert_type_);
                --fert_stock_[fert_type_ - 1];
            }
            spawnBurst(tx, ty, rgb565be(228, 210, 132), 5);
            emitSfx(kSfxPlant);
            save_dirty_ = true;
        } else {
            spawnPopup(tx, ty, "NO SEEDS!", rgb565be(255, 130, 110));
            emitSfx(kSfxError);
        }
        return;
    }
    if (tileWet(t) == 1) {
        if (active_tool_ != ToolKind::WaterCan) {
            spawnPopup(tx, ty, t.crop == 0xFF ? "SEED / CAN" : "USE CAN!", rgb565be(255, 196, 96));
            emitSfx(kSfxError);
            return;
        }
        const int ecost = 2;
        if (water_ <= 0) { spawnPopup(tx, ty, "NO WATER", rgb565be(110, 200, 255)); emitSfx(kSfxError); return; }
        if (energy_ < ecost) { spawnPopup(tx, ty, "TIRED", rgb565be(255, 120, 90)); emitSfx(kSfxError); return; }
        tool_swing_id_ = 2; tool_swing_timer_ = 0.25f;
        --water_;
        energy_ -= ecost;
        setTileWet(t, 2);
        spawnBurst(tx, ty, rgb565be(96, 198, 255), 7);
        emitSfx(kSfxWater);
        save_dirty_ = true;
        return;
    }
    if (t.crop == 0xFF) {
        spawnPopup(tx, ty, "USE SEEDS!", rgb565be(255, 196, 96));
        emitSfx(kSfxError);
    }
}

void FarmWorld::advanceDay()
{
    const uint8_t prev_season = currentSeason();
    const bool fainted_outdoors = (!slept_on_time_ && !in_house_);
    ++day_;
    const uint8_t new_season = currentSeason();

    // 1. Overnight Shipping Bin settlement (Wiki: paid when waking up!)
    const uint32_t settled = shipped_pending_;
    gold_ += settled;
    shipped_total_ += settled;
    shipped_pending_ = 0;
    last_ship_batch_ = 0;
    earned_today_ = settled;

    // 2. 2:00 AM Faint Penalty (Wiki: outdoors past curfew -> 10% gold up to 1000G, 50% energy!)
    if (fainted_outdoors) {
        last_faint_fine_ = static_cast<uint16_t>(std::min<uint32_t>(1000u, gold_ / 10u));
        gold_ -= last_faint_fine_;
        energy_ = max_energy_ / 2;
    } else {
        last_faint_fine_ = 0;
        energy_ = slept_on_time_ ? max_energy_ : (took_midday_nap_ ? (max_energy_ * 85 / 100) : (max_energy_ * 70 / 100));
    }
    hp_ = max_hp_;
    // Weekly Monday reset of NPC 2-gift/week limit!
    if ((day_ - 1) % 7 == 0) std::memset(npc_gifts_week_, 0, sizeof(npc_gifts_week_));
    // Clint 2-day tool upgrade completion!
    if (upgrade_days_ > 0) {
        --upgrade_days_;
        if (upgrade_days_ == 0 && upgrade_tool_ > can_lv_) {
            can_lv_ = std::min<uint8_t>(3, upgrade_tool_);
            upgrade_tool_ = 0;
            water_ = maxWaterCap();
            spawnPopup(player_tx_, player_ty_, "CAN READY!", rgb565be(255, 228, 96));
        }
    }
    took_midday_nap_ = 0;
    slept_on_time_ = 1;
    town_quest_done_ = 0;
    quest_fish_start_ = static_cast<uint8_t>(fish_caught_ & 0xFFu);
    fish_state_ = FishState::Idle;
    fish_timer_ = 0.0f;
    ai_fishing_ = false;
    ai_fish_react_ = 0.0f;
    ai_fish_report_ready_ = false;
    ai_fish_report_[0] = '\0';
    rest_timer_ = 0.0f;
    clock_min_ = 360.0f;
    if (!weather_valid_) {
        rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
        raining_ = (rng_ & 3u) == 0u;
    }

    int grown = 0;
    int withered = 0;
    int planted_cnt = 0;
    int unprotected_idx = -1;
    const uint8_t new_season_bit = static_cast<uint8_t>(1u << new_season);
    const bool season_changed = (!realtime_clock_ && !greenhouse_ && new_season != prev_season);
    for (int i = 0; i < kMapW * kMapH; ++i) {
        FarmTile& t = tiles_[i];
        // Stumps regrow into full Trees after 4 mornings!
        if (t.kind == static_cast<uint8_t>(TileKind::Stump)) {
            ++t.growth_days;
            if (t.growth_days >= 4) {
                t.kind = static_cast<uint8_t>(TileKind::Tree);
                t.growth_days = 0;
            }
            continue;
        }
        if (t.kind != static_cast<uint8_t>(TileKind::Soil)) continue;
        // 3. Season rollover crop withering (skipped if Greenhouse repaired!)
        if (season_changed && t.crop != 0xFF) {
            const auto& cs = kCrops[std::min<int>(kCropCount - 1, t.crop)];
            if (!(cs.season_mask & new_season_bit)) {
                t.crop = 0xFF; t.stage = 0; t.growth_days = 0;
                setTileWet(t, raining_ ? 2 : 1);
                ++withered;
                continue;
            }
        }
        const uint8_t wet = tileWet(t);
        const uint8_t fert = tileFert(t);
        if (t.crop != 0xFF && wet == 2 && t.stage < 3) {
            t.growth_days = static_cast<uint8_t>(t.growth_days + ((fert == 2 && (day_ & 1)) ? 2 : 1)); // Speed-Gro!
            const auto& cs = kCrops[std::min<int>(kCropCount - 1, t.crop)];
            if (t.growth_days >= cs.days_to_grow) t.stage = 3;
            else t.stage = static_cast<uint8_t>(std::min<int>(2, (t.growth_days * 3) / cs.days_to_grow));
            ++grown;
        }
        if (t.crop != 0xFF) {
            ++planted_cnt;
            const int tx = i % kMapW, ty = i / kMapW;
            if (unprotected_idx < 0 && std::abs(tx - 15) + std::abs(ty - 11) > 8) {
                unprotected_idx = i;
            }
        }
        if (wet > 0) setTileWet(t, (raining_ || fert == 3) ? 2 : 1); // Retaining soil stays wet!
    }
    // Greenhouse 8x6 year-round crops grow every morning!
    if (greenhouse_) {
        for (int i = 0; i < kGhW * kGhH; ++i) {
            GhTile& gt = gh_tiles_[i];
            if (gt.crop != 0xFF && gt.stage < 3) {
                gt.growth = static_cast<uint8_t>(gt.growth + ((gt.fert == 2 && (day_ & 1)) ? 2 : 1));
                const auto& cs = kCrops[std::min<int>(kCropCount - 1, gt.crop)];
                if (gt.growth >= cs.days_to_grow) gt.stage = 3;
                else gt.stage = static_cast<uint8_t>(std::min<int>(2, (gt.growth * 3) / cs.days_to_grow));
                ++grown;
            }
        }
    }
    withered_last_ = static_cast<uint8_t>(std::min(255, withered));
    // 4. Crow check: >15 crops & outside Scarecrow (15,11) radius 8 -> 1 crop eaten overnight!
    crow_ate_last_ = 0;
    if (planted_cnt > 15 && unprotected_idx >= 0) {
        rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
        if ((rng_ & 1u) == 0u) {
            FarmTile& ct = tiles_[unprotected_idx];
            ct.crop = 0xFF; ct.stage = 0; ct.growth_days = 0;
            crow_ate_last_ = 1;
        }
    }
    // Quality Sprinkler auto-waters all 8 surrounding soil tiles every morning!
    if (sprinkler_lv_ > 0) {
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (dx == 0 && dy == 0) continue;
                FarmTile& st = tiles_[(kSprinklerTy + dy) * kMapW + (kSprinklerTx + dx)];
                if (st.kind == static_cast<uint8_t>(TileKind::Soil) && tileWet(st) > 0) {
                    setTileWet(st, 2);
                }
            }
        }
        spawnBurst(kSprinklerTx, kSprinklerTy, rgb565be(96, 210, 255), 8);
    }
    // Morning Animal Feeding (sunny non-winter outdoor graze OR indoor Hay trough!) + Mood Hearts!
    const bool can_graze = (!raining_ && new_season != 3);
    for (int i = 0; i < kChickenCount; ++i) {
        bool fed = ((animal_fed_mask_ & (1u << i)) != 0) || can_graze;
        if (!fed && coop_trough_ > 0) { --coop_trough_; fed = true; }
        if (fed) animal_hearts_[i] = static_cast<uint8_t>(std::min(50, animal_hearts_[i] + 2));
        else animal_hearts_[i] = static_cast<uint8_t>(animal_hearts_[i] >= 2 ? animal_hearts_[i] - 2 : 0);
        rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
        if (fed && (chickens_[i].petted || (rng_ & 1u) == 0u)) {
            spawnEggNear(i, chickens_[i].petted);
        }
        chickens_[i].petted = false;
    }
    animal_fed_mask_ = 0;
    cow_.petted = false;
    extra_petted_ = 0;
    npc_gifted_mask_ = 0;
    tv_checked_ = 0;
    spawnForage();
    spawnRocks();
    // Passive morning Crab Pot harvest!
    if (machines_mask_ & 16u) {
        rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
        if (rng_ & 1u) { ++fish_caught_; gold_ += 45; }
        else ++trash_;
    }
    last_grown_ = grown;
    nap_banner_ = 0.0f;
    exit_after_nap_ = false;
    sleep_banner_ = 3.2f;
    hud_cache_day_ = -1; // force refresh of morning Ship/Fine/Wither summary line!
    emitSfx(kSfxSleep);
    save_dirty_ = true;
    updateHudCache();
}

bool FarmWorld::consumeSaveDirty()
{
    const bool d = save_dirty_;
    save_dirty_ = false;
    return d;
}

void FarmWorld::setAiBadge(uint8_t status, bool enabled)
{
    ai_status_ = status;
    ai_enabled_ = enabled;
}

void FarmWorld::setAiReason(const char* reason, float hold_sec)
{
    if (!reason || !reason[0]) return;
    size_t j = 0;
    for (const char* p = reason; *p && j + 1 < sizeof(ai_reason_); ++p) {
        const unsigned char ch = static_cast<unsigned char>(*p);
        if (ch >= 32 && ch <= 126) ai_reason_[j++] = static_cast<char>(ch);
    }
    ai_reason_[j] = '\0';
    ai_reason_w_ = hud::measureStardewText(ai_reason_, 1);
    ai_reason_timer_ = hold_sec;
}

bool FarmWorld::consumeAiToggleRequest()
{
    const bool r = ai_toggle_req_;
    ai_toggle_req_ = false;
    return r;
}

bool FarmWorld::consumeAiResetRequest()
{
    const bool r = ai_reset_req_;
    ai_reset_req_ = false;
    return r;
}

void FarmWorld::exportAiStateJson(char* buf, size_t len) const
{
    if (!buf || len == 0) return;
    int off = 0;
    auto app = [&](const char* fmt, auto... args) {
        if (static_cast<size_t>(off) < len) {
            const int n = std::snprintf(buf + off, len - static_cast<size_t>(off), fmt, args...);
            if (n > 0) off += n;
        }
    };
    auto app_str = [&](const char* s) {
        if (static_cast<size_t>(off) < len) {
            const int n = std::snprintf(buf + off, len - static_cast<size_t>(off), "%s", s);
            if (n > 0) off += n;
        }
    };
    const int hh = (static_cast<int>(clock_min_) / 60) % 24;
    const int mm = (static_cast<int>(clock_min_) % 60) / 10 * 10;
    int next_egg = -1, next_pet = -1;
    for (int i = 0; i < kChickenCount; ++i) {
        if (next_egg < 0 && egg_active_[i]) next_egg = i;
        if (next_pet < 0 && !chickens_[i].petted) next_pet = i;
    }
    int raw_cnt = 0, empty_cnt = 0, dry_cnt = 0, ripe_cnt = 0, planted_cnt = 0;
    for (int i = 0; i < kMapW * kMapH; ++i) {
        const FarmTile& t = tiles_[i];
        if (t.kind != static_cast<uint8_t>(TileKind::Soil)) continue;
        if (tileWet(t) == 0) ++raw_cnt;
        else {
            if (t.crop == 0xFF) ++empty_cnt;
            else {
                ++planted_cnt;
                if (t.stage >= 3) ++ripe_cnt;
            }
            if (tileWet(t) == 1) ++dry_cnt;
        }
    }
    char rdate[16] = "";
    if (realtime_clock_ && time_synced_ && real_month_ >= 1 && real_month_ <= 12) {
        std::snprintf(rdate, sizeof(rdate), "%s %u", kMonthShort[real_month_ - 1], static_cast<unsigned>(real_mday_));
    }
    // Static/slow-changing fields FIRST, fast-changing fields LAST (better LLM prefix caching!).
    app("{\"season\":\"%s\",\"real_date\":\"%s\",\"realtime\":%d,\"city\":\"%s\",\"temp_c\":%.1f,\"sunrise\":\"%02d:%02d\",\"sunset\":\"%02d:%02d\","
        "\"day\":%u,\"max_e\":%d,\"max_w\":%d,\"can_lv\":%u,\"sprinkler\":%u,\"rain\":%d,"
        "\"sel\":%u,\"seeds\":[%u,%u,%u,%u,%u],\"raw_cnt\":%d,\"planted_cnt\":%d,\"empty_cnt\":%d,\"dry_cnt\":%d,\"ripe_cnt\":%d,"
        "\"cow_milk\":%d,\"milk\":%u,\"eggs\":%u,\"gold_eggs\":%u,\"fish\":%u,\"basket\":[%u,%u,%u,%u,%u],"
        "\"midday_nap\":%d,\"curfew\":\"%02d:%02d\",\"quest_done\":%d,"
        "\"snacks\":%u,\"meals\":%u,\"tea\":%u,\"drinks\":%u,\"fishing\":%u,"
        "\"trash\":%u,\"forage\":%u,\"f_cnt\":%d,\"mine\":%u,\"bnd\":%u,\"sk\":[%d,%d,%d,%d,%d],\"hrt\":[%u,%u,%u,%u],"
        "\"wood\":%u,\"stone\":%u,\"coal\":%u,\"ore\":[%u,%u,%u],\"bar\":[%u,%u,%u],\"art\":[%u,%u,%u],\"mac\":%u,\"m_rdy\":%u,\"tv\":%u,\"luck\":%d,\"gh\":%u,\"r_cnt\":%d,"
        "\"map\":\"32x24\",\"fmap\":%u,\"hay\":%u,\"trough\":%u,\"hp\":%d,\"fbag\":[%u,%u,%u,%u],\"up_d\":%u,\"r_tl\":%u,\"owl_m\":%d,"
        "\"ship_q\":%lu,\"ship_tot\":%lu,\"faint\":%u,\"wither\":%u,\"crow\":%u,\"pierre_closed\":%d,"
        "\"walking\":%d,\"napping\":%d,\"in_house\":%d,\"in_town\":%d,\"in_coop\":%d,\"in_mine\":%d,\"in_gh\":%d,\"px\":%d,\"py\":%d,\"next_egg\":%d,\"next_pet\":%d,"
        "\"energy\":%d,\"water\":%d,\"gold\":%lu,\"time\":\"%02d:%02d\"",
        kSeasonNames[currentSeason()], rdate, realtime_clock_ ? 1 : 0,
        kCityNames[city_idx_ % kCityCount], static_cast<double>(weather_temp_c_),
        sunrise_min_ / 60, sunrise_min_ % 60, sunset_min_ / 60, sunset_min_ % 60,
        static_cast<unsigned>(day_),
        max_energy_, maxWaterCap(), static_cast<unsigned>(can_lv_), static_cast<unsigned>(sprinkler_lv_), raining_ ? 1 : 0,
        static_cast<unsigned>(selected_crop_),
        static_cast<unsigned>(seeds_[0]), static_cast<unsigned>(seeds_[1]),
        static_cast<unsigned>(seeds_[2]), static_cast<unsigned>(seeds_[3]),
        static_cast<unsigned>(seeds_[4]),
        raw_cnt, planted_cnt, empty_cnt, dry_cnt, ripe_cnt,
        cow_.petted ? 0 : 1, static_cast<unsigned>(milk_), static_cast<unsigned>(eggs_),
        static_cast<unsigned>(golden_eggs_), static_cast<unsigned>(fish_caught_),
        static_cast<unsigned>(harvested_[0]), static_cast<unsigned>(harvested_[1]),
        static_cast<unsigned>(harvested_[2]), static_cast<unsigned>(harvested_[3]),
        static_cast<unsigned>(harvested_[4]),
        took_midday_nap_ ? 1 : 0, townCurfewMin() / 60, townCurfewMin() % 60, town_quest_done_ ? 1 : 0,
        static_cast<unsigned>(snacks_), static_cast<unsigned>(meals_),
        static_cast<unsigned>(tea_), static_cast<unsigned>(drinks_),
        static_cast<unsigned>(fish_state_),
        static_cast<unsigned>(trash_), static_cast<unsigned>(forage_bag_),
        (forage_active_[0] ? 1 : 0) + (forage_active_[1] ? 1 : 0),
        static_cast<unsigned>(mine_floor_), static_cast<unsigned>(bundle_mask_),
        skillLevel(0), skillLevel(1), skillLevel(2), skillLevel(3), skillLevel(4),
        static_cast<unsigned>(npc_hearts_[0]), static_cast<unsigned>(npc_hearts_[1]),
        static_cast<unsigned>(npc_hearts_[2]), static_cast<unsigned>(npc_hearts_[3]),
        static_cast<unsigned>(wood_), static_cast<unsigned>(stone_), static_cast<unsigned>(coal_),
        static_cast<unsigned>(ore_copper_), static_cast<unsigned>(ore_iron_), static_cast<unsigned>(ore_gold_),
        static_cast<unsigned>(bars_v14_[0]), static_cast<unsigned>(bars_v14_[1]), static_cast<unsigned>(bars_v14_[2]),
        static_cast<unsigned>(artisan_v14_[0]), static_cast<unsigned>(artisan_v14_[1]), static_cast<unsigned>(artisan_v14_[2]),
        static_cast<unsigned>(machines_mask_), static_cast<unsigned>(machine_ready_mask_),
        static_cast<unsigned>(tv_checked_), static_cast<int>(daily_luck_), static_cast<unsigned>(greenhouse_),
        (rock_active_[0] ? 1 : 0) + (rock_active_[1] ? 1 : 0) + (rock_active_[2] ? 1 : 0),
        static_cast<unsigned>(farm_map_), static_cast<unsigned>(hay_), static_cast<unsigned>(coop_trough_), hp_,
        static_cast<unsigned>(fish_bag_[0]), static_cast<unsigned>(fish_bag_[1]),
        static_cast<unsigned>(fish_bag_[2]), static_cast<unsigned>(fish_bag_[3]),
        static_cast<unsigned>(upgrade_days_), static_cast<unsigned>(ranch_tools_mask_),
        static_cast<int>((night_owl_sec_ + 59.0f) / 60.0f),
        static_cast<unsigned long>(shipped_pending_), static_cast<unsigned long>(shipped_total_),
        static_cast<unsigned>(last_faint_fine_), static_cast<unsigned>(withered_last_),
        static_cast<unsigned>(crow_ate_last_), isPierreClosedNow() ? 1 : 0,
        ((path_head_ < path_len_) || town_walking_ || (fade_phase_ != FadePhase::None) || (in_mine_ && mine_goal_ != MineGoal::None)) ? 1 : 0, (nap_banner_ > 0.0f) ? 1 : 0,
        in_house_ ? 1 : 0, in_town_ ? 1 : 0, in_coop_ ? 1 : 0, in_mine_ ? 1 : 0, in_greenhouse_ ? 1 : 0,
        in_town_ ? static_cast<int>(town_x_) : (in_house_ ? room_tx_ : player_tx_),
        in_town_ ? static_cast<int>(town_y_) : (in_house_ ? room_ty_ : player_ty_),
        next_egg, next_pet,
        energy_, water_, static_cast<unsigned long>(gold_), hh, mm);

    auto dump_tiles = [&](const char* key, auto pred) {
        app(",\"%s\":[", key);
        int cnt = 0;
        for (int y = 0; y < kMapH && cnt < 8; ++y) {
            for (int x = 0; x < kMapW && cnt < 8; ++x) {
                if (pred(tiles_[y * kMapW + x])) {
                    app("%s[%d,%d]", cnt ? "," : "", x, y);
                    ++cnt;
                }
            }
        }
        app_str("]");
    };
    dump_tiles("ripe", [](const FarmTile& t) { return t.kind == static_cast<uint8_t>(TileKind::Soil) && t.crop != 0xFF && t.stage >= 3; });
    dump_tiles("dry", [](const FarmTile& t) { return t.kind == static_cast<uint8_t>(TileKind::Soil) && tileWet(t) == 1; });
    dump_tiles("empty_tilled", [](const FarmTile& t) { return t.kind == static_cast<uint8_t>(TileKind::Soil) && tileWet(t) > 0 && t.crop == 0xFF; });
    dump_tiles("raw", [](const FarmTile& t) { return t.kind == static_cast<uint8_t>(TileKind::Soil) && tileWet(t) == 0; });

    app_str(",\"egg_pos\":[");
    int ec = 0;
    for (int i = 0; i < kChickenCount; ++i) {
        if (egg_active_[i]) {
            app("%s[%d,%d,%d]", ec ? "," : "", i, egg_tx_[i], egg_ty_[i]);
            ++ec;
        }
    }
    app_str("],\"unpetted\":[");
    int pc = 0;
    for (int i = 0; i < kChickenCount; ++i) {
        if (!chickens_[i].petted) {
            app("%s[%d,%d,%d]", pc ? "," : "", i,
                static_cast<int>(chickens_[i].x + 0.5f), static_cast<int>(chickens_[i].y + 0.5f));
            ++pc;
        }
    }
    int mr = 0, ms = 0;
    for (int i = 0; i < 6; ++i) mr += mine_rock_active_[i];
    for (int i = 0; i < 2; ++i) ms += slimes_[i].alive ? 1 : 0;
    app("],\"mine_r\":%d,\"mine_s\":%d,\"mine_l\":%d}", mr, ms, mine_ladder_open_ ? 1 : 0);
}

bool FarmWorld::consumeAiFishReport(char* out, size_t cap)
{
    if (!ai_fish_report_ready_) return false;
    ai_fish_report_ready_ = false;
    if (out && cap > 0) std::snprintf(out, cap, "%s", ai_fish_report_);
    return true;
}

bool FarmWorld::executeAiCommand(const char* line)
{
    if (!line || !*line) return false;
    if (std::strncmp(line, "AI ", 3) == 0) {
        char msg[12];
        std::snprintf(msg, sizeof(msg), "%s", line + 3);
        spawnPopupWorld((in_house_ ? rx_ : px_) * kTilePx + 16.0f,
                        (in_house_ ? ry_ : py_) * kTilePx - 20.0f,
                        msg, rgb565be(140, 232, 255));
        return true;
    }
    char op[16]{};
    int a = 0, b = 0;
    const int n = std::sscanf(line, "CMD %15s %d %d", op, &a, &b);
    if (n < 1) return false;

    if (std::strcmp(op, "FISH") != 0) {
        ai_fish_streak_ = 0;
    }
    if (std::strcmp(op, "NAP") == 0 || std::strcmp(op, "SLEEP") == 0) {
        const bool is_nap_cmd = (std::strcmp(op, "NAP") == 0);
        if (realtime_clock_) {
            // Respect "Owl +1h" mode (unless broke & nearly fainting!) and late night 23:10+!
            const bool allow_nap = (energy_ < 60 && gold_ < 35) || (night_owl_sec_ <= 0.0f && clock_min_ >= 1390.0f);
            if (!allow_nap) {
                std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_),
                              night_owl_sec_ > 0.0f ? "SKIP(night_owl_active)"
                              : (energy_ < 120 ? "SKIP(eat_tea_not_sleep)" : "SKIP(not_tired)"));
                spawnPopupWorld((in_town_ ? town_x_ : (in_house_ ? rx_ : px_)) * kTilePx + 16.0f,
                                (in_town_ ? town_y_ : (in_house_ ? ry_ : py_)) * kTilePx - 20.0f,
                                night_owl_sec_ > 0.0f ? "NIGHT OWL!" : "NOT TIRED!", rgb565be(255, 224, 112));
                return false;
            }
        }
        sleep_banner_ = 0.0f;
        nap_banner_ = 0.0f;
        exit_after_nap_ = false;
        startBedSequence(is_nap_cmd ? true : realtime_clock_);
        const bool night = (clock_min_ >= 1320.0f || clock_min_ < 360.0f);
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_),
                      night ? "OK good_night" : ((is_nap_cmd || realtime_clock_) ? "OK walking_to_nap" : "OK walking_to_bed"));
        return true;
    }
    if (std::strcmp(op, "PET_CAT") == 0) {
        interactPet(false);
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "OK pet_cat");
        return true;
    }
    if (std::strcmp(op, "PET_DOG") == 0) {
        interactPet(true);
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "OK pet_dog");
        return true;
    }
    if (std::strcmp(op, "ENTER") == 0) {
        if (!in_house_) enterHouse();
        return true;
    }
    if (std::strcmp(op, "EXIT") == 0) {
        if (in_house_) exitHouse();
        else if (in_town_) exitTown();
        else if (in_mine_) exitMine();
        else if (in_coop_) exitCoop();
        else if (in_greenhouse_) exitGreenhouse();
        return true;
    }
    if (std::strcmp(op, "ROAM") == 0) {
        const bool ok = startAiRoam();
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "%s", ok ? "OK roaming" : "SKIP(busy)");
        return ok;
    }
    if (std::strcmp(op, "TOWN") == 0) {
        if (!in_town_) startWalkToTown();
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), in_town_ ? "OK in_town" : "OK walking_to_town");
        return true;
    }
    if (std::strcmp(op, "FARM") == 0) {
        if (in_town_) startWalkToFarm();
        else if (in_house_) exitHouse();
        else if (in_mine_) exitMine();
        else if (in_coop_) exitCoop();
        else if (in_greenhouse_) exitGreenhouse();
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), in_town_ ? "OK walking_to_farm" : "OK on_farm");
        return true;
    }
    if (std::strcmp(op, "CHOP") == 0) {
        if (in_town_) startWalkToFarm();
        active_tool_ = ToolKind::Axe;
        tool_swing_id_ = 0; tool_swing_timer_ = 0.25f;
        chopTree(2, 7);
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "OK chop");
        return true;
    }
    if (std::strcmp(op, "ROCK") == 0) {
        for (int i = 0; i < 3; ++i) {
            if (rock_active_[i]) {
                smashRock(i);
                std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "OK rock");
                return true;
            }
        }
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "SKIP(no_rock)");
        return false;
    }
    if (std::strcmp(op, "TV") == 0) {
        const bool ok = checkTv();
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "%s", ok ? "OK tv_checked" : "SKIP(tv_done)");
        return ok;
    }
    if (std::strcmp(op, "CRAFT") == 0) {
        const bool ok = craftMachine(std::clamp(a, 0, 4));
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "%s", ok ? "OK crafted" : "FAIL(need_mats)");
        return ok;
    }
    if (std::strcmp(op, "PROCESS") == 0) {
        const bool ok = runMachines();
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "%s", ok ? "OK processed" : "FAIL(no_input)");
        return ok;
    }
    if (std::strcmp(op, "RECYCLE") == 0) {
        const bool ok = recycleTrash();
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "%s", ok ? "OK recycled" : "FAIL(need_3_trash)");
        return ok;
    }
    if (std::strcmp(op, "FORAGE") == 0) {
        for (int i = 0; i < 2; ++i) {
            if (forage_active_[i]) {
                pickupForage(i);
                std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "OK forage");
                return true;
            }
        }
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "SKIP(no_forage)");
        return false;
    }
    if (std::strcmp(op, "MINE") == 0) {
        if (!in_mine_) {
            if (in_town_ || in_house_ || in_coop_ || in_greenhouse_) {
                std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "SKIP(go_farm_first)");
                return false;
            }
            startWalkToMine();
            std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "OK walk_to_mine");
            return true;
        }
        if (mine_ladder_open_) {
            mine_goal_ = MineGoal::Ladder; mine_goal_idx_ = -1;
            mine_tx_ = static_cast<float>(mine_ladder_tx_);
            mine_ty_ = static_cast<float>(mine_ladder_ty_);
            std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "OK descend_ladder");
            return true;
        }
        int best = -1; float bd = 999.0f;
        for (int i = 0; i < 6; ++i) {
            if (!mine_rock_active_[i]) continue;
            const float d = std::fabs(mine_rock_tx_[i] - rx_) + std::fabs(mine_rock_ty_[i] - ry_);
            if (d < bd) { bd = d; best = i; }
        }
        if (best >= 0) {
            active_tool_ = ToolKind::Pickaxe;
            mine_goal_ = MineGoal::Rock; mine_goal_idx_ = best;
            mine_tx_ = static_cast<float>(mine_rock_tx_[best]);
            mine_ty_ = static_cast<float>(mine_rock_ty_[best]);
            std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "OK mining_rock");
            return true;
        }
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "SKIP(floor_empty)");
        return false;
    }
    if (std::strcmp(op, "SWORD") == 0) {
        if (!in_mine_) {
            if (in_town_ || in_house_ || in_coop_ || in_greenhouse_) {
                std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "SKIP(go_farm_first)");
                return false;
            }
            startWalkToMine();
            std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "OK walk_to_mine");
            return true;
        }
        int best = -1; float bd = 999.0f;
        for (int i = 0; i < 2; ++i) {
            if (!slimes_[i].alive) continue;
            const float d = std::fabs(slimes_[i].x - rx_) + std::fabs(slimes_[i].y - ry_);
            if (d < bd) { bd = d; best = i; }
        }
        if (best >= 0) {
            mine_goal_ = MineGoal::Slime; mine_goal_idx_ = best;
            mine_tx_ = slimes_[best].x; mine_ty_ = slimes_[best].y;
            std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "OK fight_slime");
            return true;
        }
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "SKIP(no_slimes)");
        return false;
    }
    if (std::strcmp(op, "MINE_ROCK") == 0) {
        if (!in_mine_) {
            if (in_town_ || in_house_ || in_coop_ || in_greenhouse_) {
                std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "SKIP(go_farm_first)");
                return false;
            }
            startWalkToMine();
            std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "OK walk_to_mine");
            return true;
        }
        active_tool_ = ToolKind::Pickaxe;
        int best = -1; float bd = 999.0f;
        for (int i = 0; i < 6; ++i) {
            if (!mine_rock_active_[i]) continue;
            const float d = std::fabs(mine_rock_tx_[i] - rx_) + std::fabs(mine_rock_ty_[i] - ry_);
            if (d < bd) { bd = d; best = i; }
        }
        if (best >= 0) {
            mine_goal_ = MineGoal::Rock; mine_goal_idx_ = best;
            mine_tx_ = static_cast<float>(mine_rock_tx_[best]);
            mine_ty_ = static_cast<float>(mine_rock_ty_[best]);
            std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "OK mining_rock");
            return true;
        }
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "SKIP(no_rocks)");
        return false;
    }
    if (std::strcmp(op, "BUNDLE") == 0) {
        const bool ok = claimBundle(std::clamp(a, 0, 3));
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "%s", ok ? "OK bundle" : "FAIL(bundle_req)");
        return ok;
    }
    if (std::strcmp(op, "GIFT") == 0) {
        const bool ok = giftNpc(std::clamp(a, 0, 3));
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "%s", ok ? "OK gifted" : "FAIL(gift_req)");
        return ok;
    }
    if (std::strcmp(op, "SNACK") == 0) {
        const bool ok = consumeOrBuyRest(0);
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "%s", ok ? "OK snack" : "FAIL(no_gold)");
        return ok;
    }
    if (std::strcmp(op, "MEAL") == 0) {
        const bool ok = consumeOrBuyRest(1);
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "%s", ok ? "OK meal" : "FAIL(no_gold)");
        return ok;
    }
    if (std::strcmp(op, "TEA") == 0) {
        const bool ok = consumeOrBuyRest(2);
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "%s", ok ? "OK tea_break" : "FAIL(no_gold)");
        return ok;
    }
    if (std::strcmp(op, "DRINK") == 0) {
        const bool ok = consumeOrBuyRest(3);
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "%s", ok ? "OK ale_cheers" : "FAIL(no_gold)");
        return ok;
    }
    if (std::strcmp(op, "QUEST") == 0) {
        if (!in_town_) {
            startWalkToTown();
            std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "OK walking_to_town");
            return true;
        }
        const bool ok = claimTownQuest();
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "%s", ok ? "OK quest_claimed" : "FAIL(quest_req)");
        return ok;
    }
    if (std::strcmp(op, "SEED") == 0 && n >= 2) {
        selected_crop_ = static_cast<uint8_t>(std::clamp(a, 0, kCropCount - 1));
        return true;
    }
    // Exit house/town/coop/mine/greenhouse automatically for outdoor farm actions
    if (in_house_) exitHouse();
    if (in_town_) exitTown();
    if (in_coop_) exitCoop();
    if (in_mine_) exitMine();
    if (in_greenhouse_) exitGreenhouse();

    auto walk_or_do_tile = [&](int tx, int ty) {
        if (tx < 0 || tx >= kMapW || ty < 0 || ty >= kMapH) return false;
        if (std::abs(tx - player_tx_) + std::abs(ty - player_ty_) <= 1) {
            interactTile(tx, ty);
            return true;
        }
        int plen = 0;
        target_tx_ = tx; target_ty_ = ty; target_kind_ = PendingTarget::Tile;
        if (isWalkable(tx, ty) && findPath(player_tx_, player_ty_, tx, ty, plen)) return true;
        static constexpr int dx4[4] = {0, 0, -1, 1};
        static constexpr int dy4[4] = {1, -1, 0, 0};
        for (int d = 0; d < 4; ++d) {
            const int nx = tx + dx4[d], ny = ty + dy4[d];
            if (isWalkable(nx, ny) && findPath(player_tx_, player_ty_, nx, ny, plen)) return true;
        }
        target_kind_ = PendingTarget::None;
        return false;
    };

    if (std::strcmp(op, "CLEAR") == 0) {
        int best_x = -1, best_y = -1, best_d = 9999;
        for (int y = 0; y < kMapH; ++y) {
            for (int x = 0; x < kMapW; ++x) {
                const auto tk = static_cast<TileKind>(tiles_[y * kMapW + x].kind);
                if (tk != TileKind::Weed && tk != TileKind::Twig && tk != TileKind::Stone && tk != TileKind::TallGrass) continue;
                const int d = std::abs(x - player_tx_) + std::abs(y - player_ty_);
                if (d < best_d) { best_d = d; best_x = x; best_y = y; }
            }
        }
        if (best_x >= 0) {
            const auto tk = static_cast<TileKind>(tiles_[best_y * kMapW + best_x].kind);
            active_tool_ = (tk == TileKind::Twig) ? ToolKind::Axe
                         : (tk == TileKind::Stone) ? ToolKind::Pickaxe
                                                   : ToolKind::Scythe;
        }
        const bool ok = (best_x >= 0) && walk_or_do_tile(best_x, best_y);
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "%s", ok ? "OK clearing_debris" : "FAIL(no_debris)");
        return ok;
    }
    if (std::strcmp(op, "HARVEST") == 0 || std::strcmp(op, "WATER") == 0 ||
        std::strcmp(op, "HOE") == 0 || std::strcmp(op, "PLANT") == 0 ||
        std::strcmp(op, "TAP") == 0) {
        if (std::strcmp(op, "HOE") == 0) active_tool_ = ToolKind::Hoe;
        else if (std::strcmp(op, "WATER") == 0) active_tool_ = ToolKind::WaterCan;
        else if (std::strcmp(op, "PLANT") == 0) active_tool_ = ToolKind::Seed;
        const bool ok = (n >= 3) && walk_or_do_tile(a, b);
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "%s", ok ? "OK" : "FAIL(bad_tile)");
        return ok;
    }
    if (std::strcmp(op, "REFILL") == 0) {
        active_tool_ = ToolKind::WaterCan;
        if (std::abs(18 - player_tx_) + std::abs(11 - player_ty_) <= 1) {
            water_ = maxWaterCap();
            spawnPopup(18, 11, "FULL CAN", rgb565be(110, 220, 255));
            emitSfx(kSfxWater);
            save_dirty_ = true;
            return true;
        }
        return walk_or_do_tile(18, 11);
    }
    if (std::strcmp(op, "FISH") == 0) {
        if (in_town_ || in_house_ || in_coop_ || in_mine_ || in_greenhouse_) {
            std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "SKIP(go_farm_first)");
            return false;
        }
        if (fish_state_ != FishState::Idle) {
            ai_fishing_ = true;
            goFishing(fish_tx_, fish_ty_);
            std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "OK reel");
            return true;
        }
        if (ai_fish_streak_ >= 3) {
            std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "SKIP(fish_break_chill)");
            spawnPopupWorld(px_ * kTilePx + 16.0f, py_ * kTilePx - 20.0f, "BREAK TIME!", rgb565be(255, 224, 112));
            return false;
        }
        ++ai_fish_streak_;
        ai_fishing_ = true;
        ai_fish_react_ = 0.0f;
        water_ = maxWaterCap();
        const bool ok = walk_or_do_tile(18, 11);
        if (!ok) ai_fishing_ = false;
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "%s", ok ? "OK casting_auto_reel" : "FAIL");
        return ok;
    }
    if (std::strcmp(op, "UPGRADE") == 0) return walk_or_do_tile(15, 11);
    if (std::strcmp(op, "COW") == 0) {
        const int ctx = static_cast<int>(cow_.x + 1.0f);
        const int cty = static_cast<int>(cow_.y + 1.0f);
        if (std::abs(ctx - player_tx_) + std::abs(cty - player_ty_) <= 3) {
            interactCow();
            return true;
        }
        if (target_kind_ == PendingTarget::Cow && path_head_ < path_len_) return true;
        int plen = 0;
        target_kind_ = PendingTarget::Cow;
        return findPath(player_tx_, player_ty_, ctx, cty, plen);
    }
    if (std::strcmp(op, "SELL_SHOP") == 0) {
        const uint32_t got = sellGoods(false, in_town_ ? static_cast<int>(town_x_) : player_tx_,
                                              in_town_ ? static_cast<int>(town_y_) : player_ty_);
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "%s",
                      got > 0 ? "OK sold_shop" : (isPierreClosedNow() ? "FAIL(pierre_closed)" : "FAIL(empty_bag)"));
        return got > 0;
    }
    if (std::strcmp(op, "SELL_FISH") == 0) {
        const uint32_t got = sellFishDirect(player_tx_, player_ty_);
        std::snprintf(last_ai_outcome_, sizeof(last_ai_outcome_), "%s", got > 0 ? "OK sold_fish" : "FAIL(no_fish)");
        return got > 0;
    }
    if (std::strcmp(op, "MAP") == 0 && n >= 2) { selectFarmMapAndStart(static_cast<uint8_t>(std::clamp(a, 0, 3))); return true; }
    if (std::strcmp(op, "COOP") == 0) { enterCoop(); return true; }
    if (std::strcmp(op, "FEED") == 0) { feedCoopHay(); return true; }
    if (std::strcmp(op, "GH") == 0) { enterGreenhouse(); return greenhouse_ != 0; }
    if (std::strcmp(op, "COLLECT") == 0) { return collectMachines(); }
    if (std::strcmp(op, "FERT") == 0 && n >= 2) { fert_type_ = static_cast<uint8_t>(std::clamp(a, 0, 3)); return true; }
    if (std::strcmp(op, "BUY_FERT") == 0) {
        const int fi = std::clamp(n >= 2 ? a : 0, 0, 2);
        if (gold_ < kFertCosts[fi]) return false;
        gold_ -= kFertCosts[fi]; fert_stock_[fi] = static_cast<uint8_t>(std::min(99, fert_stock_[fi] + 4));
        fert_type_ = static_cast<uint8_t>(fi + 1);
        char fm[16]; std::snprintf(fm, sizeof(fm), "+4 %s", kFertNames[fi]);
        spawnPopup(player_tx_, player_ty_, fm, rgb565be(255, 224, 148));
        save_dirty_ = true; return true;
    }
    if (std::strcmp(op, "BUY_HAY") == 0) {
        if (gold_ < kHayBundleCost) return false;
        gold_ -= kHayBundleCost; hay_ = static_cast<uint8_t>(std::min(99, hay_ + 4)); save_dirty_ = true; return true;
    }
    if (std::strcmp(op, "PAIL") == 0) {
        if (ranch_tools_mask_ & 1u) return true;
        if (gold_ < kPailCost) return false;
        gold_ -= kPailCost; ranch_tools_mask_ |= 1u; save_dirty_ = true; return true;
    }
    if (std::strcmp(op, "SHEARS") == 0) {
        if (ranch_tools_mask_ & 2u) return true;
        if (gold_ < kShearsCost) return false;
        gold_ -= kShearsCost; ranch_tools_mask_ |= 2u; save_dirty_ = true; return true;
    }
    if (std::strcmp(op, "PROF") == 0 && n >= 3) {
        const int s = std::clamp(a, 0, 4);
        if (skillLevel(s) < 5) return false;
        prof_lv5_[s] = static_cast<uint8_t>(std::clamp(b, 1, 2)); save_dirty_ = true; return true;
    }
    if (std::strcmp(op, "SELL") == 0)   return walk_or_do_tile(17, 7);
    if (std::strcmp(op, "BUY") == 0)    return walk_or_do_tile(6, 8);
    if (std::strcmp(op, "PET") == 0) {
        int idx = (n >= 2) ? std::clamp(a, 0, kChickenCount - 1) : -1;
        // Anti-stuck fallback: if requested chicken is already petted, pick ANY unpetted chicken!
        if (idx < 0 || chickens_[idx].petted) {
            idx = -1;
            for (int i = 0; i < kChickenCount; ++i) {
                if (!chickens_[i].petted) { idx = i; break; }
            }
            if (idx < 0) return false;
        }
        const int ctx = static_cast<int>(chickens_[idx].x + 0.5f);
        const int cty = static_cast<int>(chickens_[idx].y + 0.5f);
        if (std::abs(ctx - player_tx_) + std::abs(cty - player_ty_) <= 2) {
            interactChicken(idx);
            return true;
        }
        if (target_kind_ == PendingTarget::Chicken && target_tx_ == idx && path_head_ < path_len_) return true;
        int plen = 0;
        target_tx_ = idx; target_kind_ = PendingTarget::Chicken;
        return findPath(player_tx_, player_ty_, ctx, cty, plen);
    }
    if (std::strcmp(op, "EGG") == 0) {
        int idx = (n >= 2) ? std::clamp(a, 0, kChickenCount - 1) : -1;
        // Anti-stuck fallback: if requested egg idx is empty, pick ANY active egg!
        if (idx < 0 || !egg_active_[idx]) {
            idx = -1;
            for (int i = 0; i < kChickenCount; ++i) {
                if (egg_active_[i]) { idx = i; break; }
            }
            if (idx < 0) return false;
        }
        if (std::abs(egg_tx_[idx] - player_tx_) + std::abs(egg_ty_[idx] - player_ty_) <= 1) {
            pickupEgg(idx);
            return true;
        }
        if (target_kind_ == PendingTarget::Egg && target_tx_ == idx && path_head_ < path_len_) return true;
        int plen = 0;
        target_tx_ = idx; target_kind_ = PendingTarget::Egg;
        return findPath(player_tx_, player_ty_, egg_tx_[idx], egg_ty_[idx], plen);
    }
    return false;
}

void FarmWorld::updateHudCache()
{
    const uint8_t season = currentSeason();
    const int sday = seasonDay();
    const int min_key = realtime_clock_ ? static_cast<int>(clock_min_) : ((static_cast<int>(clock_min_) / 10) * 10);
    const int day_key = (realtime_clock_ && time_synced_ && real_month_ >= 1)
        ? (100000 + real_month_ * 100 + real_mday_ + day_ * 10000)
        : day_;
    if (hud_cache_day_ != day_key || hud_cache_rain_ != (raining_ ? 1 : 0) || hud_cache_grown_ != last_grown_) {
        if (realtime_clock_ && time_synced_ && real_month_ >= 1 && real_month_ <= 12) {
            std::snprintf(hud_day_str_, sizeof(hud_day_str_), "%s %u", kMonthShort[real_month_ - 1], static_cast<unsigned>(real_mday_));
        } else {
            std::snprintf(hud_day_str_, sizeof(hud_day_str_), "%s %d", kSeasonShort[season], sday);
        }
        hud_day_w_ = hud::measureStardewText(hud_day_str_, 1);
        std::snprintf(hud_sleep_l1_, sizeof(hud_sleep_l1_), "Day %u", static_cast<unsigned>(day_));
        hud_sleep_l1_w_ = hud::measureStardewText(hud_sleep_l1_, 2);
        if (earned_today_ > 0 || last_faint_fine_ > 0 || withered_last_ > 0 || crow_ate_last_ > 0) {
            if (last_faint_fine_ > 0) {
                std::snprintf(hud_sleep_l2_, sizeof(hud_sleep_l2_), "Ship+%luG Fine-%uG",
                              static_cast<unsigned long>(earned_today_), static_cast<unsigned>(last_faint_fine_));
            } else if (withered_last_ > 0 || crow_ate_last_ > 0) {
                std::snprintf(hud_sleep_l2_, sizeof(hud_sleep_l2_), "Ship+%luG W:%u C:%u",
                              static_cast<unsigned long>(earned_today_),
                              static_cast<unsigned>(withered_last_),
                              static_cast<unsigned>(crow_ate_last_));
            } else {
                std::snprintf(hud_sleep_l2_, sizeof(hud_sleep_l2_), "Ship +%luG  +%d grow",
                              static_cast<unsigned long>(earned_today_), last_grown_);
            }
        } else if (weather_valid_) {
            std::snprintf(hud_sleep_l2_, sizeof(hud_sleep_l2_), "%s %dC %s",
                          kCityNames[city_idx_ % kCityCount],
                          static_cast<int>(std::lround(weather_temp_c_)),
                          raining_ ? "Rain" : "Clear");
        } else {
            std::snprintf(hud_sleep_l2_, sizeof(hud_sleep_l2_), "%s %s +%d",
                          kSeasonNames[season], raining_ ? "Rainy" : "Sunny", last_grown_);
        }
        hud_sleep_l2_w_ = hud::measureStardewText(hud_sleep_l2_, 1);
        hud_cache_day_ = day_key;
        hud_cache_rain_ = raining_ ? 1 : 0;
        hud_cache_grown_ = last_grown_;
    }
    if (hud_cache_min10_ != min_key) {
        const int hh24 = (min_key / 60) % 24;
        const int mm = min_key % 60;
        const int hh12 = (hh24 % 12 == 0) ? 12 : (hh24 % 12);
        std::snprintf(hud_time_str_, sizeof(hud_time_str_), "%d:%02d %s", hh12, mm, hh24 < 12 ? "am" : "pm");
        hud_time_w_ = hud::measureStardewText(hud_time_str_, 1);
        const float frac = std::clamp((clock_min_ - 360.0f) / (1440.0f - 360.0f), 0.0f, 1.0f);
        const float hand_ang = (90.0f - frac * 180.0f) * (3.1415926f / 180.0f);
        hud_hand_cos_ = std::cos(hand_ang);
        hud_hand_sin_ = std::sin(hand_ang);
        hud_cache_min10_ = min_key;
    }
    if (hud_cache_gold_ != gold_) {
        std::snprintf(hud_gold_str_, sizeof(hud_gold_str_), "%8lu",
                      static_cast<unsigned long>(std::min<uint32_t>(gold_, 99999999u)));
        hud_cache_gold_ = gold_;
    }
    const int base = cropBaseIndex();
    uint32_t total_bask = eggs_ + golden_eggs_ + milk_ + duck_eggs_ + wool_ + goat_milk_ + truffles_;
    for (int f = 0; f < 4; ++f) total_bask += fish_bag_[f];
    for (int c = 0; c < kCropCount; ++c) total_bask += harvested_[c];
    const uint32_t sig = ((static_cast<uint32_t>(seeds_[base]) << 24)
                        | (static_cast<uint32_t>(seeds_[base + 1]) << 18)
                        | (static_cast<uint32_t>(seeds_[base + 2]) << 12)
                        | (static_cast<uint32_t>(seeds_[base + 3]) << 6))
                       ^ static_cast<uint32_t>(std::min<uint32_t>(255u, total_bask));
    if (hud_cache_base_ != base || hud_cache_qty_sig_ != sig) {
        for (int j = 0; j < 4; ++j) {
            std::snprintf(hud_qty_str_[j], sizeof(hud_qty_str_[j]), "%u", static_cast<unsigned>(seeds_[base + j]));
            hud_qty_w_[j] = hud::measureStardewText(hud_qty_str_[j], 1);
        }
        std::snprintf(hud_qty_str_[4], sizeof(hud_qty_str_[4]), "%u", static_cast<unsigned>(total_bask));
        hud_qty_w_[4] = hud::measureStardewText(hud_qty_str_[4], 1);
        hud_cache_base_ = base;
        hud_cache_qty_sig_ = sig;
    }
}

void FarmWorld::update(float dt_sec)
{
    const float dt = std::clamp(dt_sec, 0.001f, 0.05f);
    time_sec_ += dt;
    if (boot_splash_) {
        boot_elapsed_ += dt;
        const float target_p = (boot_stage_ == 0) ? 0.25f
                             : (boot_stage_ == 1) ? 0.58f
                             : (boot_stage_ == 2) ? 0.84f : 1.0f;
        boot_prog_ += (target_p - boot_prog_) * std::min(1.0f, dt * 4.5f);
        if (boot_stage_ >= 3) {
            boot_done_timer_ += dt;
            if (boot_done_timer_ >= 0.85f) dismissBootSplash();
        } else if (boot_elapsed_ >= 7.5f) {
            // Never trap offline users on splash screen!
            dismissBootSplash();
        }
        updateHudCache();
        return;
    }
    if (fade_phase_ != FadePhase::None) {
        constexpr float kFadeSec = 0.28f;
        if (fade_phase_ == FadePhase::Out) {
            walk_anim_ += dt * 7.5f;
            if (fade_action_ == FadeAction::ToTown) {
                dir_ = 2;
                px_ += 4.6f * dt;
            } else if (fade_action_ == FadeAction::ToFarm) {
                dir_ = 3;
                town_x_ -= 4.6f * dt;
            }
            fade_alpha_ += dt / kFadeSec;
            if (fade_alpha_ >= 1.0f) {
                fade_alpha_ = 1.0f;
                if (fade_action_ == FadeAction::ToTown) enterTown();
                else if (fade_action_ == FadeAction::ToFarm) exitTown();
                fade_phase_ = FadePhase::In;
            }
        } else {
            fade_alpha_ -= dt / kFadeSec;
            if (fade_alpha_ <= 0.0f) {
                fade_alpha_ = 0.0f;
                fade_phase_ = FadePhase::None;
                fade_action_ = FadeAction::None;
            }
        }
    }
    if (ai_reason_timer_ > 0.0f) {
        ai_reason_timer_ = std::max(0.0f, ai_reason_timer_ - dt);
    }
    if (reset_confirm_timer_ > 0.0f) {
        reset_confirm_timer_ = std::max(0.0f, reset_confirm_timer_ - dt);
    }
    if (fish_icon_timer_ > 0.0f) {
        fish_icon_timer_ = std::max(0.0f, fish_icon_timer_ - dt);
        fish_wy_ -= 18.0f * dt;
    }
    if (rest_timer_ > 0.0f) {
        rest_timer_ = std::max(0.0f, rest_timer_ - dt);
    }
    if (night_owl_sec_ > 0.0f) {
        night_owl_sec_ = std::max(0.0f, night_owl_sec_ - dt);
    }
    // Cozy idle stroll when AI is enabled & has nothing urgent running for 7s!
    if (ai_enabled_ && !in_house_ && !in_coop_ && !in_mine_ && !in_greenhouse_ &&
        fish_state_ == FishState::Idle && path_head_ >= path_len_ && !town_walking_ &&
        target_kind_ == PendingTarget::None && ui_mode_ == UiMode::None) {
        ai_idle_sec_ += dt;
        if (ai_idle_sec_ >= 7.0f) {
            ai_idle_sec_ = 0.0f;
            startAiRoam();
        }
    } else {
        ai_idle_sec_ = 0.0f;
    }
    // Timed processing machines countdown (Furnace, Mayo, Cheese, Keg)!
    for (int m = 0; m < 4; ++m) {
        if (machine_sec_[m] > 0) {
            const uint16_t dec = static_cast<uint16_t>(std::max<int>(1, static_cast<int>(time_sec_ * 10.0f) != static_cast<int>((time_sec_ - dt) * 10.0f) ? 1 : 0));
            // Accurate 1-sec accumulator using time_sec_ edge:
            if (static_cast<int>(time_sec_) != static_cast<int>(time_sec_ - dt)) {
                machine_sec_[m] = static_cast<uint16_t>(machine_sec_[m] > 1 ? machine_sec_[m] - 1 : 0);
                if (machine_sec_[m] == 0) {
                    machine_ready_mask_ |= static_cast<uint8_t>(1u << m);
                    spawnPopupWorld(px_ * kTilePx + 16.0f, py_ * kTilePx - 28.0f, "READY!", rgb565be(164, 255, 168));
                    emitSfx(kSfxEgg);
                    save_dirty_ = true;
                }
            }
            (void)dec;
        }
    }
    if (mine_iframe_ > 0.0f) mine_iframe_ = std::max(0.0f, mine_iframe_ - dt);
    if (mine_sword_timer_ > 0.0f) mine_sword_timer_ = std::max(0.0f, mine_sword_timer_ - dt);
    if (tool_swing_timer_ > 0.0f) tool_swing_timer_ = std::max(0.0f, tool_swing_timer_ - dt);
    if (in_mine_) {
        // Walk smoothly inside the cavern toward tapped rock / slime / ladder / elevator / exit!
        const float wdx = (mine_goal_ == MineGoal::Slime && mine_goal_idx_ >= 0 && mine_goal_idx_ < 2 && slimes_[mine_goal_idx_].alive)
                          ? (slimes_[mine_goal_idx_].x - rx_) : (mine_tx_ - rx_);
        const float wdy = (mine_goal_ == MineGoal::Slime && mine_goal_idx_ >= 0 && mine_goal_idx_ < 2 && slimes_[mine_goal_idx_].alive)
                          ? (slimes_[mine_goal_idx_].y - ry_) : (mine_ty_ - ry_);
        const float wd = std::sqrt(wdx * wdx + wdy * wdy);
        const float stop_d = (mine_goal_ == MineGoal::Slime) ? 1.10f
                           : (mine_goal_ == MineGoal::Rock)  ? 0.85f : 0.16f;
        if (wd > stop_d) {
            constexpr float kMineSpd = 4.6f;
            walk_anim_ += dt * 7.5f;
            dir_ = (std::fabs(wdx) > std::fabs(wdy)) ? (wdx > 0 ? 2 : 3) : (wdy > 0 ? 0 : 1);
            const float step_m = std::min(wd, kMineSpd * dt);
            rx_ = std::clamp(rx_ + (wdx / wd) * step_m, 1.1f, 8.3f);
            ry_ = std::clamp(ry_ + (wdy / wd) * step_m, 2.5f, 6.9f);
            room_tx_ = static_cast<int>(rx_ + 0.5f);
            room_ty_ = static_cast<int>(ry_ + 0.5f);
        } else if (mine_goal_ != MineGoal::None) {
            const MineGoal mg = mine_goal_;
            const int midx = mine_goal_idx_;
            mine_goal_ = MineGoal::None;
            mine_goal_idx_ = -1;
            if (mg == MineGoal::Rock) {
                smashMineRock(midx);
            } else if (mg == MineGoal::Slime) {
                if (midx >= 0 && midx < 2 && slimes_[midx].alive) attackMineSlime(midx);
            } else if (mg == MineGoal::Ladder && mine_ladder_open_) {
                setupMineFloor(mine_floor_ + 1);
                emitSfx(kSfxDoor);
                save_dirty_ = true;
                const char* zn = (mine_floor_ >= 80) ? "LAVA" : (mine_floor_ >= 40 ? "ICE" : "MINE");
                char msg[16]; std::snprintf(msg, sizeof(msg), "%s FL.%u", zn, static_cast<unsigned>(mine_floor_));
                spawnPopupWorld(4.5f * kTilePx, 5.2f * kTilePx, msg, rgb565be(255, 238, 128));
            } else if (mg == MineGoal::Elevator) {
                const int top_cp = std::max(1, (mine_peak_floor_ / 5) * 5);
                const int next_f = (mine_floor_ < 5) ? 5 : (((mine_floor_ / 5) + 1) * 5);
                const int dest = (next_f <= top_cp) ? next_f : 1;
                setupMineFloor(dest);
                emitSfx(kSfxDoor);
                char msg[16]; std::snprintf(msg, sizeof(msg), "ELV FL.%u", static_cast<unsigned>(dest));
                spawnPopupWorld(4.5f * kTilePx, 3.6f * kTilePx, msg, rgb565be(255, 232, 118));
            } else if (mg == MineGoal::Exit) {
                exitMine();
            }
        }
        for (int i = 0; i < 2; ++i) {
            if (!slimes_[i].alive) continue;
            if (slimes_[i].hit_flash > 0.0f) slimes_[i].hit_flash = std::max(0.0f, slimes_[i].hit_flash - dt);
            const float dx = rx_ - slimes_[i].x, dy = ry_ - slimes_[i].y;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d > 0.45f) {
                slimes_[i].x = std::clamp(slimes_[i].x + (dx / d) * 0.65f * dt, 1.3f, 8.2f);
                slimes_[i].y = std::clamp(slimes_[i].y + (dy / d) * 0.65f * dt, 2.6f, 6.8f);
            } else if (mine_iframe_ <= 0.0f) {
                mine_iframe_ = 0.85f;
                hp_ = std::max(0, hp_ - 10);
                spawnPopupWorld(rx_ * kTilePx + 16.0f, ry_ * kTilePx - 22.0f, "-10 HP", rgb565be(255, 118, 108));
                emitSfx(kSfxError);
                if (hp_ <= 0) {
                    const uint16_t fine = static_cast<uint16_t>(std::min<uint32_t>(1000u, gold_ / 10u));
                    gold_ -= fine; last_faint_fine_ = fine; hp_ = max_hp_ / 2; energy_ = max_energy_ / 2;
                    exitMine();
                    spawnPopup(player_tx_, player_ty_, "KO! -10%G", rgb565be(255, 108, 96));
                    save_dirty_ = true;
                }
            }
        }
    }
    // Realistic fishing cast -> bite -> green-bar Minigame!
    if (fish_state_ == FishState::Casting) {
        fish_timer_ -= dt;
        if (fish_timer_ <= 0.0f) {
            fish_state_ = FishState::Bite;
            fish_timer_ = 3.8f;
            rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
            // Human-like 0.45-0.84s reaction delay before AI sets the hook!
            ai_fish_react_ = 0.45f + static_cast<float>(rng_ % 40u) * 0.01f;
            spawnBurst(fish_tx_, fish_ty_, rgb565be(220, 248, 255), 10);
            spawnPopup(fish_tx_, fish_ty_, "BITE! TAP!", rgb565be(255, 236, 86));
            emitSfx(kSfxEgg);
        }
    } else if (fish_state_ == FishState::Bite) {
        fish_timer_ -= dt;
        if (ai_fishing_) {
            ai_fish_react_ -= dt;
            if (ai_fish_react_ <= 0.0f) {
                goFishing(fish_tx_, fish_ty_);
            }
        } else if (fish_timer_ <= 0.0f) {
            fish_state_ = FishState::Idle;
            spawnPopup(fish_tx_, fish_ty_, "MISSED!", rgb565be(255, 148, 128));
            emitSfx(kSfxError);
        }
    } else if (fish_state_ == FishState::Minigame) {
        const float bar_h = 0.28f + skillLevel(1) * 0.01f;
        bool hold = touch_held_;
        if (ai_fishing_) {
            // PD-style autopilot bar tracking (scaled gently by rarity & Fishing skill so rare fish stay lively!)
            const float lookahead = 0.10f + 0.012f * std::min(6, skillLevel(1));
            const float pred_y = fish_tgt_y_ + fish_tgt_vy_ * lookahead;
            const float bar_center = fish_bar_y_ + bar_h * 0.5f;
            const float err = pred_y - (bar_center + fish_bar_vy_ * 0.12f);
            // Tiny authentic wobble on harder fish when Fishing skill is still low
            const float wobble = (fish_pending_kind_ >= 2 && skillLevel(1) < 4)
                               ? (std::sin(time_sec_ * 5.2f) * 0.055f) : 0.0f;
            hold = (err + wobble < 0.0f);
        }
        const float grav = hold ? -2.8f : 2.5f;
        fish_bar_vy_ = std::clamp(fish_bar_vy_ + grav * dt, -1.6f, 1.6f);
        fish_bar_y_ = std::clamp(fish_bar_y_ + fish_bar_vy_ * dt, 0.0f, 0.72f);
        const float agility = 0.35f + 0.22f * fish_pending_kind_;
        rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
        if ((rng_ & 15u) == 0u) {
            fish_tgt_vy_ = (static_cast<int>(rng_ & 255u) - 128) / 128.0f * agility;
        }
        fish_tgt_y_ = std::clamp(fish_tgt_y_ + fish_tgt_vy_ * dt, 0.05f, 0.90f);
        const bool inside = (fish_tgt_y_ >= fish_bar_y_ - 0.03f && fish_tgt_y_ <= fish_bar_y_ + bar_h + 0.03f);
        fish_tot_sec_ += dt;
        if (inside) { fish_prog_ += 0.26f * dt; fish_good_sec_ += dt; }
        else        { fish_prog_ -= 0.16f * dt; }
        if (fish_prog_ >= 1.0f) {
            const bool was_ai = ai_fishing_;
            const int fk = fish_pending_kind_ & 3;
            fish_state_ = FishState::Idle;
            ai_fishing_ = false;
            fish_bag_[fk] = static_cast<uint8_t>(std::min(99, fish_bag_[fk] + 1));
            last_fish_kind_ = static_cast<uint8_t>(fk);
            fish_wx_ = (fish_tx_ + 0.5f) * kTilePx;
            fish_wy_ = fish_ty_ * kTilePx - 6.0f;
            fish_icon_timer_ = 1.5f;
            ++fish_caught_;
            skill_xp_[1] = static_cast<uint16_t>(std::min(999, skill_xp_[1] + 2));
            const int acc_pct = static_cast<int>((fish_good_sec_ / std::max(0.1f, fish_tot_sec_)) * 40.0f);
            addQualityItem(1, 1, acc_pct); // Stored in bag w/ real quality stars — NO auto-gold/auto-ship!
            char msg[16]; std::snprintf(msg, sizeof(msg), "+1 %s", kFishNames[fk]);
            if (was_ai) {
                std::snprintf(ai_fish_report_, sizeof(ai_fish_report_), "CAUGHT +1 %s", kFishNames[fk]);
                ai_fish_report_ready_ = true;
            }
            spawnBurst(fish_tx_, fish_ty_, rgb565be(110, 220, 255), 10);
            spawnPopup(fish_tx_, fish_ty_, msg, rgb565be(160, 240, 255));
            emitSfx(kSfxCoin); save_dirty_ = true;
        } else if (fish_prog_ <= 0.0f) {
            const bool was_ai = ai_fishing_;
            fish_state_ = FishState::Idle;
            ai_fishing_ = false;
            if (was_ai) {
                std::snprintf(ai_fish_report_, sizeof(ai_fish_report_), "ESCAPED");
                ai_fish_report_ready_ = true;
            }
            spawnPopup(fish_tx_, fish_ty_, "ESCAPED!", rgb565be(255, 148, 128));
            emitSfx(kSfxError);
        }
    }
    if (sleep_banner_ > 0.0f) {
        sleep_banner_ = std::max(0.0f, sleep_banner_ - dt);
        updateHudCache();
        return;
    }
    if (nap_banner_ > 0.0f) {
        nap_banner_ = std::max(0.0f, nap_banner_ - dt);
        // Real-time gradual recovery (+160E across 1h lunch nap or +125E across 20m power nap!)
        const float elapsed = std::clamp(nap_duration_ - nap_banner_, 0.0f, nap_duration_);
        const int gain = static_cast<int>((elapsed * static_cast<float>(nap_goal_energy_)) / nap_duration_);
        const int target_e = std::min(max_energy_, nap_start_energy_ + gain);
        if (target_e > energy_) {
            energy_ = target_e;
            last_nap_gain_ = energy_ - nap_start_energy_;
            if ((last_nap_gain_ % 5) == 0) save_dirty_ = true;
        }
        // Resting >= 20 min during lunch window unlocks late 23:30 curfew!
        if (nap_is_midday_ && elapsed >= kPowerNapSec && !took_midday_nap_) {
            took_midday_nap_ = 1;
            save_dirty_ = true;
        }
        if (nap_banner_ == 0.0f) {
            finishNap();
        }
        updateHudCache();
        return;
    }

    if (!realtime_clock_) {
        clock_min_ += dt * 2.8f;
        if (clock_min_ >= 1440.0f) {
            slept_on_time_ = 0;
            advanceDay();
            return;
        }
    }

    // Evening drowsiness reminder past curfew (22:00 without midday nap, 23:30 with nap!)
    if (clock_min_ >= static_cast<float>(townCurfewMin())) {
        drowsy_toast_timer_ -= dt;
        if (drowsy_toast_timer_ <= 0.0f) {
            drowsy_toast_timer_ = 45.0f;
            const float wx = in_town_ ? town_x_ : (in_house_ ? rx_ : px_);
            const float wy = in_town_ ? town_y_ : (in_house_ ? ry_ : py_);
            spawnPopupWorld(wx * kTilePx + 16.0f, wy * kTilePx - 24.0f, "SLEEPY!", rgb565be(255, 168, 96));
        }
    } else {
        drowsy_toast_timer_ = 0.0f;
    }

    // Pelican Town plaza movement loop
    if (in_town_) {
        if (town_walking_) {
            float dest_x = town_tx_;
            float dest_y = town_ty_;
            // Gently steer around the fountain center when crossing horizontally
            const bool crosses_fnt = ((town_x_ < 8.1f && town_tx_ > 8.1f) || (town_x_ > 11.9f && town_tx_ < 11.9f));
            if (crosses_fnt && town_y_ > 6.5f && town_y_ < 9.5f) {
                dest_y = 9.75f;
            }
            const float dx = dest_x - town_x_;
            const float dy = dest_y - town_y_;
            const float dist = std::sqrt(dx * dx + dy * dy);
            const float kSpeed = ((pasture_mask_ & 8u) ? 6.2f : 4.6f); // Horse gives real +35% speed!
            walk_anim_ += dt * 7.5f;
            if (std::fabs(dx) > std::fabs(dy)) dir_ = (dx > 0) ? 2 : 3;
            else dir_ = (dy > 0) ? 0 : 1;
            if (dist <= kSpeed * dt) {
                town_x_ = dest_x;
                town_y_ = dest_y;
                if (std::fabs(town_x_ - town_tx_) < 0.08f && std::fabs(town_y_ - town_ty_) < 0.08f) {
                    town_walking_ = false;
                    if (town_exit_on_arrive_) {
                        town_exit_on_arrive_ = false;
                        beginSceneFade(FadeAction::ToFarm);
                        return;
                    }
                    if (town_target_npc_ >= 0 && town_target_npc_ < 4) {
                        active_npc_ = static_cast<uint8_t>(town_target_npc_);
                        town_target_npc_ = -1;
                        ui_mode_ = UiMode::NpcDialog;
                        emitSfx(kSfxClick);
                    }
                }
            } else {
                town_x_ += (dx / dist) * kSpeed * dt;
                town_y_ += (dy / dist) * kSpeed * dt;
            }
        }
#ifdef HAS_MOONLIGHT_ASSETS
        const float target_tcx = std::clamp(town_x_ * kTilePx + 16.0f, kScreenW * 0.5f, mv_assets::kTownW * 2 - kScreenW * 0.5f);
        town_cam_x_ += (target_tcx - town_cam_x_) * std::min(1.0f, dt * 8.0f);
#endif
        for (auto& pp : popups_) {
            if (pp.life <= 0.0f) continue;
            pp.life -= dt;
            pp.y -= 26.0f * dt;
        }
        updateHudCache();
        return;
    }

    // Farmhouse interior movement loop
    if (in_house_) {
        if (path_head_ < path_len_) {
            const int nx = path_x_[path_head_];
            const int ny = path_y_[path_head_];
            const float dx = static_cast<float>(nx) - rx_;
            const float dy = static_cast<float>(ny) - ry_;
            const float dist = std::sqrt(dx * dx + dy * dy);
            constexpr float kSpeed = 4.4f;
            walk_anim_ += dt * 7.5f;
            if (std::fabs(dx) > std::fabs(dy)) dir_ = (dx > 0) ? 2 : 3;
            else dir_ = (dy > 0) ? 0 : 1;
            if (dist <= kSpeed * dt) {
                rx_ = static_cast<float>(nx);
                ry_ = static_cast<float>(ny);
                room_tx_ = nx;
                room_ty_ = ny;
                ++path_head_;
            } else {
                rx_ += (dx / dist) * kSpeed * dt;
                ry_ += (dy / dist) * kSpeed * dt;
            }
        } else if (target_kind_ == PendingTarget::RoomNap) {
            target_kind_ = PendingTarget::None;
            takeNap();
        } else if (target_kind_ == PendingTarget::RoomBed) {
            target_kind_ = PendingTarget::None;
            if (realtime_clock_) takeNap();
            else {
                slept_on_time_ = (clock_min_ < static_cast<float>(townCurfewMin())) ? 1 : 0;
                advanceDay();
            }
        } else if (target_kind_ == PendingTarget::RoomExit) {
            target_kind_ = PendingTarget::None;
            exitHouse();
        }
        for (auto& pp : popups_) {
            if (pp.life <= 0.0f) continue;
            pp.life -= dt;
            pp.y -= 26.0f * dt;
        }
        updateHudCache();
        return;
    }

    // Wandering chickens (strictly kept on dry grass/path, never entering water or obstacles!)
    auto chicken_can_stand = [&](float x, float y) {
        const int x0 = static_cast<int>(std::floor(x + 0.12f));
        const int x1 = static_cast<int>(std::floor(x + 0.88f));
        const int y0 = static_cast<int>(std::floor(y + 0.25f));
        const int y1 = static_cast<int>(std::floor(y + 0.92f));
        return tile_ok_for_chicken(tiles_, x0, y0) && tile_ok_for_chicken(tiles_, x1, y0)
            && tile_ok_for_chicken(tiles_, x0, y1) && tile_ok_for_chicken(tiles_, x1, y1);
    };

    for (int i = 0; i < kChickenCount; ++i) {
        Chicken& c = chickens_[i];
        if (c.heart_timer > 0.0f) c.heart_timer = std::max(0.0f, c.heart_timer - dt);
        if (c.wait > 0.0f) {
            c.wait -= dt;
            if (c.wait <= 0.0f) {
                const float base_x = (i == 0) ? 4.3f : 18.5f;
                const float base_y = (i == 0) ? 11.5f : 9.0f;
                bool picked = false;
                for (int tries = 0; tries < 8; ++tries) {
                    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
                    const float cx = base_x + (static_cast<int>(rng_ & 31) - 15) * 0.08f;
                    const float cy = base_y + (static_cast<int>((rng_ >> 5) & 31) - 15) * 0.07f;
                    if (chicken_can_stand(cx, cy)) {
                        c.tx = cx;
                        c.ty = cy;
                        picked = true;
                        break;
                    }
                }
                if (!picked) c.wait = 1.2f;
            }
        } else {
            const float dx = c.tx - c.x, dy = c.ty - c.y;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d < 0.05f) {
                c.wait = 1.6f + (rng_ & 3) * 0.6f;
            } else {
                const float sp = 0.85f * dt;
                const float nx = c.x + (dx / d) * sp;
                const float ny = c.y + (dy / d) * sp;
                if (chicken_can_stand(nx, ny)) {
                    c.x = nx;
                    c.y = ny;
                    c.facing_left = (dx < 0.0f);
                    c.anim += dt * 5.0f;
                } else {
                    c.tx = c.x;
                    c.ty = c.y;
                    c.wait = 1.2f;
                }
            }
        }
    }

    // Wandering dairy cow in the sunny west meadow (strict 2x2 footprint check!)
    {
        if (cow_.heart_timer > 0.0f) cow_.heart_timer = std::max(0.0f, cow_.heart_timer - dt);
        if (cow_.wait > 0.0f) {
            cow_.wait -= dt;
            if (cow_.wait <= 0.0f) {
                rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
                const float cx = 3.8f + (static_cast<int>(rng_ & 15) - 7) * 0.12f;
                const float cy = 12.2f + (static_cast<int>((rng_ >> 4) & 15) - 7) * 0.10f;
                const int x0 = static_cast<int>(std::floor(cx + 0.1f));
                const int x1 = static_cast<int>(std::floor(cx + 1.8f));
                const int y0 = static_cast<int>(std::floor(cy + 0.5f));
                const int y1 = static_cast<int>(std::floor(cy + 1.8f));
                if (x0 >= 3 && x1 <= 5 && y0 >= 11 && y1 <= 15 &&
                    tile_ok_for_chicken(tiles_, x0, y0) && tile_ok_for_chicken(tiles_, x1, y1)) {
                    cow_.tx = cx; cow_.ty = cy;
                } else {
                    cow_.wait = 1.6f;
                }
            }
        } else {
            const float dx = cow_.tx - cow_.x, dy = cow_.ty - cow_.y;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d < 0.06f) {
                cow_.wait = 2.4f + (rng_ & 3) * 0.8f;
            } else {
                const float sp = 0.55f * dt;
                cow_.x += (dx / d) * sp;
                cow_.y += (dy / d) * sp;
                cow_.facing_left = (dx < 0.0f);
                cow_.anim += dt * 3.8f;
            }
        }
    }

    // Wandering ginger cat (left porch path) and golden dog (right path near shipping bin)
    auto step_pet = [&](Chicken& p, float xmin, float xmax) {
        if (p.heart_timer > 0.0f) p.heart_timer = std::max(0.0f, p.heart_timer - dt);
        if (p.wait > 0.0f) {
            p.wait -= dt;
            if (p.wait <= 0.0f) {
                rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
                p.tx = xmin + (static_cast<float>(rng_ & 255) / 255.0f) * (xmax - xmin);
                p.ty = 8.9f;
            }
        } else {
            const float dx = p.tx - p.x;
            if (std::fabs(dx) < 0.05f) {
                p.wait = 2.6f + (rng_ & 3) * 0.9f;
            } else {
                const float sp = 0.95f * dt;
                p.x += (dx > 0.0f ? sp : -sp);
                p.facing_left = (dx < 0.0f);
                p.anim += dt * 4.5f;
            }
        }
    };
    step_pet(cat_, 8.5f, 10.4f);
    step_pet(dog_, 14.5f, 16.5f);
    auto step_roam = [&](Chicken& a, float xmin, float xmax, float ymin, float ymax, float spd) {
        if (a.heart_timer > 0.0f) a.heart_timer = std::max(0.0f, a.heart_timer - dt);
        if (a.wait > 0.0f) {
            a.wait -= dt;
            if (a.wait <= 0.0f) {
                rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
                a.tx = xmin + (static_cast<float>(rng_ & 255) / 255.0f) * (xmax - xmin);
                a.ty = ymin + (static_cast<float>((rng_ >> 8) & 255) / 255.0f) * (ymax - ymin);
            }
        } else {
            const float dx = a.tx - a.x, dy = a.ty - a.y;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d < 0.06f) { a.wait = 2.0f + (rng_ & 3) * 0.7f; }
            else {
                a.x += (dx / d) * spd * dt;
                a.y += (dy / d) * spd * dt;
                a.facing_left = (dx < 0.0f);
                a.anim += dt * 4.2f;
            }
        }
    };
    if (duck_owned_) step_roam(duck_, 16.3f, 17.0f, 11.4f, 14.2f, 0.75f);
    if (rabbit_owned_) step_roam(rabbit_, 3.6f, 5.4f, 13.8f, 15.8f, 1.05f);
    if (pasture_mask_ & 1u) step_roam(sheep_, 13.0f, 16.8f, 18.2f, 21.0f, 0.55f);
    if (pasture_mask_ & 2u) step_roam(goat_, 8.5f, 12.4f, 18.2f, 21.0f, 0.60f);
    if (pasture_mask_ & 4u) step_roam(pig_, 4.0f, 8.0f, 18.2f, 21.0f, 0.58f);
    if (pasture_mask_ & 8u) step_roam(horse_, 18.8f, 21.6f, 7.6f, 9.0f, 1.0f);

    if (path_head_ < path_len_) {
        const int nx = path_x_[path_head_];
        const int ny = path_y_[path_head_];
        const float dx = static_cast<float>(nx) - px_;
        const float dy = static_cast<float>(ny) - py_;
        const float dist = std::sqrt(dx * dx + dy * dy);
        const float kSpeed = ((pasture_mask_ & 8u) ? 6.2f : 4.6f); // Horse gives real +35% speed!
        walk_anim_ += dt * 7.5f;
        if (std::fabs(dx) > std::fabs(dy)) dir_ = (dx > 0) ? 2 : 3;
        else dir_ = (dy > 0) ? 0 : 1;

        if (dist <= kSpeed * dt) {
            px_ = static_cast<float>(nx);
            py_ = static_cast<float>(ny);
            player_tx_ = nx;
            player_ty_ = ny;
            if (player_tx_ <= 29) returning_from_town_ = false;
            ++path_head_;
        } else {
            px_ += (dx / dist) * kSpeed * dt;
            py_ += (dy / dist) * kSpeed * dt;
        }
    } else if (target_kind_ != PendingTarget::None) {
        const PendingTarget tk = target_kind_;
        target_kind_ = PendingTarget::None;
        if (tk == PendingTarget::Tile) {
            if (std::abs(target_tx_ - player_tx_) + std::abs(target_ty_ - player_ty_) <= 1) {
                interactTile(target_tx_, target_ty_);
            }
        } else if (tk == PendingTarget::Chicken) {
            interactChicken(target_tx_);
        } else if (tk == PendingTarget::Cow) {
            interactCow();
        } else if (tk == PendingTarget::Egg) {
            pickupEgg(target_tx_);
        } else if (tk == PendingTarget::ToTown) {
            beginSceneFade(FadeAction::ToTown);
        } else if (tk == PendingTarget::ToMine) {
            enterMine();
        } else if (tk == PendingTarget::DoorToNap || tk == PendingTarget::DoorToSleep) {
            enterHouse();
            int plen = 0;
            if (findPathRoom(room_tx_, room_ty_, 6, 5, plen)) {
                target_kind_ = (tk == PendingTarget::DoorToNap) ? PendingTarget::RoomNap : PendingTarget::RoomBed;
            }
        }
    } else if (!returning_from_town_ && fade_phase_ == FadePhase::None && player_tx_ >= 31 && player_ty_ == 9) {
        // Walking straight out past the east road exit seamlessly transitions to Pelican Town!
        beginSceneFade(FadeAction::ToTown);
    }

    const float target_cx = (px_ + 0.5f) * kTilePx;
    const float target_cy = (py_ + 0.5f) * kTilePx;
    const float lerp = std::min(1.0f, dt * 8.0f);
    cam_x_ += (target_cx - cam_x_) * lerp;
    cam_y_ += (target_cy - cam_y_) * lerp;
    const float half_w = kScreenW * 0.5f, half_h = kScreenH * 0.5f;
    cam_x_ = std::clamp(cam_x_, half_w, kMapW * kTilePx - half_w);
    cam_y_ = std::clamp(cam_y_, half_h, kMapH * kTilePx - half_h);

    for (auto& pt : particles_) {
        if (pt.life <= 0.0f) continue;
        pt.life -= dt;
        pt.x += pt.vx * dt;
        pt.y += pt.vy * dt;
        pt.vy += 120.0f * dt;
    }
    for (auto& pp : popups_) {
        if (pp.life <= 0.0f) continue;
        pp.life -= dt;
        pp.y -= 26.0f * dt;
    }
    updateHudCache();
}

int FarmWorld::soilBitmask(int tx, int ty) const
{
    auto is_tilled = [&](int x, int y) {
        if (x < 0 || x >= kMapW || y < 0 || y >= kMapH) return false;
        const FarmTile& t = tiles_[y * kMapW + x];
        return t.kind == static_cast<uint8_t>(TileKind::Soil) && tileWet(t) > 0;
    };
    int m = 0;
    if (is_tilled(tx, ty - 1)) m |= 1; // N
    if (is_tilled(tx + 1, ty)) m |= 2; // E
    if (is_tilled(tx, ty + 1)) m |= 4; // S
    if (is_tilled(tx - 1, ty)) m |= 8; // W
    return m;
}

int FarmWorld::soilAreaMask(int tx, int ty) const
{
    auto is_soil_area = [&](int x, int y) {
        if (x < 0 || x >= kMapW || y < 0 || y >= kMapH) return false;
        const FarmTile& t = tiles_[y * kMapW + x];
        const auto k = static_cast<TileKind>(t.kind);
        if (k == TileKind::Soil) return true;
        if (k == TileKind::Weed || k == TileKind::Twig || k == TileKind::Stone || k == TileKind::TallGrass) {
            return (t.stage & 1u) != 0;
        }
        return false;
    };
    int m = 0;
    if (is_soil_area(tx, ty - 1)) m |= 1; // N
    if (is_soil_area(tx + 1, ty)) m |= 2; // E
    if (is_soil_area(tx, ty + 1)) m |= 4; // S
    if (is_soil_area(tx - 1, ty)) m |= 8; // W
    return m;
}

void FarmWorld::ensureShadeCache(uint8_t shade, uint8_t season) const
{
    if (cached_shade_ == shade && cached_season_ == season) return;
    cached_shade_ = shade;
    cached_season_ = season;
#ifdef HAS_MOONLIGHT_ASSETS
    const int keep = 256 - shade;
    for (int r = 0; r < 32; ++r)
        shade_r_[r] = static_cast<uint16_t>(std::min(31, (r * keep) >> 8) << 11);
    for (int g = 0; g < 64; ++g)
        shade_g_[g] = static_cast<uint16_t>(std::min(63, (g * (keep + (shade >> 4))) >> 8) << 5);
    for (int b = 0; b < 32; ++b)
        shade_b_[b] = static_cast<uint16_t>(std::min(31, (b * (keep + (shade >> 2))) >> 8));

    auto shade_copy = [&](const uint16_t* src, uint16_t* dst, int count) {
        if (shade == 0) {
            std::memcpy(dst, src, static_cast<size_t>(count) * sizeof(uint16_t));
            return;
        }
        for (int p = 0; p < count; ++p) {
            const uint16_t be = src[p];
            if (be == kTransparentBe) { dst[p] = kTransparentBe; continue; }
            const uint16_t c = static_cast<uint16_t>((be >> 8) | (be << 8));
            const uint16_t o = static_cast<uint16_t>(shade_r_[c >> 11] | shade_g_[(c >> 5) & 63u] | shade_b_[c & 31u]);
            dst[p] = static_cast<uint16_t>((o >> 8) | (o << 8));
        }
    };
    const uint8_t s = static_cast<uint8_t>(season % 4);
    const uint16_t* sterr = mv_assets::kSeasonTerrain16 + s * (8 * 256);
    for (int i = 0; i < 8; ++i)
        shade_copy(sterr + i * 256, shaded_[i], 256);
    const uint16_t* shoe_d = mv_assets::kSeasonHoeDry16 + s * (16 * 256);
    const uint16_t* shoe_w = mv_assets::kSeasonHoeWet16 + s * (16 * 256);
    for (int m = 0; m < 16; ++m) {
        shade_copy(shoe_d + m * 256, shaded_hoe_dry_[m], 256);
        shade_copy(shoe_w + m * 256, shaded_hoe_wet_[m], 256);
    }
    if (shaded_soil_edge_) {
        shade_copy(mv_assets::kSeasonSoilEdge16 + s * (16 * 256), shaded_soil_edge_, 16 * 256);
    }
    if (shaded_house_) shade_copy(mv_assets::kHouse, shaded_house_, mv_assets::kHouseW * mv_assets::kHouseH);
    const uint16_t* stree = mv_assets::kSeasonTree + s * (mv_assets::kTreeW * mv_assets::kTreeH);
    if (shaded_tree_)  shade_copy(stree, shaded_tree_, mv_assets::kTreeW * mv_assets::kTreeH);
    if (shaded_maple_) shade_copy(mv_assets::kSeasonMaple + s * (mv_assets::kTreeW * mv_assets::kTreeH), shaded_maple_, mv_assets::kTreeW * mv_assets::kTreeH);
    if (shaded_pine_)  shade_copy(mv_assets::kSeasonPine + s * (mv_assets::kTreeW * mv_assets::kTreeH), shaded_pine_, mv_assets::kTreeW * mv_assets::kTreeH);
    if (shaded_stump_) shade_copy(mv_assets::kSeasonStump + s * (16 * 32), shaded_stump_, 16 * 32);
    // Half-shade outdoor buildings in PSRAM so dusk/night rendering skips per-pixel Flash LUT!
    {
        const uint8_t hsh = static_cast<uint8_t>(shade >> 1);
        if (hsh == 0) {
            if (shaded_coop_)      std::memcpy(shaded_coop_,      mv_assets::kCoop,     mv_assets::kCoopW * mv_assets::kCoopH * 2);
            if (shaded_silo_)      std::memcpy(shaded_silo_,      mv_assets::kSilo,     mv_assets::kSiloW * mv_assets::kSiloH * 2);
            if (shaded_gh_broken_) std::memcpy(shaded_gh_broken_, mv_assets::kGhBroken, mv_assets::kGhExtW * mv_assets::kGhBrokenH * 2);
            if (shaded_gh_fixed_)  std::memcpy(shaded_gh_fixed_,  mv_assets::kGhFixed,  mv_assets::kGhExtW * mv_assets::kGhFixedH * 2);
            if (shaded_mine_arch_) std::memcpy(shaded_mine_arch_, mv_assets::kMineArch, mv_assets::kMineArchW * mv_assets::kMineArchH * 2);
        } else {
            const int hkeep = 256 - hsh;
            uint16_t hr[32], hg[64], hb[32];
            for (int r = 0; r < 32; ++r) hr[r] = static_cast<uint16_t>(std::min(31, (r * hkeep) >> 8) << 11);
            for (int g = 0; g < 64; ++g) hg[g] = static_cast<uint16_t>(std::min(63, (g * (hkeep + (hsh >> 4))) >> 8) << 5);
            for (int b = 0; b < 32; ++b) hb[b] = static_cast<uint16_t>(std::min(31, (b * (hkeep + (hsh >> 2))) >> 8));
            auto hcopy = [&](const uint16_t* src, uint16_t* dst, int cnt) {
                if (!dst) return;
                for (int p = 0; p < cnt; ++p) {
                    const uint16_t be = src[p];
                    if (be == kTransparentBe) { dst[p] = kTransparentBe; continue; }
                    const uint16_t c = static_cast<uint16_t>((be >> 8) | (be << 8));
                    const uint16_t o = static_cast<uint16_t>(hr[c >> 11] | hg[(c >> 5) & 63u] | hb[c & 31u]);
                    dst[p] = static_cast<uint16_t>((o >> 8) | (o << 8));
                }
            };
            hcopy(mv_assets::kCoop,     shaded_coop_,      mv_assets::kCoopW * mv_assets::kCoopH);
            hcopy(mv_assets::kSilo,     shaded_silo_,      mv_assets::kSiloW * mv_assets::kSiloH);
            hcopy(mv_assets::kGhBroken, shaded_gh_broken_, mv_assets::kGhExtW * mv_assets::kGhBrokenH);
            hcopy(mv_assets::kGhFixed,  shaded_gh_fixed_,  mv_assets::kGhExtW * mv_assets::kGhFixedH);
            hcopy(mv_assets::kMineArch, shaded_mine_arch_, mv_assets::kMineArchW * mv_assets::kMineArchH);
            if (shaded_debris_) {
                hcopy(mv_assets::kWeeds,  shaded_debris_ + 0 * 256, 4 * 256);
                hcopy(mv_assets::kTwigs,  shaded_debris_ + 4 * 256, 2 * 256);
                hcopy(mv_assets::kStones, shaded_debris_ + 6 * 256, 2 * 256);
                hcopy(mv_assets::kGrassTufts + s * (2 * mv_assets::kGrassTuftW * mv_assets::kGrassTuftH),
                      shaded_debris_ + 8 * 256, 2 * mv_assets::kGrassTuftW * mv_assets::kGrassTuftH);
            }
        }
    }
    if (shade == 0 && shaded_debris_) {
        std::memcpy(shaded_debris_ + 0 * 256, mv_assets::kWeeds,  4 * 256 * 2);
        std::memcpy(shaded_debris_ + 4 * 256, mv_assets::kTwigs,  2 * 256 * 2);
        std::memcpy(shaded_debris_ + 6 * 256, mv_assets::kStones, 2 * 256 * 2);
        std::memcpy(shaded_debris_ + 8 * 256,
                    mv_assets::kGrassTufts + s * (2 * mv_assets::kGrassTuftW * mv_assets::kGrassTuftH),
                    2 * mv_assets::kGrassTuftW * mv_assets::kGrassTuftH * 2);
    }
    if (shaded_crops_) shade_copy(mv_assets::kCrops, shaded_crops_, mv_assets::kCropFrames * 16 * 32);
    if (shaded_props_) {
        shade_copy(mv_assets::kFence,     shaded_props_ + 0 * 512, 512);
        shade_copy(mv_assets::kScarecrow, shaded_props_ + 1 * 512, 512);
        shade_copy(mv_assets::kSeedCrate, shaded_props_ + 2 * 512, 512);
        shade_copy(mv_assets::kShipBin,   shaded_props_ + 3 * 512, 1024);
    }
    if (shaded_cow_) {
        shade_copy(mv_assets::kCow, shaded_cow_, 4 * 32 * 32);
    }
    if (shaded_cat_) {
        shade_copy(mv_assets::kCat, shaded_cat_, 3 * 32 * 32);
    }
    if (shaded_dog_) {
        shade_copy(mv_assets::kDog, shaded_dog_, 3 * 32 * 32);
    }
    if (shaded_chick_breeds_) shade_copy(mv_assets::kChickenBreeds, shaded_chick_breeds_, 4 * 4 * 16 * 16);
    if (shaded_duck_)         shade_copy(mv_assets::kDuck, shaded_duck_, 4 * 16 * 16);
    if (shaded_rabbit_)       shade_copy(mv_assets::kRabbit, shaded_rabbit_, 4 * 16 * 16);
    if (shaded_cow_brown_)    shade_copy(mv_assets::kCowBrown, shaded_cow_brown_, 4 * 32 * 32);
    if (shaded_sheep_)        shade_copy(mv_assets::kSheep, shaded_sheep_, 4 * 32 * 32);
    if (shaded_goat_)         shade_copy(mv_assets::kGoat, shaded_goat_, 4 * 32 * 32);
    if (shaded_pig_)          shade_copy(mv_assets::kPig, shaded_pig_, 4 * 32 * 32);
    if (shaded_horse_)        shade_copy(mv_assets::kHorse, shaded_horse_, 3 * 32 * 32);
    if (shaded_town_)         shade_copy(mv_assets::kTownBg + s * (mv_assets::kTownW * mv_assets::kTownH), shaded_town_, mv_assets::kTownW * mv_assets::kTownH);
    if (shaded_npcs_)         shade_copy(mv_assets::kTownNpcs, shaded_npcs_, mv_assets::kTownNpcCount * 4 * 16 * 32);
#else
    (void)season;
    constexpr int kCount = static_cast<int>(SpriteId::Count);
    for (int i = 0; i < kCount; ++i) {
        const uint16_t* src = atlas_.pixels(static_cast<SpriteId>(i));
        uint16_t* dst = shaded_[i];
        const uint8_t s = (i == static_cast<int>(SpriteId::WindowNight))
            ? static_cast<uint8_t>(shade >> 2)
            : (i >= static_cast<int>(SpriteId::PlayerDown0) && i <= static_cast<int>(SpriteId::PlayerUp1))
                ? static_cast<uint8_t>(shade >> 1)
                : shade;
        if (s == 0) {
            std::memcpy(dst, src, kSpriteSize * kSpriteSize * sizeof(uint16_t));
            continue;
        }
        for (int p = 0; p < kSpriteSize * kSpriteSize; ++p) {
            const uint16_t c = src[p];
            dst[p] = (c == kTransparentBe) ? kTransparentBe : darken_tint(c, s);
        }
    }
#endif
}

void FarmWorld::blitOpaque2x(uint16_t* dst, int sx, int sy, int sw, int sh,
                             int dx, int dy, const uint16_t* src) const
{
    const int x0 = std::max(sx, dx);
    const int y0 = std::max(sy, dy);
    const int x1 = std::min(sx + sw, dx + kTilePx);
    const int y1 = std::min(sy + sh, dy + kTilePx);
    if (x0 >= x1 || y0 >= y1) return;

    const int rel_x0 = x0 - dx;
    const int rel_x1 = x1 - dx;
    const int pair_end = rel_x1 & ~1;
    int y = y0;
    if ((y - dy) & 1) {
        const uint16_t* srow = src + (((y - dy) >> 1) << 4);
        uint16_t* drow = dst + (y - sy) * sw + (x0 - sx);
        int rx = rel_x0;
        if (rx & 1) { *drow++ = srow[rx >> 1]; ++rx; }
        for (; rx < pair_end; rx += 2) {
            const uint16_t p = srow[rx >> 1];
            drow[0] = p; drow[1] = p; drow += 2;
        }
        if (rx < rel_x1) *drow = srow[rx >> 1];
        ++y;
    }
    for (; y + 1 < y1; y += 2) {
        const uint16_t* srow = src + (((y - dy) >> 1) << 4);
        uint16_t* d0 = dst + (y - sy) * sw + (x0 - sx);
        uint16_t* d1 = d0 + sw;
        int rx = rel_x0;
        if (rx & 1) {
            const uint16_t p = srow[rx >> 1];
            *d0++ = p; *d1++ = p; ++rx;
        }
        if (((reinterpret_cast<uintptr_t>(d0) | static_cast<uintptr_t>(sw * 2)) & 3u) == 0u) {
            uint32_t* p0 = reinterpret_cast<uint32_t*>(d0);
            uint32_t* p1 = reinterpret_cast<uint32_t*>(d1);
            const uint16_t* sp = srow + (rx >> 1);
            for (; rx < pair_end; rx += 2) {
                const uint32_t pv = *sp++;
                const uint32_t dup = pv | (pv << 16);
                *p0++ = dup;
                *p1++ = dup;
            }
            d0 = reinterpret_cast<uint16_t*>(p0);
            d1 = reinterpret_cast<uint16_t*>(p1);
        } else {
            const uint16_t* sp = srow + (rx >> 1);
            for (; rx < pair_end; rx += 2) {
                const uint16_t p = *sp++;
                d0[0] = p; d0[1] = p; d0 += 2;
                d1[0] = p; d1[1] = p; d1 += 2;
            }
        }
        if (rx < rel_x1) {
            const uint16_t p = srow[rx >> 1];
            *d0 = p; *d1 = p;
        }
    }
    if (y < y1) {
        const uint16_t* srow = src + (((y - dy) >> 1) << 4);
        uint16_t* drow = dst + (y - sy) * sw + (x0 - sx);
        int rx = rel_x0;
        if (rx & 1) { *drow++ = srow[rx >> 1]; ++rx; }
        for (; rx < pair_end; rx += 2) {
            const uint16_t p = srow[rx >> 1];
            drow[0] = p; drow[1] = p; drow += 2;
        }
        if (rx < rel_x1) *drow = srow[rx >> 1];
    }
}

void FarmWorld::blitSprite2x(uint16_t* dst, int sx, int sy, int sw, int sh,
                             int dx, int dy, const uint16_t* src, bool flip_x) const
{
    const int x0 = std::max(sx, dx);
    const int y0 = std::max(sy, dy);
    const int x1 = std::min(sx + sw, dx + kTilePx);
    const int y1 = std::min(sy + sh, dy + kTilePx);
    if (x0 >= x1 || y0 >= y1) return;

    const int rel_x0 = x0 - dx;
    const int rel_x1 = x1 - dx;
    for (int y = y0; y < y1; ++y) {
        const uint16_t* srow = src + (((y - dy) >> 1) << 4);
        uint16_t* drow = dst + (y - sy) * sw + (x0 - sx);
        int rx = rel_x0;
        if (rx & 1) {
            const int lpx = rx >> 1;
            const uint16_t c = srow[flip_x ? (15 - lpx) : lpx];
            if (c != kTransparentBe) *drow = c;
            ++drow; ++rx;
        }
        const int pair_end = rel_x1 & ~1;
        for (; rx < pair_end; rx += 2) {
            const int lpx = rx >> 1;
            const uint16_t c = srow[flip_x ? (15 - lpx) : lpx];
            if (c != kTransparentBe) { drow[0] = c; drow[1] = c; }
            drow += 2;
        }
        if (rx < rel_x1) {
            const int lpx = rx >> 1;
            const uint16_t c = srow[flip_x ? (15 - lpx) : lpx];
            if (c != kTransparentBe) *drow = c;
        }
    }
}

#ifdef HAS_MOONLIGHT_ASSETS
void FarmWorld::blitSheet1x(uint16_t* dst, int sx, int sy, int sw, int sh,
                            int dx, int dy, const uint16_t* src, int src_w, int src_h,
                            bool flip_x, uint8_t shade) const
{
    const int x0 = std::max(sx, dx);
    const int y0 = std::max(sy, dy);
    const int x1 = std::min(sx + sw, dx + src_w);
    const int y1 = std::min(sy + sh, dy + src_h);
    if (x0 >= x1 || y0 >= y1) return;

    const int rel_x0 = x0 - dx;
    const int rel_x1 = x1 - dx;
    const bool use_shade = (shade != 0);
    const uint16_t* r_lut = shade_r_;
    const uint16_t* g_lut = shade_g_;
    const uint16_t* b_lut = shade_b_;

    for (int y = y0; y < y1; ++y) {
        const uint16_t* srow = src + (y - dy) * src_w;
        uint16_t* drow = dst + (y - sy) * sw + (x0 - sx);
        if (!flip_x && !use_shade) {
            for (int rx = rel_x0; rx < rel_x1; ++rx) {
                const uint16_t c = srow[rx];
                if (c != kTransparentBe) *drow = c;
                ++drow;
            }
        } else {
            for (int rx = rel_x0; rx < rel_x1; ++rx) {
                const int sxi = flip_x ? (src_w - 1 - rx) : rx;
                uint16_t c = srow[sxi];
                if (c != kTransparentBe) {
                    if (use_shade) {
                        const uint16_t le = static_cast<uint16_t>((c >> 8) | (c << 8));
                        const uint16_t o = static_cast<uint16_t>(r_lut[le >> 11] | g_lut[(le >> 5) & 63u] | b_lut[le & 31u]);
                        c = static_cast<uint16_t>((o >> 8) | (o << 8));
                    }
                    *drow = c;
                }
                ++drow;
            }
        }
    }
}

void FarmWorld::blitSheet2x(uint16_t* dst, int sx, int sy, int sw, int sh,
                            int dx, int dy, const uint16_t* src, int src_w, int src_h,
                            bool flip_x, uint8_t shade) const
{
    const int x0 = std::max(sx, dx);
    const int y0 = std::max(sy, dy);
    const int x1 = std::min(sx + sw, dx + src_w * 2);
    const int y1 = std::min(sy + sh, dy + src_h * 2);
    if (x0 >= x1 || y0 >= y1) return;

    const int rel_x0 = x0 - dx;
    const int rel_x1 = x1 - dx;
    const int pair_end = rel_x1 & ~1;
    const bool use_shade = (shade != 0);
    const uint16_t* r_lut = shade_r_;
    const uint16_t* g_lut = shade_g_;
    const uint16_t* b_lut = shade_b_;

    auto xform = [&](uint16_t be) -> uint16_t {
        if (!use_shade) return be;
        const uint16_t c = static_cast<uint16_t>((be >> 8) | (be << 8));
        const uint16_t o = static_cast<uint16_t>(r_lut[c >> 11] | g_lut[(c >> 5) & 63u] | b_lut[c & 31u]);
        return static_cast<uint16_t>((o >> 8) | (o << 8));
    };

    if (!flip_x && !use_shade) {
        int y = y0;
        if ((y - dy) & 1) {
            const uint16_t* srow = src + ((y - dy) >> 1) * src_w;
            uint16_t* drow = dst + (y - sy) * sw + (x0 - sx);
            int rx = rel_x0;
            if (rx & 1) { const uint16_t c = srow[rx >> 1]; if (c != kTransparentBe) *drow = c; ++drow; ++rx; }
            const uint16_t* sp = srow + (rx >> 1);
            for (; rx < pair_end; rx += 2) { const uint16_t c = *sp++; if (c != kTransparentBe) { drow[0] = c; drow[1] = c; } drow += 2; }
            if (rx < rel_x1) { const uint16_t c = *sp; if (c != kTransparentBe) *drow = c; }
            ++y;
        }
        for (; y + 1 < y1; y += 2) {
            const uint16_t* srow = src + ((y - dy) >> 1) * src_w;
            uint16_t* d0 = dst + (y - sy) * sw + (x0 - sx);
            uint16_t* d1 = d0 + sw;
            int rx = rel_x0;
            if (rx & 1) { const uint16_t c = srow[rx >> 1]; if (c != kTransparentBe) { *d0 = c; *d1 = c; } ++d0; ++d1; ++rx; }
            const uint16_t* sp = srow + (rx >> 1);
            if (((reinterpret_cast<uintptr_t>(d0) | static_cast<uintptr_t>(sw * 2)) & 3u) == 0u) {
                uint32_t* p0 = reinterpret_cast<uint32_t*>(d0);
                uint32_t* p1 = reinterpret_cast<uint32_t*>(d1);
                for (; rx < pair_end; rx += 2) {
                    const uint32_t c = *sp++;
                    if (c != kTransparentBe) {
                        const uint32_t dup = c | (c << 16);
                        *p0 = dup;
                        *p1 = dup;
                    }
                    ++p0; ++p1;
                }
                d0 = reinterpret_cast<uint16_t*>(p0);
                d1 = reinterpret_cast<uint16_t*>(p1);
            } else {
                for (; rx < pair_end; rx += 2) {
                    const uint16_t c = *sp++;
                    if (c != kTransparentBe) { d0[0] = c; d0[1] = c; d1[0] = c; d1[1] = c; }
                    d0 += 2; d1 += 2;
                }
            }
            if (rx < rel_x1) { const uint16_t c = *sp; if (c != kTransparentBe) { *d0 = c; *d1 = c; } }
        }
        if (y < y1) {
            const uint16_t* srow = src + ((y - dy) >> 1) * src_w;
            uint16_t* drow = dst + (y - sy) * sw + (x0 - sx);
            int rx = rel_x0;
            if (rx & 1) { const uint16_t c = srow[rx >> 1]; if (c != kTransparentBe) *drow = c; ++drow; ++rx; }
            const uint16_t* sp = srow + (rx >> 1);
            for (; rx < pair_end; rx += 2) { const uint16_t c = *sp++; if (c != kTransparentBe) { drow[0] = c; drow[1] = c; } drow += 2; }
            if (rx < rel_x1) { const uint16_t c = *sp; if (c != kTransparentBe) *drow = c; }
        }
        return;
    }

    for (int y = y0; y < y1; ++y) {
        const uint16_t* srow = src + ((y - dy) >> 1) * src_w;
        uint16_t* drow = dst + (y - sy) * sw + (x0 - sx);
        int rx = rel_x0;
        if (!flip_x) {
            if (rx & 1) {
                const uint16_t c = srow[rx >> 1];
                if (c != kTransparentBe) *drow = xform(c);
                ++drow; ++rx;
            }
            const uint16_t* sp = srow + (rx >> 1);
            if (!use_shade) {
                const bool aligned32 = ((reinterpret_cast<uintptr_t>(drow) & 3u) == 0u);
                if (aligned32) {
                    uint32_t* d32 = reinterpret_cast<uint32_t*>(drow);
                    for (; rx < pair_end; rx += 2) {
                        const uint32_t c = *sp++;
                        if (c != kTransparentBe) *d32 = c | (c << 16);
                        ++d32;
                    }
                    drow = reinterpret_cast<uint16_t*>(d32);
                } else {
                    for (; rx < pair_end; rx += 2) {
                        const uint16_t c = *sp++;
                        if (c != kTransparentBe) { drow[0] = c; drow[1] = c; }
                        drow += 2;
                    }
                }
            } else {
                for (; rx < pair_end; rx += 2) {
                    const uint16_t c = *sp++;
                    if (c != kTransparentBe) {
                        const uint16_t oc = xform(c);
                        drow[0] = oc; drow[1] = oc;
                    }
                    drow += 2;
                }
            }
            if (rx < rel_x1) {
                const uint16_t c = *sp;
                if (c != kTransparentBe) *drow = xform(c);
            }
        } else {
            if (rx & 1) {
                const uint16_t c = srow[src_w - 1 - (rx >> 1)];
                if (c != kTransparentBe) *drow = xform(c);
                ++drow; ++rx;
            }
            const uint16_t* sp = srow + (src_w - 1 - (rx >> 1));
            for (; rx < pair_end; rx += 2) {
                const uint16_t c = *sp--;
                if (c != kTransparentBe) {
                    const uint16_t oc = xform(c);
                    drow[0] = oc; drow[1] = oc;
                }
                drow += 2;
            }
            if (rx < rel_x1) {
                const uint16_t c = *sp;
                if (c != kTransparentBe) *drow = xform(c);
            }
        }
    }
}
#endif

void FarmWorld::renderStrip(const raw_hw::StripGeom& g, uint16_t* dst) const
{
    const int sx = g.x0, sy = g.y0, sw = g.w, sh = g.h;
    const int strip_end = sy + sh;
    const int x_end = sx + sw;

    // Cozy Starry Stardew Boot Loading Cutscene (bridges Wi-Fi, SNTP & Open-Meteo sync!)
    if (boot_splash_) {
        // 1. Twilight gradient sky -> warm dawn horizon + layered emerald hills
        for (int y = sy; y < strip_end; ++y) {
            uint16_t row_col = 0;
            if (y < 236) {
                const int t = (y * 256) / 236;
                const int r = 14 + ((t * 48) >> 8);
                const int g_c = 22 + ((t * 50) >> 8);
                const int b = 58 + ((t * 62) >> 8);
                row_col = rgb565be(r, g_c, b);
            } else if (y < 332) {
                const int t = ((y - 236) * 256) / 96;
                const int r = 62 + ((t * 150) >> 8);
                const int g_c = 72 + ((t * 66) >> 8);
                const int b = 120 - ((t * 44) >> 8);
                row_col = rgb565be(r, g_c, b);
            } else {
                const int r = (y < 372) ? 46 : 30;
                const int g_c = (y < 372) ? 98 : 72;
                const int b = (y < 372) ? 44 : 36;
                row_col = rgb565be(r, g_c, b);
            }
            uint16_t* drow = dst + (y - sy) * sw;
            for (int x = 0; x < sw; ++x) drow[x] = row_col;
        }
        // Subtle gentle hill curve between sky and meadow!
        if (strip_end > 312 && sy < 350) {
            for (int x = sx; x < x_end; ++x) {
                const int dx = x - 234;
                const int crest = 324 + (dx * dx) / 2600;
                if (crest < strip_end && 332 > sy) {
                    const int y0 = std::max(sy, crest), y1 = std::min(strip_end, 336);
                    for (int y = y0; y < y1; ++y) {
                        dst[(y - sy) * sw + (x - sx)] = rgb565be(56, 118, 52);
                    }
                }
            }
        }
        // 2. Twinkling stars + golden crescent moon
        for (int i = 0; i < 28; ++i) {
            const int st_x = (i * 97 + 41) % 440 + 14;
            const int st_y = (i * 61 + 29) % 210 + 18;
            if (st_y + 4 <= sy || st_y >= strip_end || st_x + 4 <= sx || st_x >= x_end) continue;
            const bool tw = ((static_cast<int>(time_sec_ * 3.0f) + i * 5) & 3) == 0;
            const uint16_t sc = tw ? rgb565be(255, 250, 210) : rgb565be(196, 218, 252);
            hud::fillRectInStrip(dst, sx, sy, sw, sh, st_x, st_y, tw ? 3 : 2, tw ? 3 : 2, sc);
        }
        // Crescent moon at (132, 88)
        if (strip_end > 62 && sy < 116) {
            const int mx = 132, my = 88;
            for (int y = std::max(sy, my - 22); y < std::min(strip_end, my + 22); ++y) {
                for (int x = std::max(sx, mx - 22); x < std::min(x_end, mx + 22); ++x) {
                    const int d0 = (x - mx) * (x - mx) + (y - my) * (y - my);
                    const int d1 = (x - (mx + 9)) * (x - (mx + 9)) + (y - (my - 5)) * (y - (my - 5));
                    if (d0 <= 360 && d1 >= 270) dst[(y - sy) * sw + (x - sx)] = rgb565be(255, 236, 152);
                }
            }
        }
        // 3. Cute hero title ("<Farm> Farm" or "Pocket Farm") + wood subtitle banner
        char title[24];
        std::snprintf(title, sizeof(title), "%s Farm", farm_name_[0] ? farm_name_ : "Pocket");
        const int tw_t = hud::measureStardewText(title, 3);
        const int t_scale = (tw_t <= 360) ? 3 : 2;
        const int tw_f = hud::measureStardewText(title, t_scale);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 234 - tw_f / 2, 122, t_scale, title,
                                    rgb565be(255, 224, 96), true, rgb565be(78, 35, 11));
        const char* sub_t = "Stardew on Your Wrist";
        const int sw_t = hud::measureStardewText(sub_t, 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 234 - sw_t / 2, 180, 1, sub_t,
                                    rgb565be(246, 222, 178), true, rgb565be(32, 22, 42));

        // 4. Live Farmer & Pet walking together along the dawn meadow hill!
#ifdef HAS_MOONLIGHT_ASSETS
        const int wf = 4 + (static_cast<int>(time_sec_ * 5.0f) & 1);
        const int pf = 1 + (static_cast<int>(time_sec_ * 4.0f) & 1);
        const int bob_y = (static_cast<int>(time_sec_ * 5.0f) & 1) ? -2 : 0;
        const uint16_t* f_src = (custom_farmer_ ? custom_farmer_ : mv_assets::kFarmer) + wf * (16 * 32);
        blitSheet2x(dst, sx, sy, sw, sh, 198, 266 + bob_y, f_src, 16, 32, false, 0);
        if (pet_choice_ == 0 || pet_choice_ == 2) {
            blitSheet2x(dst, sx, sy, sw, sh, 134, 274 - bob_y, mv_assets::kCat + pf * 1024, 32, 32, false, 0);
        }
        if (pet_choice_ == 1 || pet_choice_ == 2) {
            blitSheet2x(dst, sx, sy, sw, sh, 250, 274 - bob_y, mv_assets::kDog + pf * 1024, 32, 32, false, 0);
        }
#endif

        // 5. Cozy wood progress card with golden bar + live Wi-Fi / SNTP / Weather stage!
        constexpr int bx = 88, by = 338, bw = 292, bh = 58;
        if (sy < by + bh && strip_end > by) {
            const uint16_t ol = rgb565be(78, 35, 11), mid = rgb565be(174, 94, 35), pa = rgb565be(246, 214, 156);
            hud::fillRectInStrip(dst, sx, sy, sw, sh, bx, by, bw, bh, ol);
            hud::fillRectInStrip(dst, sx, sy, sw, sh, bx + 2, by + 2, bw - 4, bh - 4, mid);
            hud::fillRectInStrip(dst, sx, sy, sw, sh, bx + 4, by + 4, bw - 8, bh - 8, pa);
            // Golden progress bar track
            const int px_b = bx + 20, py_b = by + 13, pw_b = bw - 40, ph_b = 12;
            hud::fillRectInStrip(dst, sx, sy, sw, sh, px_b, py_b, pw_b, ph_b, rgb565be(78, 42, 18));
            const int fill_w = std::clamp(static_cast<int>(boot_prog_ * (pw_b - 4)), 4, pw_b - 4);
            hud::fillRectInStrip(dst, sx, sy, sw, sh, px_b + 2, py_b + 2, fill_w, ph_b - 4, rgb565be(246, 192, 48));
            hud::fillRectInStrip(dst, sx, sy, sw, sh, px_b + 2, py_b + 2, fill_w, 3, rgb565be(255, 240, 148));
            char msg_buf[40];
            if (boot_stage_ >= 3 && weather_valid_) {
                std::snprintf(msg_buf, sizeof(msg_buf), "%s %dC - Ready!",
                              kCityNames[city_idx_ % kCityCount], static_cast<int>(std::lround(weather_temp_c_)));
            } else {
                std::snprintf(msg_buf, sizeof(msg_buf), "%s", boot_msg_);
            }
            const int mw = hud::measureStardewText(msg_buf, 1);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 234 - mw / 2, by + 31, 1, msg_buf,
                                        rgb565be(64, 26, 10), true, rgb565be(252, 236, 198));
        }
        const int sk_w = hud::measureStardewText("Tap to skip", 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 234 - sk_w / 2, 408, 1, "Tap to skip",
                                    rgb565be(220, 238, 206), true, rgb565be(22, 48, 24));
        return;
    }

    uint8_t shade = raining_ ? 34 : 0;
    const float dusk_start = static_cast<float>(sunset_min_ - 30);
    const float sunrise_f = static_cast<float>(sunrise_min_);
    if (clock_min_ > dusk_start) {
        shade = static_cast<uint8_t>(std::min(122, shade + static_cast<int>((clock_min_ - dusk_start) * 0.34f)));
    } else if (clock_min_ < sunrise_f) {
        shade = static_cast<uint8_t>(std::min(80, shade + static_cast<int>((sunrise_f - clock_min_) * 0.7f)));
    }
    const uint8_t season = currentSeason();
    ensureShadeCache(shade, season);
    const bool night_lamp = (clock_min_ > static_cast<float>(sunset_min_) || clock_min_ < sunrise_f);

    const int cam_left = static_cast<int>(cam_x_ - kScreenW * 0.5f);
    const int cam_top  = static_cast<int>(cam_y_ - kScreenH * 0.5f);

#ifdef HAS_MOONLIGHT_ASSETS
    if (in_house_) {
        // Warm cozy espresso-dark void surround + Stardew Farmhouse Interior!
        const uint16_t room_bg = rgb565be(26, 18, 14);
        hud::fillRectInStrip(dst, sx, sy, sw, sh, sx, sy, sw, sh, room_bg);
        blitSheet2x(dst, sx, sy, sw, sh, kRoomOx, kRoomOy, mv_assets::kInterior,
                    mv_assets::kInteriorW, mv_assets::kInteriorH, false, 0);

        // Cozy animated fireplace ember glow!
        const int fire_x = kRoomOx + (7 * 16 + 10) * 2;
        const int fire_y = kRoomOy + 34 * 2;
        const int flicker = (static_cast<int>(time_sec_ * 8.0f) & 3);
        hud::fillRectInStrip(dst, sx, sy, sw, sh, fire_x, fire_y, 24, 14, rgb565be(228, 96, 28));
        hud::fillRectInStrip(dst, sx, sy, sw, sh, fire_x + 4 + flicker, fire_y + 2, 12 - flicker, 8, rgb565be(255, 198, 56));
        hud::fillRectInStrip(dst, sx, sy, sw, sh, fire_x + 8, fire_y + 4, 6, 4, rgb565be(255, 242, 168));

        // Farmer indoors
        const bool walking = (path_head_ < path_len_);
        const int step = walking ? (static_cast<int>(walk_anim_) & 1) : 0;
        int fi = 0;
        bool flip_x = false;
        if (dir_ == 0) fi = step ? 1 : 0;
        else if (dir_ == 1) fi = step ? 3 : 2;
        else if (dir_ == 2) fi = step ? 5 : 4;
        else { fi = step ? 5 : 4; flip_x = true; }
        const int pdx = kRoomOx + static_cast<int>(rx_ * kTilePx);
        const int pdy = kRoomOy + static_cast<int>((ry_ - 1.0f) * kTilePx) + 2;
        const uint16_t* f_src = (custom_farmer_ ? custom_farmer_ : mv_assets::kFarmer) + fi * (16 * 32);
        blitSheet2x(dst, sx, sy, sw, sh, pdx, pdy, f_src, 16, 32, flip_x, 0);
        if (rest_timer_ > 0.0f) {
            const int lift = static_cast<int>(time_sec_ * 14.0f) % 14;
            const uint16_t wcol = (rest_kind_ == 2) ? rgb565be(255, 224, 96) : rgb565be(244, 248, 255);
            hud::fillRectInStrip(dst, sx, sy, sw, sh, pdx + 12, pdy - 6 - lift, 4, 4, wcol);
            hud::fillRectInStrip(dst, sx, sy, sw, sh, pdx + 20, pdy - 12 - (lift / 2), 3, 3, wcol);
        }

        for (const auto& pp : popups_) {
            if (pp.life <= 0.0f) continue;
            const int tw = hud::measureStardewText(pp.text, 1);
            const int px = kRoomOx + static_cast<int>(pp.x) - tw / 2;
            const int py = kRoomOy + static_cast<int>(pp.y);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, px, py, 1, pp.text, pp.color_be);
        }
    } else if (in_coop_) {
        // Real Stardew Chicken Coop interior (coopTiles..png) w/ live Hay Trough & Animals!
        hud::fillRectInStrip(dst, sx, sy, sw, sh, sx, sy, sw, sh, rgb565be(28, 18, 12));
        blitSheet2x(dst, sx, sy, sw, sh, kRoomOx, kRoomOy,
                    mv_assets::kCoopRoom, mv_assets::kCoopRoomW, mv_assets::kCoopRoomH, false, 0);
        // Live golden hay tufts (real coopTiles..png crop) nested inside the metal feeding trough rail!
        for (int h = 0; h < 8; ++h) {
            if (h < coop_trough_) {
                const int hx_t = kRoomOx + 66 + h * 23;
                hud::blitScaledInStrip(dst, sx, sy, sw, sh, hx_t, kRoomOy + 64, 22, 13,
                                       mv_assets::kHayTuft, mv_assets::kHayTuftW, mv_assets::kHayTuftH, kTransparentBe);
            }
        }
        char htxt[28]; std::snprintf(htxt, sizeof(htxt), "HAY:%u  TROUGH:%u/8", static_cast<unsigned>(hay_), static_cast<unsigned>(coop_trough_));
        const int hw = hud::measureStardewText(htxt, 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - hw / 2, kRoomOy + 8, 1, htxt, rgb565be(255, 236, 168), true, rgb565be(64, 34, 14));
        // Draw animals comfortably inside!
        const uint16_t* b0 = (shaded_chick_breeds_ ? shaded_chick_breeds_ : mv_assets::kChickenBreeds) + (chicken_breed_[0] & 3u) * 1024;
        const uint16_t* b1 = (shaded_chick_breeds_ ? shaded_chick_breeds_ : mv_assets::kChickenBreeds) + (chicken_breed_[1] & 3u) * 1024;
        blitSheet2x(dst, sx, sy, sw, sh, kRoomOx + 64, kRoomOy + 128, b0, 16, 16, false, 0);
        blitSheet2x(dst, sx, sy, sw, sh, kRoomOx + 144, kRoomOy + 132, b1, 16, 16, true, 0);
        blitSheet2x(dst, sx, sy, sw, sh, kRoomOx + 216, kRoomOy + 114, cow_breed_ ? mv_assets::kCowBrown : mv_assets::kCow, 32, 32, true, 0);
        blitSheet2x(dst, sx, sy, sw, sh, kRoomOx + static_cast<int>(rx_ * kTilePx), kRoomOy + static_cast<int>((ry_ - 1.0f) * kTilePx) + 2,
                    custom_farmer_ ? custom_farmer_ : mv_assets::kFarmer, 16, 32, false, 0);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kRoomOx + 146, kRoomOy + 231, 1, "OUT", rgb565be(255, 240, 200), true, rgb565be(78, 32, 18));
        for (const auto& pp : popups_) {
            if (pp.life <= 0.0f) continue;
            const int tw = hud::measureStardewText(pp.text, 1);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kRoomOx + static_cast<int>(pp.x) - tw / 2, kRoomOy + static_cast<int>(pp.y), 1, pp.text, pp.color_be);
        }
    } else if (in_mine_) {
        // Real Stardew Cavern Mine Floor with 3 authentic zones (1-39 Earth / 40-79 Ice / 80-120 Lava)!
        const int biome = (mine_floor_ >= 80) ? 2 : (mine_floor_ >= 40 ? 1 : 0);
        const uint16_t bg_col = (biome == 2) ? rgb565be(38, 14, 12)
                              : (biome == 1) ? rgb565be(14, 26, 40) : rgb565be(18, 14, 22);
        hud::fillRectInStrip(dst, sx, sy, sw, sh, sx, sy, sw, sh, bg_col);
        if (biome == 0) {
            blitSheet2x(dst, sx, sy, sw, sh, kRoomOx, kRoomOy,
                        mv_assets::kMineRoom, mv_assets::kMineRoomW, mv_assets::kMineRoomH, false, 0);
        } else {
            const int x0 = std::max(sx, kRoomOx), x1 = std::min(x_end, kRoomOx + mv_assets::kMineRoomW * 2);
            const int y0 = std::max(sy, kRoomOy), y1 = std::min(strip_end, kRoomOy + mv_assets::kMineRoomH * 2);
            for (int yy = y0; yy < y1; ++yy) {
                const int src_y = (yy - kRoomOy) >> 1;
                const uint16_t* srow = mv_assets::kMineRoom + src_y * mv_assets::kMineRoomW;
                uint16_t* drow = dst + (yy - sy) * sw + (x0 - sx);
                for (int xx = x0; xx < x1; ++xx) {
                    const uint16_t be = srow[(xx - kRoomOx) >> 1];
                    if (be == kTransparentBe) { ++drow; continue; }
                    const uint16_t c = static_cast<uint16_t>((be >> 8) | (be << 8));
                    int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
                    if (biome == 1) { r = (r * 3) >> 2; g = std::min(63, g + 4); b = std::min(31, b + 8); }
                    else            { r = std::min(31, r + 9); g = (g * 3) >> 2; b = (b * 2) / 3; }
                    const uint16_t o = static_cast<uint16_t>((r << 11) | (g << 5) | b);
                    *drow++ = static_cast<uint16_t>((o >> 8) | (o << 8));
                }
            }
        }
        const char* ztag = (biome == 2) ? "LAVA" : (biome == 1 ? "ICE" : "EARTH");
        char mhd[28]; std::snprintf(mhd, sizeof(mhd), "FL.%u %s", static_cast<unsigned>(mine_floor_), ztag);
        const int mw = hud::measureStardewText(mhd, 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - mw / 2, kRoomOy + 44, 1, mhd,
                                    (biome == 2) ? rgb565be(255, 186, 108) : (biome == 1 ? rgb565be(168, 232, 255) : rgb565be(255, 232, 118)),
                                    true, rgb565be(28, 18, 24));
        // Real Stardew ore nodes matching floor depth (Copper 1-39 / Iron 40-79 / Gold 80-120)!
        const int ore_tier = biome;
        for (int i = 0; i < 6; ++i) {
            if (!mine_rock_active_[i]) continue;
            const int bx = kRoomOx + mine_rock_tx_[i] * kTilePx, by = kRoomOy + mine_rock_ty_[i] * kTilePx;
            const uint16_t* nsrc = (i & 1) ? mv_assets::kBoulder : (mv_assets::kMineOreNodes + ore_tier * 256);
            blitSheet2x(dst, sx, sy, sw, sh, bx, by, nsrc, 16, 16, false, 0);
        }
        if (mine_ladder_open_) {
            const int lx = kRoomOx + mine_ladder_tx_ * kTilePx, ly = kRoomOy + mine_ladder_ty_ * kTilePx;
            blitSheet2x(dst, sx, sy, sw, sh, lx, ly, mv_assets::kMineLadder,
                        mv_assets::kMineLadderSz, mv_assets::kMineLadderSz, false, 0);
            // Pulsing golden down-arrow above uncovered ladder!
            const int bob = static_cast<int>(std::sin(time_sec_ * 6.0f) * 3.0f);
            for (int r = 0; r <= 4; ++r) {
                hud::fillRectInStrip(dst, sx, sy, sw, sh, lx + 12 + r, ly - 10 + bob + r, 9 - r * 2, 2, rgb565be(255, 234, 88));
            }
        }
        // Animated Zone-Tinted Slimes (Green Earth / Frost Blue / Red Lava) + HP bar!
        for (int i = 0; i < 2; ++i) {
            if (!slimes_[i].alive) continue;
            const int anim = (static_cast<int>(time_sec_ * 5.0f + i) & 1);
            const int sx_m = kRoomOx + static_cast<int>(slimes_[i].x * kTilePx);
            const int sy_m = kRoomOy + static_cast<int>(slimes_[i].y * kTilePx) - anim * 3;
            const uint16_t* sl_src = mv_assets::kGreenSlime + anim * (mv_assets::kSlimeSz * mv_assets::kSlimeSz);
            if (biome == 0) {
                blitSheet2x(dst, sx, sy, sw, sh, sx_m, sy_m, sl_src,
                            mv_assets::kSlimeSz, mv_assets::kSlimeSz, false, 0);
            } else {
                const int sz = mv_assets::kSlimeSz * 2;
                const int x0 = std::max(sx, sx_m), x1 = std::min(x_end, sx_m + sz);
                const int y0 = std::max(sy, sy_m), y1 = std::min(strip_end, sy_m + sz);
                for (int yy = y0; yy < y1; ++yy) {
                    const int src_y = (yy - sy_m) >> 1;
                    uint16_t* drow = dst + (yy - sy) * sw + (x0 - sx);
                    for (int xx = x0; xx < x1; ++xx) {
                        const uint16_t be = sl_src[src_y * mv_assets::kSlimeSz + ((xx - sx_m) >> 1)];
                        if (be == kTransparentBe) { ++drow; continue; }
                        const uint16_t c = static_cast<uint16_t>((be >> 8) | (be << 8));
                        int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
                        const int g32 = g >> 1;
                        if (biome == 1) { r = (r >> 1); g = std::min(63, (g * 3) / 4 + 8); b = std::min(31, g32 + 6); }
                        else            { r = std::min(31, g32 + 5); g = std::min(63, r + 4); b = (b >> 1); }
                        const uint16_t o = static_cast<uint16_t>((r << 11) | (g << 5) | b);
                        *drow++ = static_cast<uint16_t>((o >> 8) | (o << 8));
                    }
                }
            }
            if (slimes_[i].hit_flash > 0.0f) {
                hud::fillRectInStrip(dst, sx, sy, sw, sh, sx_m + 6, sy_m + 8, 20, 14, rgb565be(255, 255, 255));
            }
            const int max_s_hp = ((mine_floor_ >= 80) ? 6 : (mine_floor_ >= 40 ? 4 : 2)) + ((mine_floor_ % 40) / 15);
            if (slimes_[i].hp < max_s_hp) {
                hud::fillRectInStrip(dst, sx, sy, sw, sh, sx_m + 4, sy_m - 6, 24, 4, rgb565be(36, 18, 18));
                hud::fillRectInStrip(dst, sx, sy, sw, sh, sx_m + 5, sy_m - 5, std::max(1, (slimes_[i].hp * 22) / max_s_hp), 2, rgb565be(244, 72, 56));
            }
        }
        // 4-directional walking farmer + live Pickaxe & Steel Sword swing animations!
        const bool m_walk = (mine_goal_ != MineGoal::None) || (std::fabs(mine_tx_ - rx_) + std::fabs(mine_ty_ - ry_) > 0.2f);
        const int m_step = m_walk ? (static_cast<int>(walk_anim_) & 1) : 0;
        int fi = 0; bool flip_x = false;
        if (dir_ == 0) fi = m_step ? 1 : 0;
        else if (dir_ == 1) fi = m_step ? 3 : 2;
        else if (dir_ == 2) fi = m_step ? 5 : 4;
        else { fi = m_step ? 5 : 4; flip_x = true; }
        const int fdx = kRoomOx + static_cast<int>(rx_ * kTilePx);
        const int fdy = kRoomOy + static_cast<int>((ry_ - 1.0f) * kTilePx) + 2;
        const uint16_t* f_src = (custom_farmer_ ? custom_farmer_ : mv_assets::kFarmer) + fi * (16 * 32);
        blitSheet2x(dst, sx, sy, sw, sh, fdx, fdy, f_src, 16, 32, flip_x, mine_iframe_ > 0.0f ? 90 : 0);
        if (tool_swing_timer_ > 0.0f && tool_swing_id_ < mv_assets::kToolIconCount) {
            const int off_x = flip_x ? -20 : 22;
            const int swing_y = (tool_swing_timer_ > 0.12f) ? 6 : 16;
            blitSheet2x(dst, sx, sy, sw, sh, fdx + off_x, fdy + swing_y,
                        mv_assets::kToolIcons + tool_swing_id_ * 256, 16, 16, flip_x, 0);
        }
        if (mine_sword_timer_ > 0.0f) {
            const int soff_x = (dir_ == 3) ? -22 : 20;
            blitSheet2x(dst, sx, sy, sw, sh, fdx + soff_x, fdy + 12,
                        mv_assets::kSword, 16, 16, dir_ == 3, 0);
        }
        // Cavern spark/debris particles!
        for (const auto& pt : particles_) {
            if (pt.life <= 0.0f) continue;
            hud::fillRectInStrip(dst, sx, sy, sw, sh, kRoomOx + static_cast<int>(pt.x) - 2, kRoomOy + static_cast<int>(pt.y) - 2, 4, 4, pt.color_be);
        }
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kRoomOx + 144, kRoomOy + 231, 1, "EXIT", rgb565be(255, 240, 200), true, rgb565be(48, 28, 16));
        for (const auto& pp : popups_) {
            if (pp.life <= 0.0f) continue;
            const int tw = hud::measureStardewText(pp.text, 1);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kRoomOx + static_cast<int>(pp.x) - tw / 2, kRoomOy + static_cast<int>(pp.y), 1, pp.text, pp.color_be);
        }
    } else if (in_greenhouse_) {
        // Sunlit Year-Round 8x6 Greenhouse Interior (GreenHouseInterior..png)!
        hud::fillRectInStrip(dst, sx, sy, sw, sh, sx, sy, sw, sh, rgb565be(38, 64, 48));
        blitSheet2x(dst, sx, sy, sw, sh, kRoomOx, kRoomOy,
                    mv_assets::kGhRoom, mv_assets::kGhRoomW, mv_assets::kGhRoomH, false, 0);
        for (int gy = 0; gy < kGhH; ++gy) {
            for (int gx = 0; gx < kGhW; ++gx) {
                const GhTile& gt = gh_tiles_[gy * kGhW + gx];
                if (gt.crop == 0xFF) continue;
                const int px_g = kRoomOx + (gx + 1) * kTilePx, py_g = kRoomOy + (gy + 1) * kTilePx;
                hud::fillRectInStrip(dst, sx, sy, sw, sh, px_g + 2, py_g + 2, 28, 28, rgb565be(116, 72, 38));
                const uint8_t st = std::min<uint8_t>(3, gt.stage);
                const int ci = std::min<int>(kCropCount - 1, gt.crop);
                const uint16_t* csrc = mv_assets::kCrops + (ci * 4 + st) * (16 * 32);
                blitSheet2x(dst, sx, sy, sw, sh, px_g, py_g - 32, csrc, 16, 32, false, 0);
            }
        }
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kRoomOx + 146, kRoomOy + 231, 1, "OUT", rgb565be(255, 240, 200), true, rgb565be(78, 36, 22));
    } else if (in_town_) {
        constexpr int kTownOy = (kScreenH - mv_assets::kTownH * 2) / 2; // 57
        const int t_left = static_cast<int>(town_cam_x_ - kScreenW * 0.5f);
        const uint16_t edge_bg = (season == 3) ? (night_lamp ? rgb565be(56, 72, 98) : rgb565be(162, 198, 224))
                               : (season == 2) ? (night_lamp ? rgb565be(52, 42, 34) : rgb565be(128, 92, 54))
                                               : (night_lamp ? rgb565be(30, 46, 38) : rgb565be(88, 128, 66));
        hud::fillRectInStrip(dst, sx, sy, sw, sh, sx, sy, sw, sh, edge_bg);
        blitSheet2x(dst, sx, sy, sw, sh, -t_left, kTownOy,
                    shaded_town_ ? shaded_town_ : (mv_assets::kTownBg + season * (mv_assets::kTownW * mv_assets::kTownH)),
                    mv_assets::kTownW, mv_assets::kTownH, false, shaded_town_ ? 0 : shade);

        // Animated fountain water sparkles in Spring/Summer/Fall!
        if (season != 3) {
            const int fx_c = 160 * 2 - t_left;
            const int fy_c = kTownOy + 128 * 2;
            const int sp_t = static_cast<int>(time_sec_ * 6.0f);
            for (int i = 0; i < 6; ++i) {
                const int ox = ((i * 17 + sp_t * 5) % 52) - 26;
                const int oy = ((i * 13 + sp_t * 3) % 18) - 18;
                hud::fillRectInStrip(dst, sx, sy, sw, sh, fx_c + ox, fy_c + oy, 4, 2,
                                     (i & 1) ? rgb565be(232, 248, 255) : rgb565be(128, 212, 255));
            }
        }
        // Glowing warm amber circular street lamp halos after real sunset!
        if (night_lamp) {
            static constexpr int kLampPx[2][2] = {{182, 54}, {306, 104}};
            for (int l = 0; l < 2; ++l) {
                const int lx = kLampPx[l][0] * 2 - t_left;
                const int ly = kTownOy + kLampPx[l][1] * 2;
                const int y0 = std::max(sy, ly - 32), y1 = std::min(strip_end, ly + 32);
                const int x0 = std::max(sx, lx - 32), x1 = std::min(x_end, lx + 32);
                for (int yy = y0; yy < y1; ++yy) {
                    const int dy = yy - ly;
                    uint16_t* row = dst + (yy - sy) * sw + (x0 - sx);
                    for (int xx = x0; xx < x1; ++xx) {
                        const int dx = xx - lx;
                        const int d2 = dx * dx + dy * dy;
                        if (d2 > 1024) { ++row; continue; }
                        const uint16_t be = *row;
                        const uint16_t c = static_cast<uint16_t>((be >> 8) | (be << 8));
                        const int add = (1024 - d2) >> 6; // 0..16
                        const int r = std::min(31, ((c >> 11) & 31) + add);
                        const int g = std::min(63, ((c >> 5) & 63) + add + (add >> 2));
                        const int b = std::min(31, (c & 31) + (add >> 2));
                        const uint16_t o = static_cast<uint16_t>((r << 11) | (g << 5) | b);
                        *row++ = static_cast<uint16_t>((o >> 8) | (o << 8));
                    }
                }
            }
        }
        // Wooden FARM exit signpost on upper-left road shoulder + pulsing road-exit chevrons!
        {
            const int spx = 12 * 2 - t_left;
            const int spy = kTownOy + 102 * 2;
            hud::fillRectInStrip(dst, sx, sy, sw, sh, spx + 20, spy + 18, 6, 20, rgb565be(112, 62, 24));
            hud::fillRectInStrip(dst, sx, sy, sw, sh, spx, spy, 48, 20, rgb565be(78, 35, 11));
            hud::fillRectInStrip(dst, sx, sy, sw, sh, spx + 2, spy + 2, 44, 16, rgb565be(224, 168, 92));
            const int fw = hud::measureStardewText("FARM", 1);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, spx + 28 - fw / 2, spy + 2, 1, "FARM", rgb565be(64, 26, 10));
            for (int r = -2; r <= 2; ++r) {
                const int d = (r < 0 ? -r : r);
                hud::fillRectInStrip(dst, sx, sy, sw, sh, spx + 5 + d, spy + 10 + r, 2, 1, rgb565be(64, 26, 10));
            }
            const int bob = static_cast<int>(std::sin(time_sec_ * 5.0f) * 3.0f);
            const int ax = 12 * 2 - t_left - bob;
            const int ay = kTownOy + 140 * 2;
            const uint16_t acol = rgb565be(255, 224, 88);
            const uint16_t aout = rgb565be(72, 34, 10);
            for (int row = -5; row <= 5; ++row) {
                const int dx = (row < 0 ? -row : row);
                hud::fillRectInStrip(dst, sx, sy, sw, sh, ax + dx - 1, ay + row - 1, 5, 3, aout);
                hud::fillRectInStrip(dst, sx, sy, sw, sh, ax + dx, ay + row, 3, 1, acol);
            }
        }
        // Depth-sorted 4 NPCs (Pierre, Robin, Marnie, Lewis) + Farmer!
        struct ActorRef { float fy; int id; };
        ActorRef actors[5];
        for (int i = 0; i < 4; ++i) actors[i] = {kNpcY[i], i};
        actors[4] = {town_y_, 4};
        std::sort(actors, actors + 5, [](const ActorRef& a, const ActorRef& b) { return a.fy < b.fy; });
        const int step = town_walking_ ? (static_cast<int>(walk_anim_) & 1) : 0;
        for (const auto& ar : actors) {
            if (ar.id == 4) {
                int fi = 0; bool flip_x = false;
                if (dir_ == 0) fi = step ? 1 : 0;
                else if (dir_ == 1) fi = step ? 3 : 2;
                else if (dir_ == 2) fi = step ? 5 : 4;
                else { fi = step ? 5 : 4; flip_x = true; }
                const int pdx = static_cast<int>(town_x_ * kTilePx) - t_left;
                const int pdy = kTownOy + static_cast<int>((town_y_ - 1.0f) * kTilePx);
                const uint16_t* f_src = (custom_farmer_ ? custom_farmer_ : mv_assets::kFarmer) + fi * (16 * 32);
                blitSheet2x(dst, sx, sy, sw, sh, pdx, pdy, f_src, 16, 32, flip_x, shade >> 2);
                if (rest_timer_ > 0.0f) {
                    const int lift = static_cast<int>(time_sec_ * 14.0f) % 16;
                    const uint16_t wcol = (rest_kind_ == 2) ? rgb565be(255, 224, 96) : rgb565be(244, 248, 255);
                    hud::fillRectInStrip(dst, sx, sy, sw, sh, pdx + 12, pdy - 6 - lift, 4, 4, wcol);
                    hud::fillRectInStrip(dst, sx, sy, sw, sh, pdx + 20, pdy - 12 - (lift / 2), 3, 3, wcol);
                }
            } else {
                const int i = ar.id;
                const int ndx = static_cast<int>(kNpcX[i] * kTilePx) - t_left;
                const int ndy = kTownOy + static_cast<int>((kNpcY[i] - 1.0f) * kTilePx);
                const int nf = ((static_cast<int>(time_sec_ * 1.4f) + i) & 1);
                const uint16_t* nsrc = (shaded_npcs_ ? shaded_npcs_ : mv_assets::kTownNpcs) + (i * 4 + nf) * (16 * 32);
                blitSheet2x(dst, sx, sy, sw, sh, ndx, ndy, nsrc, 16, 32, false, shaded_npcs_ ? 0 : (shade >> 1));
                // Real Stardew golden '!' (Cursors..png) bobbing above Mayor Lewis while today's quest is open!
                if (i == 3 && !town_quest_done_) {
                    const int bob = (static_cast<int>(time_sec_ * 4.0f) & 1) * 3;
                    blitSheet1x(dst, sx, sy, sw, sh, ndx + 11, ndy - 20 - bob,
                                mv_assets::kQuestBang, mv_assets::kQuestBangW, mv_assets::kQuestBangH, false, 0);
                }
            }
        }
        // Seasonal ambient weather over Pelican Town! (Snow in Winter when raining_!)
        if (raining_ && season != 3) {
            const uint16_t rain_be = rgb565be(160, 210, 255);
            const int rt = static_cast<int>(time_sec_ * 260.0f);
            for (int i = 0; i < 42; ++i) {
                const int span_x = kScreenW + 60;
                const int rx = (((i * 79 - rt) % span_x) + span_x) % span_x - 30;
                const int ry = ((i * 53 + rt * 2) % kScreenH);
                for (int l = 0; l < 6; ++l) {
                    const int px = rx - l, py = ry + l * 2;
                    if (py >= sy && py < strip_end && px >= sx && px < x_end) {
                        dst[(py - sy) * sw + (px - sx)] = rain_be;
                    }
                }
            }
        } else if (season != 1) {
            const uint16_t pcol = (season == 0) ? rgb565be(255, 192, 214)
                                : (season == 2) ? rgb565be(238, 134, 42)
                                                : rgb565be(246, 252, 255);
            const int spd_x = (season == 3) ? 28 : 44;
            const int spd_y = (season == 3) ? 46 : 34;
            const int pt_t = static_cast<int>(time_sec_ * spd_y);
            const int pt_x = static_cast<int>(time_sec_ * spd_x);
            const int cnt = (season == 3) ? (raining_ ? 52 : 28) : 16;
            for (int i = 0; i < cnt; ++i) {
                const int px = (i * 97 + pt_x + ((i & 3) * 17)) % kScreenW;
                const int py = (i * 61 + pt_t) % kScreenH;
                if (py + 2 <= sy || py >= strip_end || px + 2 <= sx || px >= x_end) continue;
                hud::fillRectInStrip(dst, sx, sy, sw, sh, px, py, 2, 2, pcol);
            }
        }
        for (const auto& pp : popups_) {
            if (pp.life <= 0.0f) continue;
            const int tw = hud::measureStardewText(pp.text, 1);
            const int px = static_cast<int>(pp.x) - t_left - tw / 2;
            const int py = kTownOy + static_cast<int>(pp.y);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, px, py, 1, pp.text, pp.color_be);
        }
    } else
#endif
    {
        const int t0x = std::clamp((sx + cam_left) / kTilePx, 0, kMapW - 1);
        const int t1x = std::clamp((x_end + cam_left - 1) / kTilePx, 0, kMapW - 1);
        const int t0y_bg = std::clamp((sy + cam_top) / kTilePx, 0, kMapH - 1);
        const int t1y_bg = std::clamp((strip_end + cam_top - 1) / kTilePx, 0, kMapH - 1);
        const int water_frame = (static_cast<int>(time_sec_ * 2.2f) & 1);

        // 1. Opaque terrain pass with 16-entry auto-tiling hoeDirt!
        for (int ty = t0y_bg; ty <= t1y_bg; ++ty) {
            const int draw_y = ty * kTilePx - cam_top;
            for (int tx = t0x; tx <= t1x; ++tx) {
                const int draw_x = tx * kTilePx - cam_left;
                const FarmTile& t = tiles_[ty * kMapW + tx];
                const auto k = static_cast<TileKind>(t.kind);

                const uint16_t* src = shaded_[((tx * 7 + ty * 13) & 15) == 0 ? 1 : 0];
                if (k == TileKind::Path || (ty == 9 && tx >= 18)) src = shaded_[2];
                else if (k == TileKind::Water) src = shaded_[water_frame ? 7 : 6];
                else if (k == TileKind::Weed || k == TileKind::Twig || k == TileKind::Stone || k == TileKind::TallGrass) {
                    if (t.stage & 1u) {
#ifdef HAS_MOONLIGHT_ASSETS
                        const int em = soilAreaMask(tx, ty);
                        src = (em < 15 && shaded_soil_edge_) ? (shaded_soil_edge_ + em * 256) : shaded_[3];
#else
                        src = shaded_[3];
#endif
                    }
                } else if (k == TileKind::Soil) {
#ifdef HAS_MOONLIGHT_ASSETS
                    if (tileWet(t) == 0) {
                        const int em = soilAreaMask(tx, ty);
                        src = (em < 15 && shaded_soil_edge_) ? (shaded_soil_edge_ + em * 256) : shaded_[3];
                    } else {
                        const int mask = soilBitmask(tx, ty);
                        src = (tileWet(t) == 2) ? shaded_hoe_wet_[mask] : shaded_hoe_dry_[mask];
                    }
#else
                    src = shaded_[(tileWet(t) == 2) ? 5 : (tileWet(t) == 1 ? 4 : 3)];
#endif
                }
                blitOpaque2x(dst, sx, sy, sw, sh, draw_x, draw_y, src);
            }
        }

#ifdef HAS_MOONLIGHT_ASSETS
        // 2. Starter Stardew Farmhouse
        const int hx = 7 * kTilePx - cam_left;
        const int hy = 0 * kTilePx - cam_top;
        if (hy < strip_end && hy + mv_assets::kHouseH * 2 > sy && hx < x_end && hx + mv_assets::kHouseW * 2 > sx) {
            blitSheet2x(dst, sx, sy, sw, sh, hx, hy, shaded_house_ ? shaded_house_ : mv_assets::kHouse,
                        mv_assets::kHouseW, mv_assets::kHouseH, false, shaded_house_ ? 0 : shade);
            if (night_lamp && hy + 196 > sy && hy + 84 < strip_end) {
                const uint16_t glow_be = rgb565be(255, 214, 96);
                for (int i = 0; i < mv_assets::kHouseLitCount; ++i) {
                    const auto lp = mv_assets::kHouseLitPx[i];
                    const int px = hx + lp.x * 2;
                    const int py = hy + lp.y * 2;
                    if (py + 2 <= sy || py >= strip_end || px + 2 <= sx || px >= x_end) continue;
                    hud::fillRectInStrip(dst, sx, sy, sw, sh, px, py, 2, 2, glow_be);
                }
            }
        }

        // 3. Y-sorted tall props, buildings, crops, eggs, chickens (+ heart emotes!) & farmer
        const bool walking = (path_head_ < path_len_);
        const int step = walking ? (static_cast<int>(walk_anim_) & 1) : 0;
        const int p_foot_y = static_cast<int>(py_ * kTilePx) + kTilePx;
        bool player_drawn = false;

        auto draw_player = [&]() {
            int frame_idx = 0;
            bool flip_x = false;
            if (dir_ == 0) frame_idx = step ? 1 : 0;
            else if (dir_ == 1) frame_idx = step ? 3 : 2;
            else if (dir_ == 2) frame_idx = step ? 5 : 4;
            else { frame_idx = step ? 5 : 4; flip_x = true; }
            const int pdx = static_cast<int>(px_ * kTilePx) - cam_left;
            const int pdy = static_cast<int>((py_ - 1.0f) * kTilePx) - cam_top + 2;
            const uint16_t* f_src = (custom_farmer_ ? custom_farmer_ : mv_assets::kFarmer) + frame_idx * (16 * 32);
            blitSheet2x(dst, sx, sy, sw, sh, pdx, pdy, f_src, 16, 32, flip_x, shade >> 2);
            if (tool_swing_timer_ > 0.0f && tool_swing_id_ < mv_assets::kToolIconCount) {
                const int off_x = flip_x ? -20 : 22;
                const int swing_y = (tool_swing_timer_ > 0.12f) ? 6 : 16;
                blitSheet2x(dst, sx, sy, sw, sh, pdx + off_x, pdy + swing_y,
                            mv_assets::kToolIcons + tool_swing_id_ * 256, 16, 16, flip_x, 0);
            }
            player_drawn = true;
        };

        const int t0y_fg = std::clamp((sy + cam_top - 40) / kTilePx, 0, kMapH - 1);
        const int t1y_fg = std::clamp((strip_end + cam_top + 168) / kTilePx, 0, kMapH - 1);
        const int t0x_fg = std::clamp((sx + cam_left - 64) / kTilePx, 0, kMapW - 1);
        const int t1x_fg = std::clamp((x_end + cam_left + 64) / kTilePx, 0, kMapW - 1);

        for (int ty = t0y_fg; ty <= t1y_fg; ++ty) {
            const int row_foot_y = (ty + 1) * kTilePx;
            if (!player_drawn && p_foot_y <= row_foot_y) draw_player();
            // Y-sorted real Stardew outdoor buildings (PSRAM shade-cached!) so rear trees stay behind roofs & farmer walks in front!
            if (ty == 5) {
                constexpr int kMw = mv_assets::kMineArchW * 2; // 128px (matches 2x farmer/coop scale!)
                constexpr int kMh = mv_assets::kMineArchH * 2; // 112px
                const int mx = 28 * kTilePx - cam_left - 48, my = 6 * kTilePx - cam_top - kMh;
                if (mx + kMw > sx && mx < x_end && my + kMh > sy && my - 18 < strip_end) {
                    blitSheet2x(dst, sx, sy, sw, sh, mx, my,
                                shaded_mine_arch_ ? shaded_mine_arch_ : mv_assets::kMineArch,
                                mv_assets::kMineArchW, mv_assets::kMineArchH, false, shaded_mine_arch_ ? 0 : (shade >> 1));
                    // Warm flickering cavern lantern halo centered on doorway lantern!
                    const int lx = mx + 64, ly = my + 30;
                    const int rad = 18 + (static_cast<int>(time_sec_ * 4.0f) & 1) * 2;
                    const int gy0 = std::max(sy, ly - rad), gy1 = std::min(strip_end, ly + rad);
                    const int gx0 = std::max(sx, lx - rad), gx1 = std::min(x_end, lx + rad);
                    const int r2 = rad * rad;
                    for (int yy = gy0; yy < gy1; ++yy) {
                        const int dy = yy - ly;
                        uint16_t* row = dst + (yy - sy) * sw + (gx0 - sx);
                        for (int xx = gx0; xx < gx1; ++xx) {
                            const int dx = xx - lx;
                            const int d2 = dx * dx + dy * dy;
                            if (d2 > r2) { ++row; continue; }
                            const uint16_t be = *row;
                            const uint16_t c = static_cast<uint16_t>((be >> 8) | (be << 8));
                            const int add = ((r2 - d2) * 10) / r2;
                            const int r = std::min(31, ((c >> 11) & 31) + add);
                            const int g = std::min(63, ((c >> 5) & 63) + (add * 5) / 4);
                            const int b = std::min(31, (c & 31) + (add >> 2));
                            const uint16_t o = static_cast<uint16_t>((r << 11) | (g << 5) | b);
                            *row++ = static_cast<uint16_t>((o >> 8) | (o << 8));
                        }
                    }
                    // Crisp MINE wooden plaque directly above the rock arch
                    hud::fillRectInStrip(dst, sx, sy, sw, sh, mx + 40, my - 10, 48, 17, rgb565be(78, 35, 11));
                    hud::fillRectInStrip(dst, sx, sy, sw, sh, mx + 42, my - 8, 44, 13, rgb565be(224, 168, 92));
                    const int mw_s = hud::measureStardewText("MINE", 1);
                    hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, mx + 64 - mw_s / 2, my - 10, 1, "MINE", rgb565be(64, 26, 10));
                }
            } else if (ty == 7) {
                const int gx_l = 22 * kTilePx - cam_left - 8, gy_b = 8 * kTilePx - cam_top;
                const int gh_h = greenhouse_ ? mv_assets::kGhFixedH : mv_assets::kGhBrokenH;
                const uint16_t* gh_src = greenhouse_ ? (shaded_gh_fixed_ ? shaded_gh_fixed_ : mv_assets::kGhFixed)
                                                     : (shaded_gh_broken_ ? shaded_gh_broken_ : mv_assets::kGhBroken);
                const bool gh_cached = greenhouse_ ? (shaded_gh_fixed_ != nullptr) : (shaded_gh_broken_ != nullptr);
                if (gx_l + mv_assets::kGhExtW > sx && gx_l < x_end && gy_b > sy && gy_b - gh_h < strip_end) {
                    blitSheet1x(dst, sx, sy, sw, sh, gx_l, gy_b - gh_h,
                                gh_src, mv_assets::kGhExtW, gh_h, false, gh_cached ? 0 : (shade >> 1));
                }
            } else if (ty == 8) {
                const int cx_l = 3 * kTilePx - cam_left, cy_b = 9 * kTilePx - cam_top;
                if (cx_l + mv_assets::kCoopW > sx && cx_l < x_end && cy_b > sy && cy_b - 140 < strip_end) {
                    blitSheet1x(dst, sx, sy, sw, sh, cx_l + 48, cy_b - mv_assets::kSiloH - 12,
                                shaded_silo_ ? shaded_silo_ : mv_assets::kSilo,
                                mv_assets::kSiloW, mv_assets::kSiloH, false, shaded_silo_ ? 0 : (shade >> 1));
                    blitSheet1x(dst, sx, sy, sw, sh, cx_l, cy_b - mv_assets::kCoopH,
                                shaded_coop_ ? shaded_coop_ : mv_assets::kCoop,
                                mv_assets::kCoopW, mv_assets::kCoopH, false, shaded_coop_ ? 0 : (shade >> 1));
                }
            }
            const int draw_y = ty * kTilePx - cam_top;
            for (int tx = t0x_fg; tx <= t1x_fg; ++tx) {
                const int draw_x = tx * kTilePx - cam_left;
                const FarmTile& t = tiles_[ty * kMapW + tx];
                const auto k = static_cast<TileKind>(t.kind);

                if (k == TileKind::Soil && t.crop != 0xFF) {
                    const uint8_t st = std::min<uint8_t>(3, t.stage);
                    const int ci = std::min<int>(kCropCount - 1, t.crop);
                    const uint16_t* csrc = (shaded_crops_ ? shaded_crops_ : mv_assets::kCrops) + (ci * 4 + st) * (16 * 32);
                    blitSheet2x(dst, sx, sy, sw, sh, draw_x, draw_y - 32, csrc, 16, 32, false, shaded_crops_ ? 0 : shade);
                } else if (k == TileKind::Fence) {
                    blitSheet2x(dst, sx, sy, sw, sh, draw_x, draw_y - 32,
                                shaded_props_ ? (shaded_props_ + 0 * 512) : mv_assets::kFence, 16, 32, false, shaded_props_ ? 0 : shade);
                } else if (k == TileKind::Scarecrow) {
                    blitSheet2x(dst, sx, sy, sw, sh, draw_x, draw_y - 32,
                                shaded_props_ ? (shaded_props_ + 1 * 512) : mv_assets::kScarecrow, 16, 32, false, shaded_props_ ? 0 : shade);
                } else if (k == TileKind::SeedCrate) {
                    blitSheet2x(dst, sx, sy, sw, sh, draw_x, draw_y - 32,
                                shaded_props_ ? (shaded_props_ + 2 * 512) : mv_assets::kSeedCrate, 16, 32, false, shaded_props_ ? 0 : shade);
                } else if (k == TileKind::ShipBin && tx == 17) {
                    blitSheet2x(dst, sx, sy, sw, sh, draw_x, draw_y - 32,
                                shaded_props_ ? (shaded_props_ + 3 * 512) : mv_assets::kShipBin,
                                mv_assets::kShipBinW, mv_assets::kShipBinH, false, shaded_props_ ? 0 : shade);
                } else if (k == TileKind::Tree) {
                    const uint8_t sp = static_cast<uint8_t>(t.stage % 3u);
                    const uint16_t* tsrc = (sp == 1) ? (shaded_maple_ ? shaded_maple_ : (mv_assets::kSeasonMaple + season * (mv_assets::kTreeW * mv_assets::kTreeH)))
                                         : (sp == 2) ? (shaded_pine_  ? shaded_pine_  : (mv_assets::kSeasonPine  + season * (mv_assets::kTreeW * mv_assets::kTreeH)))
                                                     : (shaded_tree_  ? shaded_tree_  : (mv_assets::kSeasonTree  + season * (mv_assets::kTreeW * mv_assets::kTreeH)));
                    const bool tcached = (sp == 1) ? (shaded_maple_ != nullptr) : (sp == 2) ? (shaded_pine_ != nullptr) : (shaded_tree_ != nullptr);
                    blitSheet2x(dst, sx, sy, sw, sh, draw_x - 32, draw_y - (mv_assets::kTreeH * 2 - 32),
                                tsrc, mv_assets::kTreeW, mv_assets::kTreeH, false, tcached ? 0 : shade);
                } else if (k == TileKind::Stump) {
                    const uint16_t* st_src = shaded_stump_ ? shaded_stump_ : (mv_assets::kSeasonStump + season * (16 * 32));
                    blitSheet2x(dst, sx, sy, sw, sh, draw_x, draw_y - 32, st_src, 16, 32, false, shaded_stump_ ? 0 : shade);
                } else if (k == TileKind::Weed) {
                    const int wi = (season == 2) ? 2 : (season == 3 ? 3 : (((t.stage >> 1) & 1) ? 1 : 0));
                    const uint16_t* wsrc = shaded_debris_ ? (shaded_debris_ + wi * 256) : (mv_assets::kWeeds + wi * 256);
                    blitSheet2x(dst, sx, sy, sw, sh, draw_x, draw_y, wsrc, 16, 16, false, shaded_debris_ ? 0 : (shade >> 1));
                } else if (k == TileKind::Twig) {
                    const int ti = (t.stage >> 1) & 1;
                    const uint16_t* twsrc = shaded_debris_ ? (shaded_debris_ + (4 + ti) * 256) : (mv_assets::kTwigs + ti * 256);
                    blitSheet2x(dst, sx, sy, sw, sh, draw_x, draw_y, twsrc, 16, 16, false, shaded_debris_ ? 0 : (shade >> 1));
                } else if (k == TileKind::Stone) {
                    const int si = (t.stage >> 1) & 1;
                    const uint16_t* stsrc = shaded_debris_ ? (shaded_debris_ + (6 + si) * 256) : (mv_assets::kStones + si * 256);
                    blitSheet2x(dst, sx, sy, sw, sh, draw_x, draw_y, stsrc, 16, 16, false, shaded_debris_ ? 0 : (shade >> 1));
                } else if (k == TileKind::TallGrass) {
                    const int gv = (t.stage >> 1) & 1;
                    const int gstride = mv_assets::kGrassTuftW * mv_assets::kGrassTuftH;
                    const uint16_t* gsrc = shaded_debris_ ? (shaded_debris_ + 8 * 256 + gv * gstride)
                                                          : (mv_assets::kGrassTufts + ((season & 3u) * 2 + gv) * gstride);
                    const int sway = ((static_cast<int>(time_sec_ * 2.0f) + tx + ty) & 1) ? 1 : 0;
                    blitSheet2x(dst, sx, sy, sw, sh, draw_x + sway, draw_y - 8,
                                gsrc, mv_assets::kGrassTuftW, mv_assets::kGrassTuftH, false, shaded_debris_ ? 0 : (shade >> 1));
                }
                if (k == TileKind::Soil && tileFert(t) > 0) {
                    const uint16_t fc = (tileFert(t) == 1) ? rgb565be(240, 232, 168)
                                      : (tileFert(t) == 2) ? rgb565be(255, 138, 198)
                                                           : rgb565be(112, 198, 255);
                    hud::fillRectInStrip(dst, sx, sy, sw, sh, draw_x + 4, draw_y + 4, 4, 4, fc);
                }
            }
            // Quality Sprinkler sitting in the heart of the crop field!
            if (sprinkler_lv_ > 0 && ty == kSprinklerTy) {
                const int spx = kSprinklerTx * kTilePx - cam_left;
                const int spy = kSprinklerTy * kTilePx - cam_top;
                blitSheet2x(dst, sx, sy, sw, sh, spx, spy, mv_assets::kSprinkler, 16, 16, false, shade >> 1);
            }
            // Eggs sitting in this depth row (real egg_176 / authentic tinted Golden Egg!)
            for (int i = 0; i < kChickenCount; ++i) {
                if (egg_active_[i] && egg_ty_[i] == ty) {
                    const int ex = egg_tx_[i] * kTilePx - cam_left;
                    const int ey = egg_ty_[i] * kTilePx - cam_top + 4;
                    blitSheet2x(dst, sx, sy, sw, sh, ex, ey,
                                egg_golden_[i] ? mv_assets::kGoldenEgg : mv_assets::kEgg, 16, 16, false, shade >> 1);
                }
            }
            // Real Stardew farm debris boulders (springobjects #450) -> tap to smash!
            for (int i = 0; i < 3; ++i) {
                if (rock_active_[i] && rock_ty_[i] == ty) {
                    const int rx_d = rock_tx_[i] * kTilePx - cam_left;
                    const int ry_d = rock_ty_[i] * kTilePx - cam_top + 2;
                    blitSheet2x(dst, sx, sy, sw, sh, rx_d, ry_d, mv_assets::kBoulder, 16, 16, false, shade >> 1);
                }
            }
            // Real Stardew Crab Pot bobbing on pond shore (19, 11) + Furnace/Keg near porch (15, 8)!
            if ((machines_mask_ & 16u) && ty == 11) {
                const int cx_p = 19 * kTilePx - cam_left;
                const int cy_p = 11 * kTilePx - cam_top + ((static_cast<int>(time_sec_ * 3.0f) & 1) * 2);
                blitSheet2x(dst, sx, sy, sw, sh, cx_p, cy_p, mv_assets::kCrabPot, 16, 16, false, shade >> 1);
            }
            if ((machines_mask_ & 15u) && ty == 8) {
                const int mx_p = 15 * kTilePx - cam_left;
                const int my_p = 8 * kTilePx - cam_top - 32;
                const uint16_t* msrc = (machines_mask_ & 8u) ? mv_assets::kKeg : mv_assets::kFurnaceLit;
                blitSheet2x(dst, sx, sy, sw, sh, mx_p, my_p, msrc, 16, 32, false, shade >> 1);
            }
            // Real Stardew seasonal wild forageables (Leek / Sweet Pea / Mushroom / Crystal Fruit)!
            for (int i = 0; i < 2; ++i) {
                if (forage_active_[i] && forage_ty_[i] == ty) {
                    const int fx_d = forage_tx_[i] * kTilePx - cam_left;
                    const int bob_f = (static_cast<int>(time_sec_ * 2.5f + i) & 1);
                    const int fy_d = forage_ty_[i] * kTilePx - cam_top + 2 - bob_f;
                    blitSheet2x(dst, sx, sy, sw, sh, fx_d, fy_d,
                                mv_assets::kForageIcons + (season & 3u) * 256, 16, 16, false, shade >> 1);
                }
            }
            // Cute ginger Cat & golden Dog companions sitting/walking along sunny path!
            auto draw_pet = [&](const Chicken& p, const uint16_t* raw, const uint16_t* cached) {
                const int p_foot_y = static_cast<int>((p.y + 0.85f) * kTilePx);
                if (p_foot_y > ty * kTilePx && p_foot_y <= row_foot_y) {
                    const int pf = (p.wait > 0.0f) ? 0 : (1 + (static_cast<int>(p.anim) & 1));
                    const int px_d = static_cast<int>((p.x - 0.5f) * kTilePx) - cam_left;
                    const int py_d = static_cast<int>((p.y - 1.15f) * kTilePx) - cam_top;
                    const uint16_t* psrc = (cached ? cached : raw) + pf * (32 * 32);
                    blitSheet2x(dst, sx, sy, sw, sh, px_d, py_d, psrc, 32, 32, p.facing_left && pf > 0, cached ? 0 : (shade >> 1));
                }
            };
            if (pet_choice_ == 0 || pet_choice_ == 2) draw_pet(cat_, mv_assets::kCat, shaded_cat_);
            if (pet_choice_ == 1 || pet_choice_ == 2) draw_pet(dog_, mv_assets::kDog, shaded_dog_);
            if (pasture_mask_ & 8u) {
                const int h_foot = static_cast<int>((horse_.y + 1.85f) * kTilePx);
                if (h_foot > ty * kTilePx && h_foot <= row_foot_y) {
                    const int hf = (horse_.wait > 0.0f) ? 0 : (static_cast<int>(horse_.anim) % 3);
                    const int hx = static_cast<int>(horse_.x * kTilePx) - cam_left;
                    const int hy = static_cast<int>(horse_.y * kTilePx) - cam_top;
                    const uint16_t* hsrc = (shaded_horse_ ? shaded_horse_ : mv_assets::kHorse) + hf * 1024;
                    blitSheet2x(dst, sx, sy, sw, sh, hx, hy, hsrc, 32, 32, horse_.facing_left, shaded_horse_ ? 0 : (shade >> 1));
                }
            }
            // Friendly Dairy Cow (White or Brown coat!)
            {
                const int cow_foot_y = static_cast<int>((cow_.y + 1.85f) * kTilePx);
                if (cow_foot_y > ty * kTilePx && cow_foot_y <= row_foot_y) {
                    const int cf = (cow_.wait > 0.0f) ? 0 : (2 + (static_cast<int>(cow_.anim) & 1));
                    const int cx = static_cast<int>(cow_.x * kTilePx) - cam_left;
                    const int cy = static_cast<int>(cow_.y * kTilePx) - cam_top;
                    const uint16_t* raw_c = cow_breed_ ? mv_assets::kCowBrown : mv_assets::kCow;
                    const uint16_t* cch_c = cow_breed_ ? shaded_cow_brown_ : shaded_cow_;
                    blitSheet2x(dst, sx, sy, sw, sh, cx, cy, (cch_c ? cch_c : raw_c) + cf * 1024, 32, 32, cow_.facing_left, cch_c ? 0 : (shade >> 1));
                }
            }
            auto draw_big_ranch = [&](const Chicken& a, const uint16_t* raw, const uint16_t* cached) {
                const int fy = static_cast<int>((a.y + 1.85f) * kTilePx);
                if (fy > ty * kTilePx && fy <= row_foot_y) {
                    const int f = (a.wait > 0.0f) ? 0 : (2 + (static_cast<int>(a.anim) & 1));
                    const int ax = static_cast<int>(a.x * kTilePx) - cam_left;
                    const int ay = static_cast<int>(a.y * kTilePx) - cam_top;
                    blitSheet2x(dst, sx, sy, sw, sh, ax, ay, (cached ? cached : raw) + f * 1024, 32, 32, a.facing_left, cached ? 0 : (shade >> 1));
                }
            };
            if (pasture_mask_ & 1u) draw_big_ranch(sheep_, mv_assets::kSheep, shaded_sheep_);
            if (pasture_mask_ & 2u) draw_big_ranch(goat_, mv_assets::kGoat, shaded_goat_);
            if (pasture_mask_ & 4u) draw_big_ranch(pig_, mv_assets::kPig, shaded_pig_);
            // Chickens (White / Brown / Blue / Void breeds!) + Duck + Rabbit
            for (int i = 0; i < kChickenCount; ++i) {
                const Chicken& c = chickens_[i];
                const int c_foot_y = static_cast<int>((c.y + 1.0f) * kTilePx);
                if (c_foot_y > ty * kTilePx && c_foot_y <= row_foot_y) {
                    const int cf = (c.wait > 0.0f) ? 0 : (2 + (static_cast<int>(c.anim) & 1));
                    const int cx = static_cast<int>(c.x * kTilePx) - cam_left;
                    const int cy = static_cast<int>(c.y * kTilePx) - cam_top;
                    const int br = chicken_breed_[i] & 3u;
                    const uint16_t* bsrc = (shaded_chick_breeds_ ? shaded_chick_breeds_ : mv_assets::kChickenBreeds) + (br * 4 + cf) * 256;
                    blitSheet2x(dst, sx, sy, sw, sh, cx, cy, bsrc, 16, 16, c.facing_left, shaded_chick_breeds_ ? 0 : (shade >> 1));
                }
            }
            auto draw_small_ranch = [&](const Chicken& a, const uint16_t* raw, const uint16_t* cached) {
                const int fy = static_cast<int>((a.y + 1.0f) * kTilePx);
                if (fy > ty * kTilePx && fy <= row_foot_y) {
                    const int f = (a.wait > 0.0f) ? 0 : (2 + (static_cast<int>(a.anim) & 1));
                    const int ax = static_cast<int>(a.x * kTilePx) - cam_left;
                    const int ay = static_cast<int>(a.y * kTilePx) - cam_top;
                    blitSheet2x(dst, sx, sy, sw, sh, ax, ay, (cached ? cached : raw) + f * 256, 16, 16, a.facing_left, cached ? 0 : (shade >> 1));
                }
            };
            if (duck_owned_) draw_small_ranch(duck_, mv_assets::kDuck, shaded_duck_);
            if (rabbit_owned_) draw_small_ranch(rabbit_, mv_assets::kRabbit, shaded_rabbit_);
        }
        if (!player_drawn) draw_player();

        // East-road TOWN signpost on north shoulder (29, 8) keeping road (y=9) completely open + pulsing east exit chevron at (31, 9)!
        {
            const int spx = 29 * kTilePx - cam_left - 10;
            const int spy = 8 * kTilePx - cam_top - 4;
            if (spx + 52 > sx && spx < x_end && spy + 34 > sy && spy < strip_end) {
                hud::fillRectInStrip(dst, sx, sy, sw, sh, spx + 23, spy + 18, 6, 16, rgb565be(112, 62, 24));
                hud::fillRectInStrip(dst, sx, sy, sw, sh, spx, spy, 52, 20, rgb565be(78, 35, 11));
                hud::fillRectInStrip(dst, sx, sy, sw, sh, spx + 2, spy + 2, 48, 16, rgb565be(224, 168, 92));
                const int tw_s = hud::measureStardewText("TOWN", 1);
                hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, spx + 22 - tw_s / 2, spy + 2, 1, "TOWN", rgb565be(64, 26, 10));
                for (int r = -2; r <= 2; ++r) {
                    const int d = 2 - (r < 0 ? -r : r);
                    hud::fillRectInStrip(dst, sx, sy, sw, sh, spx + 44 + d, spy + 10 + r, 2, 1, rgb565be(64, 26, 10));
                }
            }
            const int bob = static_cast<int>(std::sin(time_sec_ * 5.0f) * 3.0f);
            const int ax = 31 * kTilePx - cam_left + 12 + bob;
            const int ay = 9 * kTilePx - cam_top + 16;
            if (ax + 16 > sx && ax - 6 < x_end && ay + 10 > sy && ay - 10 < strip_end) {
                const uint16_t acol = rgb565be(255, 224, 88);
                const uint16_t aout = rgb565be(72, 34, 10);
                for (int row = -5; row <= 5; ++row) {
                    const int dx = 5 - (row < 0 ? -row : row);
                    hud::fillRectInStrip(dst, sx, sy, sw, sh, ax + dx - 1, ay + row - 1, 5, 3, aout);
                    hud::fillRectInStrip(dst, sx, sy, sw, sh, ax + dx, ay + row, 3, 1, acol);
                }
            }
            // MINE fork signpost at (27, 8) beside the north-turning stone path (26, 8) pointing up to the 2x cave arch!
            const int msx = 27 * kTilePx - cam_left - 12;
            const int msy = 8 * kTilePx - cam_top - 4;
            if (msx + 52 > sx && msx < x_end && msy + 34 > sy && msy < strip_end) {
                hud::fillRectInStrip(dst, sx, sy, sw, sh, msx + 23, msy + 18, 6, 16, rgb565be(112, 62, 24));
                hud::fillRectInStrip(dst, sx, sy, sw, sh, msx, msy, 52, 20, rgb565be(78, 35, 11));
                hud::fillRectInStrip(dst, sx, sy, sw, sh, msx + 2, msy + 2, 48, 16, rgb565be(224, 168, 92));
                const int mw_f = hud::measureStardewText("MINE", 1);
                hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, msx + 22 - mw_f / 2, msy + 2, 1, "MINE", rgb565be(64, 26, 10));
                for (int r = 0; r <= 3; ++r) {
                    hud::fillRectInStrip(dst, sx, sy, sw, sh, msx + 44 - r, msy + 7 + r, r * 2 + 1, 2, rgb565be(64, 26, 10));
                }
            }
        }
        // Draw floating heart emotes (chickens + cow!) and caught fish icon!
        for (int i = 0; i < kChickenCount; ++i) {
            const Chicken& c = chickens_[i];
            if (c.heart_timer <= 0.0f) continue;
            const int float_y = static_cast<int>((1.7f - c.heart_timer) * 10.0f);
            const int hx_e = static_cast<int>(c.x * kTilePx) - cam_left;
            const int hy_e = static_cast<int>(c.y * kTilePx) - cam_top - 30 - float_y;
            blitSheet2x(dst, sx, sy, sw, sh, hx_e, hy_e, mv_assets::kHeartEmote, 16, 16, false, 0);
        }
        if (cow_.heart_timer > 0.0f) {
            const int float_y = static_cast<int>((1.9f - cow_.heart_timer) * 10.0f);
            const int hx_e = static_cast<int>((cow_.x + 0.5f) * kTilePx) - cam_left;
            const int hy_e = static_cast<int>(cow_.y * kTilePx) - cam_top - 22 - float_y;
            blitSheet2x(dst, sx, sy, sw, sh, hx_e, hy_e, mv_assets::kHeartEmote, 16, 16, false, 0);
        }
        auto draw_heart_if = [&](const Chicken& a, float ox, float oy_off) {
            if (a.heart_timer <= 0.0f) return;
            const int fy_h = static_cast<int>((1.7f - a.heart_timer) * 10.0f);
            blitSheet2x(dst, sx, sy, sw, sh,
                        static_cast<int>((a.x + ox) * kTilePx) - cam_left,
                        static_cast<int>(a.y * kTilePx) - cam_top - static_cast<int>(oy_off) - fy_h,
                        mv_assets::kHeartEmote, 16, 16, false, 0);
        };
        if (duck_owned_) draw_heart_if(duck_, 0.0f, 30.0f);
        if (rabbit_owned_) draw_heart_if(rabbit_, 0.0f, 30.0f);
        if (pasture_mask_ & 1u) draw_heart_if(sheep_, 0.5f, 22.0f);
        if (pasture_mask_ & 2u) draw_heart_if(goat_, 0.5f, 22.0f);
        if (pasture_mask_ & 4u) draw_heart_if(pig_, 0.5f, 22.0f);
        if (pasture_mask_ & 8u) draw_heart_if(horse_, 0.5f, 24.0f);
        auto draw_pet_heart = [&](const Chicken& p) {
            if (p.heart_timer <= 0.0f) return;
            const int float_y = static_cast<int>((1.6f - p.heart_timer) * 10.0f);
            const int hx_e = static_cast<int>(p.x * kTilePx) - cam_left;
            const int hy_e = static_cast<int>((p.y - 0.8f) * kTilePx) - cam_top - 18 - float_y;
            blitSheet2x(dst, sx, sy, sw, sh, hx_e, hy_e, mv_assets::kHeartEmote, 16, 16, false, 0);
        };
        draw_pet_heart(cat_);
        draw_pet_heart(dog_);
        if (fish_icon_timer_ > 0.0f) {
            const int fx = static_cast<int>(fish_wx_) - cam_left - 16;
            const int fy = static_cast<int>(fish_wy_) - cam_top - 20;
            blitSheet2x(dst, sx, sy, sw, sh, fx, fy, mv_assets::kFishIcons + (last_fish_kind_ & 3) * 256, 16, 16, false, 0);
        }
        // Cozy steam wisps above farmer during tea/ale/meal rest break!
        if (rest_timer_ > 0.0f) {
            const int pdx = static_cast<int>(px_ * kTilePx) - cam_left;
            const int pdy = static_cast<int>((py_ - 1.0f) * kTilePx) - cam_top;
            const int lift = static_cast<int>(time_sec_ * 14.0f) % 16;
            const uint16_t wcol = (rest_kind_ == 2) ? rgb565be(255, 224, 96) : rgb565be(244, 248, 255);
            hud::fillRectInStrip(dst, sx, sy, sw, sh, pdx + 12, pdy - 6 - lift, 4, 4, wcol);
            hud::fillRectInStrip(dst, sx, sy, sw, sh, pdx + 20, pdy - 12 - (lift / 2), 3, 3, wcol);
        }
        // Realistic Fishing Rod, Line, Bobber, Water Ripple & bouncing '!' Bite Alert!
        if (fish_state_ != FishState::Idle) {
            const int fx0 = static_cast<int>(px_ * kTilePx) - cam_left + (dir_ == 3 ? 4 : 28);
            const int fy0 = static_cast<int>(py_ * kTilePx) - cam_top + 6;
            const int bx_f = fish_tx_ * kTilePx - cam_left + 16;
            const int by_f = fish_ty_ * kTilePx - cam_top + 16 + ((fish_state_ == FishState::Bite) ? ((static_cast<int>(time_sec_ * 12.0f) & 1) * 4) : static_cast<int>(std::sin(time_sec_ * 3.0f) * 2.0f));
            const int tip_x = (fx0 + bx_f) / 2;
            const int tip_y = std::min(fy0, by_f) - 24;
            // Bamboo rod (farmer hand -> rod tip)
            for (int s_i = 0; s_i <= 12; ++s_i) {
                const int rx = fx0 + ((tip_x - fx0) * s_i) / 12;
                const int ry = fy0 + ((tip_y - fy0) * s_i) / 12;
                hud::fillRectInStrip(dst, sx, sy, sw, sh, rx - 1, ry - 1, 3, 3, rgb565be(162, 108, 42));
            }
            // Thin fishing line (rod tip -> bobber)
            for (int s_i = 0; s_i <= 14; ++s_i) {
                const int lx = tip_x + ((bx_f - tip_x) * s_i) / 14;
                const int ly = tip_y + ((by_f - tip_y) * s_i) / 14;
                hud::fillRectInStrip(dst, sx, sy, sw, sh, lx, ly, 1, 1, rgb565be(236, 248, 255));
            }
            // Ripple + Red/White Bobber
            const int rip = (static_cast<int>(time_sec_ * 8.0f) % 8);
            hud::fillRectInStrip(dst, sx, sy, sw, sh, bx_f - 6 - rip, by_f + 3, 12 + rip * 2, 2, rgb565be(176, 232, 255));
            hud::fillRectInStrip(dst, sx, sy, sw, sh, bx_f - 4, by_f - 4, 8, 5, rgb565be(232, 54, 48));
            hud::fillRectInStrip(dst, sx, sy, sw, sh, bx_f - 4, by_f + 1, 8, 4, rgb565be(250, 250, 252));
            if (fish_state_ == FishState::Bite) {
                const int abob = (static_cast<int>(time_sec_ * 10.0f) & 1) * 4;
                const int ax = static_cast<int>(px_ * kTilePx) - cam_left + 16;
                const int ay = static_cast<int>((py_ - 1.0f) * kTilePx) - cam_top - 10 - abob;
                hud::fillRectInStrip(dst, sx, sy, sw, sh, ax - 7, ay - 9, 14, 18, rgb565be(78, 35, 11));
                hud::fillRectInStrip(dst, sx, sy, sw, sh, ax - 5, ay - 7, 10, 14, rgb565be(255, 224, 68));
                hud::fillRectInStrip(dst, sx, sy, sw, sh, ax - 1, ay - 4, 2, 6, rgb565be(164, 26, 18));
                hud::fillRectInStrip(dst, sx, sy, sw, sh, ax - 1, ay + 4, 2, 2, rgb565be(164, 26, 18));
            }
        }
#else
        const int t0y = std::clamp((sy + cam_top - 8) / kTilePx, 0, kMapH - 1);
        const int t1y = std::clamp((strip_end + cam_top - 1) / kTilePx, 0, kMapH - 1);
        for (int ty = t0y; ty <= t1y; ++ty) {
            const int draw_y = ty * kTilePx - cam_top;
            for (int tx = t0x; tx <= t1x; ++tx) {
                const int draw_x = tx * kTilePx - cam_left;
                const FarmTile& t = tiles_[ty * kMapW + tx];
                const auto k = static_cast<TileKind>(t.kind);
                if (k == TileKind::Soil && t.crop != 0xFF) {
                    const uint8_t st = std::min<uint8_t>(3, t.stage);
                    const uint8_t cid = static_cast<uint8_t>(
                        (t.crop == 0 ? static_cast<int>(SpriteId::Parsnip0) :
                         t.crop == 1 ? static_cast<int>(SpriteId::Cauli0) :
                                       static_cast<int>(SpriteId::Berry0)) + st);
                    blitSprite2x(dst, sx, sy, sw, sh, draw_x, draw_y, shaded_[cid], false);
                } else if (k == TileKind::Fence) {
                    blitSprite2x(dst, sx, sy, sw, sh, draw_x, draw_y, shaded_[static_cast<uint8_t>(SpriteId::Fence)], false);
                } else if (k == TileKind::Tree) {
                    blitSprite2x(dst, sx, sy, sw, sh, draw_x, draw_y, shaded_[static_cast<uint8_t>(SpriteId::Tree)], false);
                } else if (k == TileKind::RoofL) {
                    blitOpaque2x(dst, sx, sy, sw, sh, draw_x, draw_y, shaded_[static_cast<uint8_t>(SpriteId::RoofL)]);
                } else if (k == TileKind::RoofR) {
                    blitOpaque2x(dst, sx, sy, sw, sh, draw_x, draw_y, shaded_[static_cast<uint8_t>(SpriteId::RoofR)]);
                } else if (k == TileKind::Wall) {
                    blitOpaque2x(dst, sx, sy, sw, sh, draw_x, draw_y, shaded_[static_cast<uint8_t>(SpriteId::Wall)]);
                } else if (k == TileKind::Door) {
                    blitOpaque2x(dst, sx, sy, sw, sh, draw_x, draw_y, shaded_[static_cast<uint8_t>(SpriteId::Door)]);
                } else if (k == TileKind::Window) {
                    blitOpaque2x(dst, sx, sy, sw, sh, draw_x, draw_y,
                                 shaded_[static_cast<uint8_t>(night_lamp ? SpriteId::WindowNight : SpriteId::WindowDay)]);
                } else if (k == TileKind::ShipBin) {
                    blitSprite2x(dst, sx, sy, sw, sh, draw_x, draw_y, shaded_[static_cast<uint8_t>(SpriteId::ShipBin)], false);
                } else if (k == TileKind::SeedCrate) {
                    blitSprite2x(dst, sx, sy, sw, sh, draw_x, draw_y, shaded_[static_cast<uint8_t>(SpriteId::SeedCrate)], false);
                }
            }
        }
        const bool walking = (path_head_ < path_len_);
        const int step = walking ? (static_cast<int>(walk_anim_) & 1) : 0;
        SpriteId pid = SpriteId::PlayerDown0;
        bool flip_x = false;
        if (dir_ == 0) pid = step ? SpriteId::PlayerDown1 : SpriteId::PlayerDown0;
        else if (dir_ == 1) pid = step ? SpriteId::PlayerUp1 : SpriteId::PlayerUp0;
        else if (dir_ == 2) pid = step ? SpriteId::PlayerSide1 : SpriteId::PlayerSide0;
        else { pid = step ? SpriteId::PlayerSide1 : SpriteId::PlayerSide0; flip_x = true; }
        const int pdx = static_cast<int>(px_ * kTilePx) - cam_left;
        const int pdy = static_cast<int>(py_ * kTilePx) - cam_top - (step ? 2 : 0);
        blitSprite2x(dst, sx, sy, sw, sh, pdx, pdy, shaded_[static_cast<uint8_t>(pid)], flip_x);
#endif

        // 4. Rainy day streaks (Spring/Summer/Fall) OR seasonal ambient particles (petals / leaves / Winter snowfall!)
        if (raining_ && season != 3) {
            const uint16_t rain_be = rgb565be(160, 210, 255);
            const int rt = static_cast<int>(time_sec_ * 260.0f);
            for (int i = 0; i < 42; ++i) {
                const int span_x = kScreenW + 60;
                const int rx = (((i * 79 - rt) % span_x) + span_x) % span_x - 30;
                const int ry = ((i * 53 + rt * 2) % kScreenH);
                for (int l = 0; l < 6; ++l) {
                    const int px = rx - l, py = ry + l * 2;
                    if (py >= sy && py < strip_end && px >= sx && px < x_end) {
                        dst[(py - sy) * sw + (px - sx)] = rain_be;
                    }
                }
            }
        } else if (season != 1) {
            const uint16_t pcol = (season == 0) ? rgb565be(255, 192, 214) // spring sakura petals
                                : (season == 2) ? rgb565be(238, 134, 42)  // fall amber leaves
                                                : rgb565be(246, 252, 255); // winter snowflakes
            const int spd_x = (season == 3) ? 28 : 44;
            const int spd_y = (season == 3) ? 46 : 34;
            const int pt_t = static_cast<int>(time_sec_ * spd_y);
            const int pt_x = static_cast<int>(time_sec_ * spd_x);
            const int cnt = (season == 3) ? (raining_ ? 52 : 28) : 16;
            for (int i = 0; i < cnt; ++i) {
                const int px = (i * 97 + pt_x + ((i & 3) * 17)) % kScreenW;
                const int py = (i * 61 + pt_t) % kScreenH;
                if (py + 2 <= sy || py >= strip_end || px + 2 <= sx || px >= x_end) continue;
                hud::fillRectInStrip(dst, sx, sy, sw, sh, px, py, 2, 2, pcol);
            }
        }

        // 5. Particles & floating popups
        for (const auto& pt : particles_) {
            if (pt.life <= 0.0f) continue;
            const int px = static_cast<int>(pt.x) - cam_left;
            const int py = static_cast<int>(pt.y) - cam_top;
            hud::fillRectInStrip(dst, sx, sy, sw, sh, px - 1, py - 1, 3, 3, pt.color_be);
        }
        for (const auto& pp : popups_) {
            if (pp.life <= 0.0f) continue;
            const int tw = hud::measureStardewText(pp.text, 1);
            const int px = static_cast<int>(pp.x) - cam_left - tw / 2;
            const int py = static_cast<int>(pp.y) - cam_top;
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, px, py, 1, pp.text, pp.color_be);
        }
    }

    // 6. Option A: Authentic Stardew Valley Round-Screen Arc HUD + Real Stardew Bitmap Font!
    const uint16_t wood_ol   = rgb565be(78, 35, 11);
    const uint16_t wood_hi   = rgb565be(224, 148, 66);
    const uint16_t wood_mid  = rgb565be(174, 94, 35);
    const uint16_t wood_dk   = rgb565be(124, 58, 22);
    const uint16_t parch_top = rgb565be(246, 214, 156);
    const uint16_t parch_bot = rgb565be(232, 186, 116);
    const uint16_t parch_lip = rgb565be(204, 150, 82);
    const uint16_t ink_dk    = rgb565be(64, 26, 10);
    const uint16_t ink_gold  = rgb565be(164, 26, 18);
    const uint16_t cream_hi  = rgb565be(252, 236, 198);
    const uint16_t slot_red  = rgb565be(218, 38, 32);

    auto draw_wood_box = [&](int rx, int ry, int rw, int rh, bool active_red = false) {
        if (ry >= strip_end || ry + rh <= sy) return;
        if (active_red) {
            hud::fillRectInStrip(dst, sx, sy, sw, sh, rx, ry, rw, rh, slot_red);
            rx += 2; ry += 2; rw -= 4; rh -= 4;
        }
        hud::fillRectInStrip(dst, sx, sy, sw, sh, rx + 1, ry, rw - 2, rh, wood_ol);
        hud::fillRectInStrip(dst, sx, sy, sw, sh, rx, ry + 1, rw, rh - 2, wood_ol);
        hud::fillRectInStrip(dst, sx, sy, sw, sh, rx + 1, ry + 1, rw - 2, rh - 2, wood_mid);
        hud::fillRectInStrip(dst, sx, sy, sw, sh, rx + 1, ry + 1, rw - 2, 2, wood_hi);
        hud::fillRectInStrip(dst, sx, sy, sw, sh, rx + 1, ry + 1, 2, rh - 2, wood_hi);
        hud::fillRectInStrip(dst, sx, sy, sw, sh, rx + 1, ry + rh - 3, rw - 2, 2, wood_dk);
        hud::fillRectInStrip(dst, sx, sy, sw, sh, rx + rw - 3, ry + 1, 2, rh - 2, wood_dk);
        hud::fillRectInStrip(dst, sx, sy, sw, sh, rx + 3, ry + 3, rw - 6, rh - 6, parch_lip);
        const int ix = rx + 4, iy = ry + 4, iw = rw - 8, ih = rh - 8;
        // Authentic Stardew parchment: smooth uniform body + subtle top/bottom inner bevel (no hard 50/50 seam!)
        hud::fillRectInStrip(dst, sx, sy, sw, sh, ix, iy, iw, ih, parch_top);
        if (ih > 6) {
            hud::fillRectInStrip(dst, sx, sy, sw, sh, ix, iy, iw, 2, cream_hi);
            hud::fillRectInStrip(dst, sx, sy, sw, sh, ix, iy + ih - 3, iw, 3, parch_bot);
        }
    };

    auto draw_weather_mini = [&](int ix, int iy) {
        if (iy >= strip_end || iy + 12 <= sy) return;
#ifdef HAS_MOONLIGHT_ASSETS
        const int wi = raining_ ? (season == 3 ? 2 : 1) : 0;
        hud::blitScaledInStrip(dst, sx, sy, sw, sh, ix - 2, iy, 15, 10,
                               mv_assets::kWeatherIcons + wi * (mv_assets::kMiniIconW * mv_assets::kMiniIconH),
                               mv_assets::kMiniIconW, mv_assets::kMiniIconH, kTransparentBe);
#else
        if (!raining_) {
            hud::fillRectInStrip(dst, sx, sy, sw, sh, ix + 1, iy + 1, 8, 8, rgb565be(236, 138, 22));
        } else {
            hud::fillRectInStrip(dst, sx, sy, sw, sh, ix + 1, iy + 1, 8, 5, rgb565be(96, 118, 148));
        }
#endif
    };

#ifndef HAS_MOONLIGHT_ASSETS
    auto draw_centered_sd = [&](int y, int scale, const char* txt, uint16_t col, uint16_t sh_col) {
        const int tw = hud::measureStardewText(txt, scale);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - tw / 2, y, scale, txt, col, true, sh_col);
    };
#endif

#ifdef HAS_MOONLIGHT_ASSETS
    // Top 12 o'clock: Real Stardew Clock Widget (72x64 @ 1.6x = 115x102), pre-scaled in internal SRAM!
    const int clk_w = 115, clk_h = 102;
    const int clk_x = 234 - 120 / 2, clk_y = 14;
    if (sy < clk_y + clk_h && strip_end > clk_y) {
        if (icon_tools_) {
        for (int t = 0; t < 5; ++t) {
            const uint16_t* src = mv_assets::kToolIcons + t * 256;
            uint16_t* dst_ic = icon_tools_ + t * (24 * 24);
            for (int y = 0; y < 24; ++y) {
                const int sy = (y * 16) / 24;
                for (int x = 0; x < 24; ++x) {
                    const int sx = (x * 16) / 24;
                    dst_ic[y * 24 + x] = src[sy * 16 + sx];
                }
            }
        }
    }
    if (clock_scaled_) {
            const int y0 = std::max(sy, clk_y), y1 = std::min(strip_end, clk_y + clk_h);
            for (int y = y0; y < y1; ++y) {
                const int ry = y - clk_y;
                const int rx0 = std::max<int>(sx - clk_x, clock_x0_[ry]);
                const int rx1 = std::min<int>(x_end - clk_x, clock_x1_[ry]);
                if (rx0 >= rx1) continue;
                const uint16_t* srow = clock_scaled_ + ry * clk_w + rx0;
                uint16_t* drow = dst + (y - sy) * sw + (clk_x + rx0 - sx);
                for (int rx = rx0; rx < rx1; ++rx) {
                    const uint16_t c = *srow++;
                    if (c != kTransparentBe) *drow = c;
                    ++drow;
                }
            }
        } else {
            hud::blitScaledInStrip(dst, sx, sy, sw, sh, clk_x, clk_y, clk_w, clk_h,
                                   mv_assets::kClockBg, mv_assets::kClockW, mv_assets::kClockH, kTransparentBe);
        }
        // Rotating clock hand using cached cos/sin (zero trig inside renderStrip!)
        const int piv_x = clk_x + 35, piv_y = clk_y + 30;
        for (int t = 0; t < 20; ++t) {
            const int hx = piv_x - static_cast<int>(hud_hand_cos_ * t);
            const int hy = piv_y - static_cast<int>(hud_hand_sin_ * t);
            hud::fillRectInStrip(dst, sx, sy, sw, sh, hx, hy, 2, 2, rgb565be(112, 48, 14));
        }
        hud::fillRectInStrip(dst, sx, sy, sw, sh, piv_x - 2, piv_y - 2, 5, 5, rgb565be(238, 162, 48));

        // Season + Day (cached string & width, real Stardew font!)
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, clk_x + 76 - hud_day_w_ / 2, clk_y + 4, 1, hud_day_str_, ink_dk, true, cream_hi);

        // Real Stardew Weather & Season icons from Cursors..png!
        const int wi = raining_ ? (season == 3 ? 2 : 1) : 0; // Sun / Rain Umbrella / Snow
        hud::blitScaledInStrip(dst, sx, sy, sw, sh, clk_x + 46, clk_y + 25, 17, 13,
                               mv_assets::kWeatherIcons + wi * (mv_assets::kMiniIconW * mv_assets::kMiniIconH),
                               mv_assets::kMiniIconW, mv_assets::kMiniIconH, kTransparentBe);
        hud::blitScaledInStrip(dst, sx, sy, sw, sh, clk_x + 85, clk_y + 25, 19, 13,
                               mv_assets::kSeasonIcons + (season & 3u) * (mv_assets::kMiniIconW * mv_assets::kMiniIconH),
                               mv_assets::kMiniIconW, mv_assets::kMiniIconH, kTransparentBe);

        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, clk_x + 76 - hud_time_w_ / 2, clk_y + 43, 1, hud_time_str_, ink_dk, true, cream_hi);
        if (realtime_clock_) {
            const uint16_t scol = time_synced_ ? rgb565be(64, 218, 96) : rgb565be(244, 188, 48);
            hud::fillRectInStrip(dst, sx, sy, sw, sh, clk_x + 104, clk_y + 48, 4, 4, scol);
        }

        // 8-box crimson gold digit odometer (cached!)
        for (int i = 0; i < 8; ++i) {
            if (hud_gold_str_[i] == ' ') continue;
            char ch_s[2] = {hud_gold_str_[i], '\0'};
            const int gx = clk_x + static_cast<int>(mv_assets::kClockDigitCx[i] * 1.6f) - 3;
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, gx, clk_y + 70, 1, ch_s, ink_gold, true, cream_hi);
        }
    }

    // AI toggle badge neatly beside top Clock widget (clear of Left Tool Dock & Energy bar!)
    if (sy < 78 && strip_end > 44) {
        const int ax = 300, ay = 44;
        draw_wood_box(ax, ay, 42, 34);
        uint16_t dot_col = rgb565be(138, 134, 128);
        uint16_t dot_rim = rgb565be(64, 58, 52);
        if (ai_status_ == 2 && ai_enabled_) { dot_col = rgb565be(76, 242, 118); dot_rim = rgb565be(26, 112, 46); }
        else if (ai_status_ == 3) { dot_col = rgb565be(86, 224, 255); dot_rim = rgb565be(24, 96, 136); }
        else if (ai_status_ == 4) { dot_col = rgb565be(246, 86, 82); dot_rim = rgb565be(128, 28, 26); }
        else if (ai_status_ == 0 && !ai_enabled_) { dot_col = rgb565be(248, 198, 72); dot_rim = rgb565be(132, 86, 18); }
        hud::fillRectInStrip(dst, sx, sy, sw, sh, ax + 17, ay + 6, 8, 8, dot_rim);
        hud::fillRectInStrip(dst, sx, sy, sw, sh, ax + 18, ay + 7, 6, 6, dot_col);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, ax + 21 - hud_ai_w_ / 2, ay + 15, 1, "AI", ink_dk, true, cream_hi);
    }

    // Left curved vertical 5-slot Stardew Tool Dock (Axe, Hoe, WaterCan, Pickaxe, Scythe)!
    if (sy < 340 && strip_end > 128) {
        static constexpr int kToolX[5] = {32, 20, 16, 20, 32};
        static constexpr int kToolY[5] = {130, 172, 214, 256, 298};
        for (int i = 0; i < 5; ++i) {
            const int rx = kToolX[i], ry = kToolY[i];
            if (ry >= strip_end || ry + 40 <= sy) continue;
            draw_wood_box(rx, ry, 40, 40, active_tool_ == static_cast<ToolKind>(i));
            if (icon_tools_) {
                const int icx = rx + 8, icy = ry + 7;
                const int y0 = std::max(sy, icy), y1 = std::min(strip_end, icy + 24);
                const int x0 = std::max(sx, icx), x1 = std::min(x_end, icx + 24);
                const uint16_t* ic = icon_tools_ + i * (24 * 24);
                for (int y = y0; y < y1; ++y) {
                    const uint16_t* srow = ic + (y - icy) * 24 + (x0 - icx);
                    uint16_t* drow = dst + (y - sy) * sw + (x0 - sx);
                    for (int x = x0; x < x1; ++x) {
                        const uint16_t c = *srow++;
                        if (c != kTransparentBe) *drow = c;
                        ++drow;
                    }
                }
            } else {
                hud::blitScaledInStrip(dst, sx, sy, sw, sh, rx + 8, ry + 7, 24, 24,
                                       mv_assets::kToolIcons + i * 256, 16, 16, kTransparentBe);
            }
            if (i == 2) {
                // Live blue water gauge inside Watering Can slot!
                const int wbw = 26;
                hud::fillRectInStrip(dst, sx, sy, sw, sh, rx + 7, ry + 31, wbw, 5, rgb565be(52, 32, 18));
                const int wf = (water_ * (wbw - 2)) / std::max(1, maxWaterCap());
                if (wf > 0) hud::fillRectInStrip(dst, sx, sy, sw, sh, rx + 8, ry + 32, wf, 3, rgb565be(64, 174, 252));
            }
        }
    }

    // Right 3 o'clock: Authentic Stardew vertical E Energy bar!
    if (sy < 290 && strip_end > 176) {
        const int ex = 426, ey = 176, ew = 20, eh = 112;
        draw_wood_box(ex, ey, ew, eh);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, ex + ew / 2 - hud_e_w_ / 2, ey + 2, 1, "E", rgb565be(120, 52, 8), true, cream_hi);
        const int bx = ex + 6, by = ey + 20, bw = 8, bh = eh - 26;
        hud::fillRectInStrip(dst, sx, sy, sw, sh, bx - 1, by - 1, bw + 2, bh + 2, rgb565be(64, 34, 16));
        const int fill_h = std::clamp((energy_ * bh) / max_energy_, 0, bh);
        if (fill_h > 0) {
            const uint16_t e_fg = (energy_ > max_energy_ * 45 / 100) ? rgb565be(82, 216, 46)
                                : (energy_ > max_energy_ * 20 / 100) ? rgb565be(244, 198, 48)
                                                                     : rgb565be(232, 72, 46);
            const uint16_t e_hi = (energy_ > max_energy_ * 45 / 100) ? rgb565be(156, 246, 118) : cream_hi;
            hud::fillRectInStrip(dst, sx, sy, sw, sh, bx, by + bh - fill_h, bw, fill_h, e_fg);
            hud::fillRectInStrip(dst, sx, sy, sw, sh, bx, by + bh - fill_h, 2, fill_h, e_hi);
        }
        // Authentic red HP bar next to Energy bar while exploring the Mine!
        if (in_mine_) {
            const int hx = ex - 22, hbx = hx + 6;
            draw_wood_box(hx, ey, ew, eh);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, hx + 6, ey + 2, 1, "H", rgb565be(168, 28, 28), true, cream_hi);
            hud::fillRectInStrip(dst, sx, sy, sw, sh, hbx - 1, by - 1, bw + 2, bh + 2, rgb565be(64, 34, 16));
            const int hfh = std::clamp((hp_ * bh) / max_hp_, 0, bh);
            if (hfh > 0) hud::fillRectInStrip(dst, sx, sy, sw, sh, hbx, by + bh - hfh, bw, hfh, rgb565be(228, 56, 48));
        }
    }
    // Live Stardew Fishing Green-Bar Minigame overlay!
    if (fish_state_ == FishState::Minigame && sy < 326 && strip_end > 136) {
        constexpr int fx = 344, fy = 140, fw = 42, fh = 180;
        draw_wood_box(fx, fy, fw, fh);
        hud::fillRectInStrip(dst, sx, sy, sw, sh, fx + 6, fy + 8, 18, fh - 16, rgb565be(42, 112, 176));
        const int inner_h = fh - 16;
        const int bar_h_px = static_cast<int>((0.28f + skillLevel(1) * 0.01f) * inner_h);
        const int bar_y_px = fy + 8 + static_cast<int>(fish_bar_y_ * inner_h);
        hud::fillRectInStrip(dst, sx, sy, sw, sh, fx + 7, bar_y_px, 16, bar_h_px, rgb565be(82, 224, 72));
        const int tgt_y_px = fy + 8 + static_cast<int>(fish_tgt_y_ * inner_h) - 5;
        hud::fillRectInStrip(dst, sx, sy, sw, sh, fx + 9, tgt_y_px, 12, 10, rgb565be(255, 224, 72));
        // Catch Progress Gauge
        hud::fillRectInStrip(dst, sx, sy, sw, sh, fx + 28, fy + 8, 8, inner_h, rgb565be(42, 28, 18));
        const int pfh = std::clamp(static_cast<int>(fish_prog_ * inner_h), 0, inner_h);
        hud::fillRectInStrip(dst, sx, sy, sw, sh, fx + 28, fy + 8 + inner_h - pfh, 8, pfh, rgb565be(112, 246, 86));
    }

    // Real-time DeepSeek decision reason bubble right above the Option B toolbar!
    const bool show_ai_bubble = (ui_mode_ == UiMode::None && sleep_banner_ <= 0.0f && nap_banner_ <= 0.0f)
        && ((ai_reason_timer_ > 0.0f && ai_reason_[0])
            || (ai_enabled_ && (ai_status_ == 1 || ai_status_ == 3 || ai_status_ == 4)));
    if (show_ai_bubble && sy < 370 && strip_end > 338) {
        const char* btxt = ai_reason_;
        int btw = ai_reason_w_;
        if (!(ai_reason_timer_ > 0.0f && ai_reason_[0])) {
            if (ai_status_ == 3) btxt = "Thinking...";
            else if (ai_status_ == 1) btxt = "Wi-Fi connecting...";
            else btxt = "HTTP error, retry";
            btw = hud::measureStardewText(btxt, 1);
        }
        const int bw = std::clamp(btw + 30, 96, 336);
        const int bh = 30;
        const int bx = 234 - bw / 2;
        const int by = 338;
        draw_wood_box(bx, by, bw, bh);
        const bool pulse = ((static_cast<int>(time_sec_ * 4.0f) & 1) == 0);
        uint16_t dcol = rgb565be(76, 242, 118);
        if (ai_status_ == 3) dcol = pulse ? rgb565be(86, 224, 255) : rgb565be(42, 152, 208);
        else if (ai_status_ == 4) dcol = rgb565be(246, 86, 82);
        else if (ai_status_ == 1) dcol = rgb565be(248, 198, 72);
        hud::fillRectInStrip(dst, sx, sy, sw, sh, bx + 10, by + 11, 7, 7, rgb565be(64, 34, 16));
        hud::fillRectInStrip(dst, sx, sy, sw, sh, bx + 11, by + 12, 5, 5, dcol);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, bx + 22, by + 6, 1, btxt, ink_dk, true, cream_hi);
    }

    // Bottom 6 o'clock: Classic horizontal 5-slot Stardew Seed/Bag dock (4 crop slots + Sell basket)
    constexpr int kBarW = 5 * 42 + 10; // 220
    constexpr int kBarH = 48;
    constexpr int kBarX = 234 - kBarW / 2; // 124
    constexpr int kBarY = 382;
    if (sy < kBarY + kBarH && strip_end > kBarY) {
        draw_wood_box(kBarX, kBarY, kBarW, kBarH);
        const int base = cropBaseIndex();
        for (int i = 0; i < 5; ++i) {
            const int scx = kBarX + 26 + i * 42;
            const int scy = kBarY + 24;
            const int sz = 40;
            const int rx = scx - sz / 2, ry = scy - sz / 2;
            if (ry >= strip_end || ry + sz <= sy) continue;

            const bool is_active = (i < 4 && active_tool_ == ToolKind::Seed && selected_crop_ == (base + i));
            draw_wood_box(rx, ry, sz, sz, is_active);

            const int icx = scx - 12, icy = scy - 12;
            const int y0 = std::max(sy, icy), y1 = std::min(strip_end, icy + 24);
            const int x0 = std::max(sx, icx), x1 = std::min(x_end, icx + 24);
            const uint16_t* ic = (i < 4) ? icon_crops_[base + i] : icon_egg_;
            for (int y = y0; y < y1; ++y) {
                const uint16_t* srow = ic + (y - icy) * 24 + (x0 - icx);
                uint16_t* drow = dst + (y - sy) * sw + (x0 - sx);
                for (int x = x0; x < x1; ++x) {
                    const uint16_t c = *srow++;
                    if (c != kTransparentBe) *drow = c;
                    ++drow;
                }
            }
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, rx + sz - hud_qty_w_[i] - 5, ry + sz - 15, 1, hud_qty_str_[i], ink_dk, true, cream_hi);
        }
    }
#else
    if (sy < 70 && strip_end > 28) {
        draw_wood_box(128, 28, 212, 42);
        char top1[32];
        std::snprintf(top1, sizeof(top1), "DAY %u  %uG", static_cast<unsigned>(day_), static_cast<unsigned>(gold_));
        draw_centered_sd(42, 1, top1, ink_dk, cream_hi);
    }
#endif

    // Sleep Summary Dialog (fixed horizontal centering + optical icon/text vertical alignment!)
    if (sleep_banner_ > 0.0f && sy < 296 && strip_end > 164) {
        constexpr int bx = 104, by = 166, bw = 260, bh = 128;
        draw_wood_box(bx, by, bw, bh);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh,
                                    kScreenW / 2 - hud_sleep_l1_w_ / 2, 178, 2,
                                    hud_sleep_l1_, ink_gold, true, cream_hi);
        const int pair_w = 10 + 6 + hud_sleep_l2_w_;
        const int ix = kScreenW / 2 - pair_w / 2;
        draw_weather_mini(ix, 221);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, ix + 16, 217, 1, hud_sleep_l2_, ink_dk, true, cream_hi);
        hud::fillRectInStrip(dst, sx, sy, sw, sh, bx + 28, 246, bw - 56, 1, parch_lip);
        hud::fillRectInStrip(dst, sx, sy, sw, sh, bx + 28, 247, bw - 56, 1, cream_hi);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh,
                                    kScreenW / 2 - hud_tap_w_ / 2, 257, 1,
                                    "Tap to continue", ink_dk, true, cream_hi);
    }

    // Real-time Rest/Sleep card (Good Night 22:00-06:00 | Lunch Nap 1h | Power Nap 20m; AI paused!)
    if (nap_banner_ > 0.0f && sy < 306 && strip_end > 162) {
        constexpr int bx = 98, by = 164, bw = 272, bh = 138;
        draw_wood_box(bx, by, bw, bh);
        const char* ntitle = nap_is_night_ ? "Good Night" : (nap_is_midday_ ? "Lunch Nap 1h" : "Power Nap");
        const int tw1 = hud::measureStardewText(ntitle, 2);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - tw1 / 2, 174, 2, ntitle, ink_gold, true, cream_hi);
        const int rem = static_cast<int>(nap_banner_ + 0.99f);
        char nb[40];
        if (nap_is_night_) {
            std::snprintf(nb, sizeof(nb), "Zzz %dh%02dm to 0:00", rem / 3600, (rem % 3600) / 60);
        } else {
            std::snprintf(nb, sizeof(nb), "Zzz %02d:%02d  +%dE", rem / 60, rem % 60, last_nap_gain_);
        }
        const int tw2 = hud::measureStardewText(nb, 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - tw2 / 2, 214, 1, nb, ink_dk, true, cream_hi);
        const char* ai_note = "AI paused (no API cost)";
        const int tw_a = hud::measureStardewText(ai_note, 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - tw_a / 2, 238, 1, ai_note, rgb565be(64, 112, 148), true, cream_hi);
        draw_wood_box(108, 258, 122, 34, false);
        const int tw3 = hud::measureStardewText("Wake Up", 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 169 - tw3 / 2, 267, 1, "Wake Up", ink_dk, true, cream_hi);
        draw_wood_box(238, 258, 122, 34, true);
        const int tw4 = hud::measureStardewText("Owl +1h", 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 299 - tw4 / 2, 267, 1, "Owl +1h", ink_dk, true, cream_hi);
    }

    // Settings Dialog Page 1 (HUGE 38px thumb-friendly buttons, NO Reset button here!)
    if (ui_mode_ == UiMode::Settings && sy < 358 && strip_end > 110) {
        constexpr int bx = 88, by = 112, bw = 292, bh = 244;
        draw_wood_box(bx, by, bw, bh);
        const int t_w = hud::measureStardewText("Settings", 2);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - t_w / 2, 118, 2, "Settings", ink_gold, true, cream_hi);
        auto draw_btn = [&](int rx, int ry, int rw, const char* txt, bool hi) {
            draw_wood_box(rx, ry, rw, 38, hi);
            const int tw = hud::measureStardewText(txt, 1);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, rx + rw / 2 - tw / 2, ry + 11, 1, txt, ink_dk, true, cream_hi);
        };
        draw_btn(106, 158, 124, "Look & Name", false);
        draw_btn(238, 158, 124, in_town_ ? "Back Farm" : "Go Town", in_town_);
        draw_btn(106, 202, 124, "Ranch & Pets", false);
        draw_btn(238, 202, 124, "Journal", bundle_mask_ != 0x0Fu);
        const char* clk_lbl = realtime_clock_ ? (time_synced_ ? "Time: Real (Sync)" : "Time: Real (Wait)") : "Time: Game Fast";
        draw_btn(106, 246, 256, clk_lbl, realtime_clock_);
        draw_btn(106, 290, 146, sfx_muted_ ? "Sound: OFF" : "Sound: ON", !sfx_muted_);
        draw_btn(258, 290, 104, "More...", false);
    }

    // Settings Page 2: System (Real weather city selector + Reset safely tucked at bottom!)
    if (ui_mode_ == UiMode::SettingsMore && sy < 354 && strip_end > 114) {
        draw_wood_box(88, 116, 292, 234);
        const int t_w = hud::measureStardewText("System", 2);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - t_w / 2, 121, 2, "System", ink_gold, true, cream_hi);
        auto draw_sb = [&](int rx, int ry, int rw, int rh, const char* txt, bool hi) {
            draw_wood_box(rx, ry, rw, rh, hi);
            const int tw = hud::measureStardewText(txt, 1);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, rx + rw / 2 - tw / 2, ry + rh / 2 - 8, 1, txt, ink_dk, true, cream_hi);
        };
        char city_lbl[32];
        if (weather_valid_) {
            std::snprintf(city_lbl, sizeof(city_lbl), "City: %s %dC", kCityNames[city_idx_ % kCityCount],
                          static_cast<int>(std::lround(weather_temp_c_)));
        } else {
            std::snprintf(city_lbl, sizeof(city_lbl), "City: %s", kCityNames[city_idx_ % kCityCount]);
        }
        draw_sb(106, 160, 256, 38, city_lbl, weather_valid_);
        draw_sb(106, 204, 256, 38, "Back to Settings", false);
        draw_sb(106, 248, 256, 38, "Close Menu", true);
        draw_sb(134, 296, 200, 32, "Reset Save...", false);
    }

    // Pelican Town NPC Dialog Card with crisp 48x48 Stardew Portrait (2x = 96x96!)
    if (ui_mode_ == UiMode::NpcDialog && sy < 336 && strip_end > 112) {
        const uint8_t ni = active_npc_ & 3u;
        draw_wood_box(78, 116, 312, 216);
        draw_wood_box(92, 130, 104, 104, false);
        const uint16_t* psrc = mv_assets::kTownPortraits + ni * (mv_assets::kPortraitSz * mv_assets::kPortraitSz);
        blitSheet2x(dst, sx, sy, sw, sh, 96, 134, psrc, mv_assets::kPortraitSz, mv_assets::kPortraitSz, false, 0);

        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 208, 132, 2, kNpcNames[ni], ink_gold, true, cream_hi);
        // Authentic Stardew Friendship Hearts (Cursors..png) right under NPC name (0..5)!
        for (int h = 0; h < 5; ++h) {
            if (h < npc_hearts_[ni]) {
                hud::blitScaledInStrip(dst, sx, sy, sw, sh, 208 + h * 15, 159, 13, 11,
                                       mv_assets::kMiniHeart, mv_assets::kMiniHeartW, mv_assets::kMiniHeartH, kTransparentBe);
            } else {
                hud::fillRectInStrip(dst, sx, sy, sw, sh, 210 + h * 15, 161, 9, 7, rgb565be(176, 146, 112));
            }
        }
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 208, 174, 1, kNpcHello[ni], ink_dk, true, cream_hi);

        char detail[36]{};
        char act_lbl[28]{};
        bool act_hi = true;
        if (ni == 0) {
            const auto& cs = kCrops[selected_crop_];
            const uint16_t disc = static_cast<uint16_t>((cs.seed_cost * 4u) / 5u);
            if (isPierreClosedNow()) {
                std::snprintf(detail, sizeof(detail), (day_ % 7 == 3) ? "Closed on Wed!" : "Open 9am - 5pm");
                std::snprintf(act_lbl, sizeof(act_lbl), (day_ % 7 == 3) ? "Closed Wed" : "Closed Now");
                act_hi = false;
            } else {
                std::snprintf(detail, sizeof(detail), "%s (tap pic)", cs.name);
                std::snprintf(act_lbl, sizeof(act_lbl), "Buy +4 (%uG)", static_cast<unsigned>(disc));
            }
        } else if (ni == 1) {
            if (sprinkler_lv_ == 0) {
                std::snprintf(detail, sizeof(detail), "Waters 8 tiles!");
                std::snprintf(act_lbl, sizeof(act_lbl), "Sprinkler 200G");
            } else if (can_lv_ < 3) {
                static constexpr const char* kCn[3] = {"Copper", "Iron", "Gold"};
                std::snprintf(detail, sizeof(detail), "Bigger water can");
                std::snprintf(act_lbl, sizeof(act_lbl), "%s Can %uG", kCn[can_lv_], static_cast<unsigned>(kCanCosts[can_lv_]));
            } else {
                std::snprintf(detail, sizeof(detail), "All upgraded!");
                std::snprintf(act_lbl, sizeof(act_lbl), "Maxed Out");
                act_hi = false;
            }
        } else if (ni == 2) {
            std::snprintf(detail, sizeof(detail), "Gold: %luG", static_cast<unsigned long>(gold_));
            std::snprintf(act_lbl, sizeof(act_lbl), "Open Ranch Shop");
        } else {
            const int qt = day_ % 3;
            if (town_quest_done_) {
                std::snprintf(detail, sizeof(detail), "Thanks, farmer!");
                std::snprintf(act_lbl, sizeof(act_lbl), "Done Today");
                act_hi = false;
            } else if (qt == 0) {
                int tot = 0; for (int c = 0; c < kCropCount; ++c) tot += harvested_[c];
                std::snprintf(detail, sizeof(detail), "Bring 2 crops (%d/2)", std::min(tot, 2));
                std::snprintf(act_lbl, sizeof(act_lbl), tot >= 2 ? "Claim +500G!" : "Need 2 Crops");
                act_hi = (tot >= 2);
            } else if (qt == 1) {
                const int fc = static_cast<int>((fish_caught_ - quest_fish_start_) & 0xFFu);
                std::snprintf(detail, sizeof(detail), "Catch 2 fish (%d/2)", std::min(fc, 2));
                std::snprintf(act_lbl, sizeof(act_lbl), fc >= 2 ? "Claim +450G!" : "Need 2 Fish");
                act_hi = (fc >= 2);
            } else {
                const bool has_ap = (eggs_ > 0 || milk_ > 0 || duck_eggs_ > 0);
                std::snprintf(detail, sizeof(detail), "Bring 1 egg/milk");
                std::snprintf(act_lbl, sizeof(act_lbl), has_ap ? "Claim +400G!" : "Need Egg/Milk");
                act_hi = has_ap;
            }
        }
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 208, 198, 1, detail, rgb565be(96, 56, 28), true, cream_hi);
        if (ni == 0) {
            draw_wood_box(208, 222, 82, 28, !isPierreClosedNow());
            const char* l1 = isPierreClosedNow() ? "Closed" : "SellBag";
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 249 - hud::measureStardewText(l1, 1) / 2, 228, 1, l1, ink_dk, true, cream_hi);
            draw_wood_box(294, 222, 74, 28, !isPierreClosedNow());
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 331 - hud::measureStardewText("Fish$", 1) / 2, 228, 1, "Fish$", ink_dk, true, cream_hi);
        } else if (ni == 2) {
            draw_wood_box(208, 222, 58, 28, true);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 237 - hud::measureStardewText("Hay", 1) / 2, 228, 1, "Hay", ink_dk, true, cream_hi);
            draw_wood_box(270, 222, 98, 28, (ranch_tools_mask_ & 3u) != 3u);
            const char* tl = !(ranch_tools_mask_ & 1u) ? "Pail200" : (!(ranch_tools_mask_ & 2u) ? "Shr250" : "ToolsOK");
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 319 - hud::measureStardewText(tl, 1) / 2, 228, 1, tl, ink_dk, true, cream_hi);
        }

        draw_wood_box(96, 258, 130, 46, act_hi);
        const int aw = hud::measureStardewText(act_lbl, 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 161 - aw / 2, 273, 1, act_lbl, ink_dk, true, cream_hi);
        const bool gifted = (npc_gifted_mask_ & (1u << ni)) != 0;
        draw_wood_box(232, 258, 70, 46, !gifted);
        const char* gl = gifted ? "Sent" : "Gift";
        const int gw = hud::measureStardewText(gl, 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 267 - gw / 2, 273, 1, gl, ink_dk, true, cream_hi);
        draw_wood_box(308, 258, 68, 46, false);
        const int cw = hud::measureStardewText("Close", 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 342 - cw / 2, 273, 1, "Close", ink_dk, true, cream_hi);
    }

    // Farm Map Selection Screen (New Game or Journal 5/5!)
    if (ui_mode_ == UiMode::MapSelect && sy < 374 && strip_end > 94) {
        draw_wood_box(76, 98, 316, 272);
        const int tw = hud::measureStardewText("Choose Map", 2);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - tw / 2, 104, 2, "Choose Map", ink_gold, true, cream_hi);
        for (int m = 0; m < 4; ++m) {
            const int mx = (m & 1) ? 238 : 94;
            const int my = (m < 2) ? 144 : 232;
            draw_wood_box(mx, my, 136, 80, farm_map_ == m);
            hud::blitScaledInStrip(dst, sx, sy, sw, sh, mx + 9, my + 10, 30, 27,
                                   mv_assets::kFarmMapIcons + m * (mv_assets::kFarmMapIconW * mv_assets::kFarmMapIconH),
                                   mv_assets::kFarmMapIconW, mv_assets::kFarmMapIconH, kTransparentBe);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, mx + 44, my + 14, 1, kMapNames[m], ink_dk, true, cream_hi);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, mx + 12, my + 48, 1, kMapDesc[m], rgb565be(96, 56, 28), true, cream_hi);
        }
        draw_wood_box(154, 322, 160, 38, true);
        const char* sl = "Start Farm!";
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - hud::measureStardewText(sl, 1) / 2, 333, 1, sl, ink_dk, true, cream_hi);
    }

    // Stardew Wiki Journal (1/5 Bundles | 2/5 Skills & Prof | 3/5 Workshop Timed | 4/5 Friends | 5/5 Farm & Map)
    if (ui_mode_ == UiMode::Journal && sy < 372 && strip_end > 94) {
        draw_wood_box(78, 98, 312, 268);
        static constexpr const char* kJTitles[5] = {"Bundles 1/5", "Skills 2/5", "Workshop 3/5", "Friends 4/5", "Farm & Map"};
        const char* jt = kJTitles[journal_page_ % 5];
        const int jtw = hud::measureStardewText(jt, 2);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - jtw / 2, 102, 2, jt, ink_gold, true, cream_hi);

        if (journal_page_ == 0) {
            int crops_tot = 0; for (int c = 0; c < kCropCount; ++c) crops_tot += harvested_[c];
            const char* blbls[4];
            char b0[36], b1[36], b2[36], b3[36];
            std::snprintf(b0, sizeof(b0), (bundle_mask_ & 1u) ? "Crops: DONE!" : "Crops: 2 crop (%d/2) +300G", std::min(2, crops_tot));
            std::snprintf(b1, sizeof(b1), (bundle_mask_ & 2u) ? "Ranch: DONE!" : "Ranch: 1 egg/milk +350G");
            std::snprintf(b2, sizeof(b2), (bundle_mask_ & 4u) ? "Ocean: DONE!" : "Ocean: 3 fish (%u/3) +400G", std::min<unsigned>(3, fish_caught_));
            std::snprintf(b3, sizeof(b3), (bundle_mask_ & 8u) ? "Cleanup: DONE!" : "Trash: 3 (%u/3) +450G", std::min<unsigned>(3, trash_));
            blbls[0] = b0; blbls[1] = b1; blbls[2] = b2; blbls[3] = b3;
            for (int r = 0; r < 4; ++r) {
                const int ry = 140 + r * 38;
                const bool done = (bundle_mask_ & (1u << r)) != 0;
                draw_wood_box(96, ry, 276, 34, done);
                const int lw = hud::measureStardewText(blbls[r], 1);
                hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - lw / 2, ry + 9, 1, blbls[r], ink_dk, true, cream_hi);
            }
        } else if (journal_page_ == 1) {
            static constexpr const char* kSn[5] = {"Farm", "Fish", "Forg", "Mine", "Cmbt"};
            for (int r = 0; r < 5; ++r) {
                char sk[32];
                const int lv = skillLevel(r);
                const char* pn = (lv >= 5 && prof_lv5_[r] > 0) ? kProfNames[r][prof_lv5_[r] - 1] : (lv >= 5 ? "Tap!" : "");
                std::snprintf(sk, sizeof(sk), "%s Lv%d %s", kSn[r], lv, pn);
                const int cx = (r == 4) ? 166 : ((r & 1) ? 238 : 96);
                const int cy = (r == 4) ? 208 : (138 + (r >> 1) * 34);
                draw_wood_box(cx, cy, 134, 30, lv >= 5);
                hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, cx + 67 - hud::measureStardewText(sk, 1) / 2, cy + 7, 1, sk, ink_dk, true, cream_hi);
            }
            char mbtn[28];
            std::snprintf(mbtn, sizeof(mbtn), "Mine Fl.%u", static_cast<unsigned>(mine_floor_));
            draw_wood_box(96, 246, 150, 46, true);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 171 - hud::measureStardewText(mbtn, 1) / 2, 261, 1, mbtn, ink_dk, true, cream_hi);
            char tvb[24];
            std::snprintf(tvb, sizeof(tvb), tv_checked_ ? "Luck: %s" : "TV Luck!", kLuckNames[std::clamp<int>(daily_luck_ + 1, 0, 3)]);
            draw_wood_box(252, 246, 120, 46, !tv_checked_);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 312 - hud::measureStardewText(tvb, 1) / 2, 261, 1, tvb, ink_dk, true, cream_hi);
        } else if (journal_page_ == 2) {
            char inv[48];
            std::snprintf(inv, sizeof(inv), "W:%u S:%u C:%u B:%u A:%u",
                          static_cast<unsigned>(wood_), static_cast<unsigned>(stone_),
                          static_cast<unsigned>(coal_), static_cast<unsigned>(bars_),
                          static_cast<unsigned>(artisan_));
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - hud::measureStardewText(inv, 1) / 2, 142, 1, inv, rgb565be(86, 48, 20), true, cream_hi);
            const char* base_lbl[5] = {"Furn 15S+5Cu", "Mayo 15W+15S", "Chs 20W+15S", "Keg 25W+2B", "Pot 15W+1B"};
            char cbuf[5][24];
            for (int m = 0; m < 4; ++m) {
                if ((machines_mask_ & (1u << m)) == 0) std::snprintf(cbuf[m], sizeof(cbuf[m]), "%s", base_lbl[m]);
                else if (machine_ready_mask_ & (1u << m)) std::snprintf(cbuf[m], sizeof(cbuf[m]), "%s READY!", kMachineNames[m]);
                else if (machine_sec_[m] > 0) std::snprintf(cbuf[m], sizeof(cbuf[m]), "%s %us", kMachineNames[m], static_cast<unsigned>(machine_sec_[m]));
                else std::snprintf(cbuf[m], sizeof(cbuf[m]), "%s: OK", kMachineNames[m]);
                const int cx = (m & 1) ? 238 : 96;
                const int cy = 172 + (m >> 1) * 42;
                draw_wood_box(cx, cy, 134, 38, (machine_ready_mask_ & (1u << m)) != 0 || (machines_mask_ & (1u << m)) != 0);
                hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, cx + 67 - hud::measureStardewText(cbuf[m], 1) / 2, cy + 11, 1, cbuf[m], ink_dk, true, cream_hi);
            }
            const char* potl = (machines_mask_ & 16u) ? "CrabPot: OK" : base_lbl[4];
            draw_wood_box(96, 256, 134, 40, (machines_mask_ & 16u) != 0);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 163 - hud::measureStardewText(potl, 1) / 2, 268, 1, potl, ink_dk, true, cream_hi);
            const char* rlbl = machine_ready_mask_ ? "Collect!" : "Start Work";
            draw_wood_box(238, 256, 134, 40, true);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 305 - hud::measureStardewText(rlbl, 1) / 2, 268, 1, rlbl, ink_dk, true, cream_hi);
        } else if (journal_page_ == 3) {
            for (int i = 0; i < 4; ++i) {
                const int ry = 140 + i * 38;
                const bool sent = (npc_gifted_mask_ & (1u << i)) != 0 || npc_gifts_week_[i] >= 2;
                draw_wood_box(96, ry, 276, 34, sent);
                char fl[40];
                std::snprintf(fl, sizeof(fl), "%s  %u/10H  %u/2w", kNpcNames[i], static_cast<unsigned>(npc_hearts_[i]), static_cast<unsigned>(npc_gifts_week_[i]));
                hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 108, ry + 9, 1, fl, ink_dk, true, cream_hi);
                const char* gl = (npc_gifts_week_[i] >= 2) ? "Max" : (sent ? "Sent" : "Gift");
                hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 314, ry + 9, 1, gl, ink_dk, true, cream_hi);
            }
        } else {
            auto draw_fbtn = [&](int fx, int fy, const char* txt, bool hi) {
                draw_wood_box(fx, fy, 134, 42, hi);
                hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, fx + 67 - hud::measureStardewText(txt, 1) / 2, fy + 13, 1, txt, ink_dk, true, cream_hi);
            };
            draw_fbtn(96, 142, "Enter Coop", true);
            draw_fbtn(238, 142, "Enter Mine", true);
            draw_fbtn(96, 196, greenhouse_ ? "Greenhouse" : "GH Locked", greenhouse_ != 0);
            draw_fbtn(238, 196, kMapNames[farm_map_ & 3u], false);
            draw_fbtn(96, 250, "Recycle x3", trash_ >= 3);
            draw_fbtn(238, 250, "Sell Fish$", (fish_bag_[0] + fish_bag_[1] + fish_bag_[2] + fish_bag_[3]) > 0);
        }
        auto draw_jnav = [&](int rx, int rw_n, const char* txt, bool hi) {
            draw_wood_box(rx, 304, rw_n, 42, hi);
            const int nw = hud::measureStardewText(txt, 1);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, rx + rw_n / 2 - nw / 2, 317, 1, txt, ink_dk, true, cream_hi);
        };
        draw_jnav(96, 82, "Prev", false);
        draw_jnav(184, 96, "Close", true);
        draw_jnav(286, 86, "Next", false);
    }

    // Cozy Rest & Eat Menu (Snacks, Hot Meals, Bench Tea, Stardrop Ale — zero forced bed naps!)
    if (ui_mode_ == UiMode::RestMenu && sy < 370 && strip_end > 104) {
        draw_wood_box(80, 106, 308, 260);
        const int rt_w = hud::measureStardewText("Rest & Eat", 2);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - rt_w / 2, 109, 2, "Rest & Eat", ink_gold, true, cream_hi);
        char sub[40];
        std::snprintf(sub, sizeof(sub), "Energy %d/%d  (%luG)", energy_, max_energy_, static_cast<unsigned long>(gold_));
        const int sw_t = hud::measureStardewText(sub, 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - sw_t / 2, 142, 1, sub, rgb565be(86, 48, 20), true, cream_hi);

        const uint8_t stock[4] = {snacks_, meals_, tea_, drinks_};
        for (int r = 0; r < 4; ++r) {
            const int ry = 160 + r * 40;
            draw_wood_box(96, ry, 276, 36, stock[r] > 0);
            char lbl[40];
            if (stock[r] > 0) {
                std::snprintf(lbl, sizeof(lbl), "%s x%u  +%uE", kRestNames[r],
                              static_cast<unsigned>(stock[r]), static_cast<unsigned>(kRestGains[r]));
            } else {
                std::snprintf(lbl, sizeof(lbl), "Buy %s %uG (+%uE)", kRestNames[r],
                              static_cast<unsigned>(kRestCosts[r]), static_cast<unsigned>(kRestGains[r]));
            }
            const int lw = hud::measureStardewText(lbl, 1);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - lw / 2, ry + 10, 1, lbl, ink_dk, true, cream_hi);
        }
        draw_wood_box(144, 320, 180, 34, false);
        const int clw = hud::measureStardewText("Close", 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - clw / 2, 329, 1, "Close", ink_dk, true, cream_hi);
    }

    // Dedicated Safe Reset Confirmation Dialog (Cancel is HUGE & highlighted!)
    if (ui_mode_ == UiMode::ResetConfirm && sy < 338 && strip_end > 122) {
        draw_wood_box(84, 124, 300, 212);
        const int t_w = hud::measureStardewText("Reset Farm?", 2);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - t_w / 2, 134, 2, "Reset Farm?", rgb565be(196, 48, 36), true, cream_hi);
        const int m_w = hud::measureStardewText("This erases current save", 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - m_w / 2, 174, 1, "This erases current save", ink_dk, true, cream_hi);
        draw_wood_box(100, 206, 268, 46, true);
        const int c_w = hud::measureStardewText("CANCEL (Keep Save)", 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - c_w / 2, 221, 1, "CANCEL (Keep Save)", ink_dk, true, cream_hi);
        draw_wood_box(138, 270, 192, 36);
        const int r_w = hud::measureStardewText("Erase & Start New", 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - r_w / 2, 280, 1, "Erase & Start New", rgb565be(176, 42, 34), true, cream_hi);
    }

    // Phase 1: Farmer Creator (Paginated 4 pages with HUGE 38-42px thumb-friendly buttons!)
    if (ui_mode_ == UiMode::CreatorLook && sy < 374 && strip_end > 94) {
        draw_wood_box(78, 96, 312, 274);
        char ct[24];
        std::snprintf(ct, sizeof(ct), "Creator %u/4", static_cast<unsigned>(creator_page_ + 1));
        const int tw = hud::measureStardewText(ct, 2);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - tw / 2, 99, 2, ct, ink_gold, true, cream_hi);
        draw_wood_box(96, 130, 276, 68);
        const int pfi = (preview_dir_ % 3) * 2;
        const uint16_t* pf_src = (custom_farmer_ ? custom_farmer_ : mv_assets::kFarmer) + pfi * 512;
        blitSheet2x(dst, sx, sy, sw, sh, 144, 132, pf_src, 16, 32, false, 0);
        if (pet_choice_ == 0 || pet_choice_ == 2) {
            blitSheet2x(dst, sx, sy, sw, sh, pet_choice_ == 2 ? 228 : 254, 132, mv_assets::kCat, 32, 32, false, 0);
        }
        if (pet_choice_ == 1 || pet_choice_ == 2) {
            blitSheet2x(dst, sx, sy, sw, sh, pet_choice_ == 2 ? 286 : 254, 132, mv_assets::kDog, 32, 32, false, 0);
        }
        auto draw_big_opt = [&](int ry, const char* lbl) {
            draw_wood_box(96, ry, 276, 38);
            // Big tactile - / + caps on left & right!
            draw_wood_box(98, ry + 2, 46, 34);
            draw_wood_box(324, ry + 2, 46, 34);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 117, ry + 11, 1, "-", ink_gold, true, cream_hi);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 343, ry + 11, 1, "+", ink_gold, true, cream_hi);
            const int lw = hud::measureStardewText(lbl, 1);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - lw / 2, ry + 11, 1, lbl, ink_dk, true, cream_hi);
        };
        char b0[24], b1[24];
        static constexpr const char* kPetLbl[3] = {"Cat", "Dog", "Both"};
        if (creator_page_ == 0) {
            std::snprintf(b0, sizeof(b0), "Body: %s", char_gender_ ? "Girl" : "Boy");
            std::snprintf(b1, sizeof(b1), "Skin: %u / 6", static_cast<unsigned>(char_skin_ + 1));
        } else if (creator_page_ == 1) {
            std::snprintf(b0, sizeof(b0), "Hair: %u / 12", static_cast<unsigned>(char_hair_ + 1));
            std::snprintf(b1, sizeof(b1), "Hair Dye: %u / 8", static_cast<unsigned>(char_hair_col_ + 1));
        } else if (creator_page_ == 2) {
            std::snprintf(b0, sizeof(b0), "Shirt: %u / 12", static_cast<unsigned>(char_shirt_ + 1));
            if (char_hat_ == 0) std::snprintf(b1, sizeof(b1), "Hat: None");
            else std::snprintf(b1, sizeof(b1), "Hat: %u / 7", static_cast<unsigned>(char_hat_));
        } else {
            std::snprintf(b0, sizeof(b0), "Pants: %u / 6", static_cast<unsigned>(char_pants_ + 1));
            std::snprintf(b1, sizeof(b1), "Pet: %s", kPetLbl[pet_choice_ % 3]);
        }
        draw_big_opt(206, b0);
        draw_big_opt(252, b1);

        auto draw_nav = [&](int rx, int rw_n, const char* txt, bool hi) {
            draw_wood_box(rx, 302, rw_n, 42, hi);
            const int nw = hud::measureStardewText(txt, 1);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, rx + rw_n / 2 - nw / 2, 315, 1, txt, ink_dk, true, cream_hi);
        };
        draw_nav(96, 82, "Prev", false);
        draw_nav(184, 92, "Names", false);
        draw_nav(282, 90, creator_page_ < 3 ? "Next" : "Done!", creator_page_ == 3);
    }

    // Phase 1: Names Screen (HUGE 42px rows!)
    if (ui_mode_ == UiMode::CreatorNames && sy < 370 && strip_end > 98) {
        draw_wood_box(84, 100, 300, 266);
        const int tw = hud::measureStardewText("Farm Names", 2);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - tw / 2, 106, 2, "Farm Names", ink_gold, true, cream_hi);
        auto draw_nrow = [&](int ry, const char* key, const char* val) {
            draw_wood_box(102, ry, 264, 42);
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%s: %s", key, val);
            const int lw = hud::measureStardewText(buf, 1);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - lw / 2, ry + 13, 1, buf, ink_dk, true, cream_hi);
        };
        draw_nrow(148, "Farmer", farmer_name_);
        draw_nrow(198, "Farm", farm_name_);
        draw_nrow(248, "Pet", pet_name_);
        draw_wood_box(102, 304, 124, 42);
        const int lw = hud::measureStardewText("Look", 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 164 - lw / 2, 317, 1, "Look", ink_dk, true, cream_hi);
        draw_wood_box(242, 304, 124, 42, true);
        const int dw = hud::measureStardewText("Done!", 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 304 - dw / 2, 317, 1, "Done!", ink_dk, true, cream_hi);
    }

    // Phase 1: Touch ASCII Keyboard
    if (ui_mode_ == UiMode::Keyboard && sy < 344 && strip_end > 122) {
        draw_wood_box(68, 124, 332, 218);
        draw_wood_box(84, 134, 300, 28, true);
        const char* ftitle = (edit_field_ == 0) ? "Farmer" : (edit_field_ == 1) ? "Farm" : "Pet";
        char ibuf[32];
        std::snprintf(ibuf, sizeof(ibuf), "%s: %s%s", ftitle, kbd_buf_, (static_cast<int>(time_sec_ * 2.0f) & 1) ? "_" : "");
        const int iw = hud::measureStardewText(ibuf, 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - iw / 2, 140, 1, ibuf, ink_dk, true, cream_hi);
        static constexpr const char* kRows[3] = {"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
        for (int r = 0; r < 3; ++r) {
            const int x0 = (r == 0) ? 84 : 99;
            const int ry = 170 + r * 36;
            for (int c = 0; kRows[r][c]; ++c) {
                const int kx = x0 + c * 30;
                draw_wood_box(kx, ry, 28, 32);
                char ks[2] = {static_cast<char>((!kbd_upper_ && kbd_buf_[0]) ? (kRows[r][c] + 32) : kRows[r][c]), '\0'};
                const int kw = hud::measureStardewText(ks, 1);
                hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kx + 14 - kw / 2, ry + 8, 1, ks, ink_dk, true, cream_hi);
            }
        }
        draw_wood_box(312, 242, 66, 32);
        const int bw = hud::measureStardewText("DEL", 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 345 - bw / 2, 250, 1, "DEL", ink_dk, true, cream_hi);

        auto draw_kb = [&](int kx, int kw_b, const char* txt, bool hi) {
            draw_wood_box(kx, 282, kw_b, 34, hi);
            const int tw_b = hud::measureStardewText(txt, 1);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kx + kw_b / 2 - tw_b / 2, 291, 1, txt, ink_dk, true, cream_hi);
        };
        draw_kb(84, 72, "CLR", false);
        draw_kb(162, 72, kbd_upper_ ? "ABC" : "abc", kbd_upper_);
        draw_kb(240, 54, "SPC", false);
        draw_kb(300, 80, "OK", true);
    }

    // Phase 2: Ranch & Pets Shop (Paginated 3 pages, HUGE 272x42 cards with live sprites!)
    if (ui_mode_ == UiMode::Ranch && sy < 370 && strip_end > 96) {
        draw_wood_box(82, 98, 304, 266);
        char rt[32];
        std::snprintf(rt, sizeof(rt), "Ranch %u/3  %luG", static_cast<unsigned>(ranch_page_ + 1), static_cast<unsigned long>(gold_));
        const int rw = hud::measureStardewText(rt, 1);
        hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, kScreenW / 2 - rw / 2, 111, 1, rt, ink_gold, true, cream_hi);
        auto blit_ic32 = [&](int dx, int dy, const uint16_t* ic32) {
            if (!ic32) return;
            for (int py = 0; py < 32; ++py) {
                const int yy = dy + py;
                if (yy < sy || yy >= strip_end) continue;
                for (int px = 0; px < 32; ++px) {
                    const int xx = dx + px;
                    if (xx < sx || xx >= x_end) continue;
                    const uint16_t c = ic32[py * 32 + px];
                    if (c != kTransparentBe) dst[(yy - sy) * sw + (xx - sx)] = c;
                }
            }
        };
        auto draw_rcard = [&](int ry, const char* l1, const uint16_t* ic16, const uint16_t* ic32, bool owned) {
            draw_wood_box(98, ry, 272, 42, owned);
            if (ic16) blitSheet2x(dst, sx, sy, sw, sh, 106, ry + 5, ic16, 16, 16, false, 0);
            else if (ic32) blit_ic32(106, ry + 5, ic32);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, 148, ry + 13, 1, l1, ink_dk, true, cream_hi);
        };
        char sbuf[32];
        if (ranch_page_ == 0) {
            const uint8_t b0 = chicken_breed_[0] & 3u, b1 = chicken_breed_[1] & 3u;
            std::snprintf(sbuf, sizeof(sbuf), "Chick 1: %s (tap)", kChickenBreedNames[b0]);
            draw_rcard(144, sbuf, mv_assets::kChickenBreeds + b0 * 1024, nullptr, false);
            std::snprintf(sbuf, sizeof(sbuf), "Chick 2: %s (tap)", kChickenBreedNames[b1]);
            draw_rcard(192, sbuf, mv_assets::kChickenBreeds + b1 * 1024, nullptr, false);
            draw_rcard(240, duck_owned_ ? "Duck: OWNED" : "Buy Duck  300G", mv_assets::kDuck, nullptr, duck_owned_ != 0);
        } else if (ranch_page_ == 1) {
            draw_rcard(144, rabbit_owned_ ? "Bunny: OWNED" : "Buy Bunny  450G", mv_assets::kRabbit, nullptr, rabbit_owned_ != 0);
            draw_rcard(192, cow_breed_ ? "Cow Coat: Brown" : "Cow Coat: White", nullptr, cow_breed_ ? mv_assets::kCowBrown : mv_assets::kCow, true);
            draw_rcard(240, (pasture_mask_ & 1u) ? "Sheep: OWNED" : "Buy Sheep  500G", nullptr, mv_assets::kSheep, (pasture_mask_ & 1u) != 0);
        } else {
            draw_rcard(144, (pasture_mask_ & 2u) ? "Goat: OWNED" : "Buy Goat  650G", nullptr, mv_assets::kGoat, (pasture_mask_ & 2u) != 0);
            draw_rcard(192, (pasture_mask_ & 4u) ? "Pig: OWNED" : "Buy Pig  800G", nullptr, mv_assets::kPig, (pasture_mask_ & 4u) != 0);
            draw_rcard(240, (pasture_mask_ & 8u) ? "Horse: OWNED" : "Buy Horse  1200G", nullptr, mv_assets::kHorse, (pasture_mask_ & 8u) != 0);
        }
        auto draw_rnav = [&](int rx, int rw_n, const char* txt, bool hi) {
            draw_wood_box(rx, 298, rw_n, 42, hi);
            const int tw_n = hud::measureStardewText(txt, 1);
            hud::drawStardewTextInStrip(dst, sx, sy, sw, sh, rx + rw_n / 2 - tw_n / 2, 311, 1, txt, ink_dk, true, cream_hi);
        };
        draw_rnav(98, 86, "Prev", false);
        draw_rnav(190, 88, "Close", true);
        draw_rnav(284, 86, "Next", false);
    }

    // Smooth Stardew-style fade transition when walking between Farm and Pelican Town!
    if (fade_alpha_ > 0.01f) {
        const int keep = std::clamp(256 - static_cast<int>(fade_alpha_ * 256.0f), 0, 256);
        const int n = sw * sh;
        for (int i = 0; i < n; ++i) {
            const uint16_t be = dst[i];
            const uint16_t c = static_cast<uint16_t>((be >> 8) | (be << 8));
            const uint16_t r = static_cast<uint16_t>((((c >> 11) & 31) * keep) >> 8);
            const uint16_t g = static_cast<uint16_t>((((c >> 5) & 63) * keep) >> 8);
            const uint16_t b = static_cast<uint16_t>(((c & 31) * keep) >> 8);
            const uint16_t o = static_cast<uint16_t>((r << 11) | (g << 5) | b);
            dst[i] = static_cast<uint16_t>((o >> 8) | (o << 8));
        }
    }
}

} // namespace farm
