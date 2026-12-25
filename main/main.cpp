#include "audio_sfx.h"
#include "ai_agent.h"
#include "co5300_raw.h"
#include "farm_world.h"

#include <driver/usb_serial_jtag.h>
#include <driver/usb_serial_jtag_vfs.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs.h>
#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

constexpr const char* kTag = "POCKET_FARM";
constexpr const char* kNvsNs = "pfarm";
constexpr const char* kNvsKey = "save";

static raw_hw::Co5300Raw g_hw;
static farm::FarmWorld g_world;
static farm::SaveBlob g_save_buf;
static char g_ai_json[1536];
static char g_cmd_buf[512];
static size_t g_cmd_len = 0;

bool load_save(farm::SaveBlob& out, bool& out_migrated_v2)
{
    out_migrated_v2 = false;
    nvs_handle_t h = 0;
    if (nvs_open(kNvsNs, NVS_READONLY, &h) != ESP_OK) return false;

    size_t sz = 0;
    if (nvs_get_blob(h, kNvsKey, nullptr, &sz) != ESP_OK) {
        nvs_close(h);
        return false;
    }

    if (sz == sizeof(farm::SaveBlob)) {
        const esp_err_t err = nvs_get_blob(h, kNvsKey, &out, &sz);
        nvs_close(h);
        return err == ESP_OK && out.magic == 0x5046524Du && out.version == farm::kSaveVersion;
    }

    auto init_v13_defaults = [](farm::SaveBlob& s) {
        s.shipped_pending = 0;
        s.shipped_total = 0;
        s.last_ship_batch = 0;
        s.shipped_cats = 0;
        s.last_faint_fine = 0;
        s.withered_last = 0;
        s.crow_ate_last = 0;
    };

    auto expand_tiles = [](const farm::FarmTile* src, farm::FarmTile* dst) {
        for (int y = 0; y < farm::kMapH; ++y) {
            for (int x = 0; x < farm::kMapW; ++x) {
                farm::FarmTile& t = dst[y * farm::kMapW + x];
                t = {};
                if (x < farm::kOldMapW && y < farm::kOldMapH) {
                    t = src[y * farm::kOldMapW + x];
                } else {
                    t.kind = static_cast<uint8_t>(((x * 73u + y * 199u) & 15u) == 0 ? farm::TileKind::GrassB : farm::TileKind::GrassA);
                }
            }
        }
    };

    auto init_v14_defaults = [](farm::SaveBlob& s) {
        s.farm_map = 0;
        std::memset(s.eggs_by_breed, 0, sizeof(s.eggs_by_breed));
        s.eggs_by_breed[0] = s.eggs;
        std::memset(s.fish_bag, 0, sizeof(s.fish_bag));
        std::memset(s.item_q, 0, sizeof(s.item_q));
        s.last_ship = {};
        s.hay = 8;
        for (int i = 0; i < 8; ++i) s.animal_hearts[i] = 10; // start at 1 friendly heart!
        s.animal_fed_mask = 0;
        s.ranch_tools_mask = 1; // keep Milk Pail unlocked for migrated cow owners!
        s.coop_trough = 2;
        s.hp = 100; s.max_hp = 100;
        s.max_energy = static_cast<uint16_t>(s.energy_u16 > 2500 ? s.energy_u16 : 2500);
        if (s.max_energy > 2700) s.max_energy = 2700;
        s.coal = 4;
        std::memset(s.bars_v14, 0, sizeof(s.bars_v14));
        s.bars_v14[0] = s.bars;
        std::memset(s.artisan_v14, 0, sizeof(s.artisan_v14));
        s.artisan_v14[2] = s.artisan;
        std::memset(s.machine_sec, 0, sizeof(s.machine_sec));
        s.machine_ready_mask = 0;
        std::memset(s.machine_out_tier, 0, sizeof(s.machine_out_tier));
        s.skill_xp_combat = 0;
        std::memset(s.prof_lv5, 0, sizeof(s.prof_lv5));
        std::memset(s.npc_gifts_week, 0, sizeof(s.npc_gifts_week));
        s.upgrade_tool = 0; s.upgrade_days = 0;
        s.fert_type = 0;
        std::memset(s.fert_stock, 0, sizeof(s.fert_stock));
        s.stardrops = s.greenhouse ? 1 : 0;
        for (int i = 0; i < farm::kGhW * farm::kGhH; ++i) s.gh_tiles[i] = {};
    };

    if (sz == sizeof(farm::SaveBlobV13)) {
        auto* v13 = static_cast<farm::SaveBlobV13*>(heap_caps_malloc(sizeof(farm::SaveBlobV13), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!v13) { nvs_close(h); return false; }
        const esp_err_t err = nvs_get_blob(h, kNvsKey, v13, &sz);
        nvs_close(h);
        bool ok = false;
        if (err == ESP_OK && v13->magic == 0x5046524Du && v13->version == 13) {
            out = {};
            std::memcpy(&out, v13, sizeof(farm::SaveBlobV13));
            out.version = farm::kSaveVersion;
            init_v14_defaults(out);
            out_migrated_v2 = true;
            ok = true;
        }
        heap_caps_free(v13);
        return ok;
    }

    if (sz == sizeof(farm::SaveBlobV12)) {
        auto* v12 = static_cast<farm::SaveBlobV12*>(heap_caps_malloc(sizeof(farm::SaveBlobV12), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!v12) { nvs_close(h); return false; }
        const esp_err_t err = nvs_get_blob(h, kNvsKey, v12, &sz);
        nvs_close(h);
        bool ok = false;
        if (err == ESP_OK && v12->magic == 0x5046524Du && v12->version == 12) {
            out = {};
            out.version = farm::kSaveVersion;
            out.day = v12->day; out.gold = v12->gold; out.energy = v12->energy;
            out.water = v12->water; out.raining = v12->raining; out.selected_crop = v12->selected_crop;
            std::memcpy(out.seeds, v12->seeds, sizeof(out.seeds));
            std::memcpy(out.harvested, v12->harvested, sizeof(out.harvested));
            out.player_x = v12->player_x; out.player_y = v12->player_y; out.last_earned = v12->last_earned;
            expand_tiles(v12->tiles, out.tiles);
            out.eggs = v12->eggs; out.petted_mask = v12->petted_mask;
            std::memcpy(out.egg_active, v12->egg_active, sizeof(out.egg_active));
            std::memcpy(out.egg_tx, v12->egg_tx, sizeof(out.egg_tx));
            std::memcpy(out.egg_ty, v12->egg_ty, sizeof(out.egg_ty));
            out.milk = v12->milk; out.golden_eggs = v12->golden_eggs;
            std::memcpy(out.egg_golden, v12->egg_golden, sizeof(out.egg_golden));
            out.cow_petted = v12->cow_petted; out.sprinkler_lv = v12->sprinkler_lv;
            out.can_lv = v12->can_lv; out.fish_caught = v12->fish_caught;
            out.realtime_clock = v12->realtime_clock; out.sfx_muted = v12->sfx_muted;
            out.last_real_ymd = v12->last_real_ymd;
            out.char_gender = v12->char_gender; out.char_skin = v12->char_skin;
            out.char_hair = v12->char_hair; out.char_hair_col = v12->char_hair_col;
            out.char_shirt = v12->char_shirt; out.char_hat = v12->char_hat;
            out.char_pants = v12->char_pants; out.pet_choice = v12->pet_choice;
            std::memcpy(out.farmer_name, v12->farmer_name, sizeof(out.farmer_name));
            std::memcpy(out.farm_name, v12->farm_name, sizeof(out.farm_name));
            std::memcpy(out.pet_name, v12->pet_name, sizeof(out.pet_name));
            std::memcpy(out.chicken_breed, v12->chicken_breed, sizeof(out.chicken_breed));
            out.cow_breed = v12->cow_breed; out.duck_owned = v12->duck_owned; out.rabbit_owned = v12->rabbit_owned;
            out.pasture_mask = v12->pasture_mask; out.extra_petted = v12->extra_petted;
            out.duck_eggs = v12->duck_eggs; out.wool = v12->wool; out.goat_milk = v12->goat_milk; out.truffles = v12->truffles;
            out.city_idx = v12->city_idx; out.took_midday_nap = v12->took_midday_nap; out.slept_on_time = v12->slept_on_time;
            out.quest_done = v12->quest_done; out.quest_fish_start = v12->quest_fish_start;
            out.energy_u16 = v12->energy_u16; out.snacks = v12->snacks; out.meals = v12->meals;
            out.tea = v12->tea; out.drinks = v12->drinks;
            out.trash = v12->trash; out.forage_bag = v12->forage_bag;
            std::memcpy(out.forage_active, v12->forage_active, sizeof(out.forage_active));
            std::memcpy(out.forage_tx, v12->forage_tx, sizeof(out.forage_tx));
            std::memcpy(out.forage_ty, v12->forage_ty, sizeof(out.forage_ty));
            out.mine_floor = v12->mine_floor; out.bundle_mask = v12->bundle_mask;
            std::memcpy(out.npc_hearts, v12->npc_hearts, sizeof(out.npc_hearts));
            out.npc_gifted_mask = v12->npc_gifted_mask;
            std::memcpy(out.skill_xp, v12->skill_xp, sizeof(out.skill_xp));
            out.wood = v12->wood; out.stone = v12->stone;
            out.ore_copper = v12->ore_copper; out.ore_iron = v12->ore_iron; out.ore_gold = v12->ore_gold;
            out.bars = v12->bars; out.artisan = v12->artisan; out.machines_mask = v12->machines_mask;
            out.tv_checked = v12->tv_checked; out.daily_luck = v12->daily_luck; out.greenhouse = v12->greenhouse;
            std::memcpy(out.rock_active, v12->rock_active, sizeof(out.rock_active));
            std::memcpy(out.rock_tx, v12->rock_tx, sizeof(out.rock_tx));
            std::memcpy(out.rock_ty, v12->rock_ty, sizeof(out.rock_ty));
            init_v13_defaults(out);
            init_v14_defaults(out);
            out_migrated_v2 = true;
            ok = true;
        }
        heap_caps_free(v12);
        return ok;
    }

    nvs_close(h);
    return false;
}

bool store_save(const farm::SaveBlob& blob)
{
    nvs_handle_t h = 0;
    if (nvs_open(kNvsNs, NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t err = nvs_set_blob(h, kNvsKey, &blob, sizeof(blob));
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK;
}

void poll_serial_ai()
{
    uint8_t chunk[64];
    const int n = usb_serial_jtag_read_bytes(chunk, sizeof(chunk), 0);
    for (int i = 0; i < n; ++i) {
        const char ch = static_cast<char>(chunk[i]);
        if (ch == '\r') continue;
        if (ch == '\n') {
            g_cmd_buf[g_cmd_len] = '\0';
            if (g_cmd_len > 0) {
                if (std::strcmp(g_cmd_buf, "RESET") == 0) {
        g_world.resetNewGame();
        usb_serial_jtag_write_bytes("AI_RESET_OK\n", 12, 0);
        return;
    }
    if (std::strcmp(g_cmd_buf, "STATE") == 0) {
                    g_world.exportAiStateJson(g_ai_json, sizeof(g_ai_json));
                    std::printf("AI_STATE %s\n", g_ai_json);
                    std::fflush(stdout);
                } else if (std::strcmp(g_cmd_buf, "AI_ON") == 0) {
                    ai_agent::setEnabled(true);
                    std::printf("AI_OK ON\n");
                    std::fflush(stdout);
                } else if (std::strcmp(g_cmd_buf, "AI_OFF") == 0) {
                    ai_agent::setEnabled(false);
                    std::printf("AI_OK OFF\n");
                    std::fflush(stdout);
                } else if (std::strncmp(g_cmd_buf, "CHAT ", 5) == 0) {
                    ai_agent::queueChatMessage(g_cmd_buf + 5);
                    std::printf("AI_OK CHAT\n");
                    std::fflush(stdout);
                } else if (std::strncmp(g_cmd_buf, "HINT ", 5) == 0) {
                    ai_agent::setDirectorHint(g_cmd_buf + 5);
                    std::printf("AI_OK HINT\n");
                    std::fflush(stdout);
                } else if (std::strcmp(g_cmd_buf, "HINT_CLEAR") == 0) {
                    ai_agent::setDirectorHint("");
                    std::printf("AI_OK HINT_CLEAR\n");
                    std::fflush(stdout);
                } else if (std::strcmp(g_cmd_buf, "AI_CTX") == 0) {
                    ai_agent::dumpContextJson();
                } else if (std::strncmp(g_cmd_buf, "AI_REASON ", 10) == 0) {
                    g_world.setAiReason(g_cmd_buf + 10, 8.0f);
                    std::printf("AI_OK REASON\n");
                    std::fflush(stdout);
                } else if (std::strcmp(g_cmd_buf, "SFX_TEST") == 0) {
                    audio_sfx::play(audio_sfx::Sfx::Coin);
                    std::printf("AI_OK SFX\n");
                    std::fflush(stdout);
                } else if (std::strcmp(g_cmd_buf, "REALTIME 1") == 0) {
                    g_world.setRealtimeClock(true);
                    std::printf("AI_OK RT1\n");
                    std::fflush(stdout);
                } else if (std::strcmp(g_cmd_buf, "REALTIME 0") == 0) {
                    g_world.setRealtimeClock(false);
                    std::printf("AI_OK RT0\n");
                    std::fflush(stdout);
                } else if (std::strcmp(g_cmd_buf, "RESET") == 0) {
                    nvs_handle_t nh = 0;
                    if (nvs_open(kNvsNs, NVS_READWRITE, &nh) == ESP_OK) {
                        nvs_erase_key(nh, kNvsKey);
                        nvs_commit(nh);
                        nvs_close(nh);
                    }
                    g_world.resetNewGame();
                    g_world.exportSave(g_save_buf);
                    store_save(g_save_buf);
                    g_world.exportAiStateJson(g_ai_json, sizeof(g_ai_json));
                    ai_agent::updateStateSnapshot(g_ai_json);
                    std::printf("AI_OK RESET\n");
                    std::fflush(stdout);
                } else {
                    const bool ok = g_world.executeAiCommand(g_cmd_buf);
                    g_world.exportAiStateJson(g_ai_json, sizeof(g_ai_json));
                    ai_agent::updateStateSnapshot(g_ai_json);
                    std::printf("%s\n", ok ? "AI_OK" : "AI_ERR");
                    std::fflush(stdout);
                }
            }
            g_cmd_len = 0;
        } else if (g_cmd_len + 1 < sizeof(g_cmd_buf)) {
            g_cmd_buf[g_cmd_len++] = ch;
        }
    }
}

} // namespace

static void pa_enable_cb(bool enable, void* ctx)
{
    static_cast<raw_hw::Co5300Raw*>(ctx)->setSpeakerPa(enable);
}

static void sfx_dispatch_cb(uint8_t id)
{
    audio_sfx::play(static_cast<audio_sfx::Sfx>(id));
}

extern "C" void app_main(void)
{
    usb_serial_jtag_driver_config_t usb_cfg{};
    usb_cfg.rx_buffer_size = 512;
    usb_cfg.tx_buffer_size = 1536;
    if (usb_serial_jtag_driver_install(&usb_cfg) == ESP_OK) {
        usb_serial_jtag_vfs_use_driver();
    }

    if (!g_hw.init(80000000)) {
        ESP_LOGE(kTag, "CO5300 raw init failed");
        return;
    }

    bool migrated_v2 = false;
    const bool has_save = load_save(g_save_buf, migrated_v2);
    g_world.setSfxCallback(sfx_dispatch_cb);
    g_world.init(has_save ? &g_save_buf : nullptr, migrated_v2);
    audio_sfx::setMuted(g_world.isSfxMuted());
    const bool sfx_ok = audio_sfx::init(g_hw.i2cBus(), pa_enable_cb, &g_hw);
    if (sfx_ok && !g_world.isSfxMuted()) audio_sfx::play(audio_sfx::Sfx::Coin);
    ai_agent::init();
    g_world.startBootSplash();

    const size_t free_internal = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    const size_t free_psram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
#ifdef HAS_MOONLIGHT_ASSETS
    constexpr int kCustomSprites = 2;
#elif defined(HAS_CUSTOM_SPRITES)
    constexpr int kCustomSprites = 1;
#else
    constexpr int kCustomSprites = 0;
#endif
    ESP_LOGI(kTag, "Ready! save=%d migrated=%d custom_sprites=%d te=%d touch=%d spi=%dHz free_internal=%uB free_psram=%uB",
             has_save ? 1 : 0, migrated_v2 ? 1 : 0, kCustomSprites, g_hw.teAvailable() ? 1 : 0, g_hw.hasTouch() ? 1 : 0,
             g_hw.actualSpiHz(), static_cast<unsigned>(free_internal), static_cast<unsigned>(free_psram));

    raw_hw::TouchState touch{};
    bool prev_touch_pressed = false;
    int64_t prev_us = esp_timer_get_time();
    int64_t stat_us = prev_us;
    int64_t ai_sync_us = prev_us;
    uint32_t frames = 0;
    uint64_t cpu_sum_us = 0;
    uint64_t te_wait_sum_us = 0;
    uint64_t q_wait_sum_us = 0;

    while (true) {
        const int64_t now_us = esp_timer_get_time();
        const float dt = static_cast<float>(now_us - prev_us) * 1e-6f;
        prev_us = now_us;

        poll_serial_ai();

        if (g_world.consumeAiToggleRequest()) {
            ai_agent::setEnabled(!ai_agent::isEnabled());
        }
        if (g_world.consumeAiResetRequest()) {
            ai_agent::resetContext();
        }
        ai_agent::setNapPaused(g_world.isNapping());
        g_world.setAiBadge(static_cast<uint8_t>(ai_agent::getStatus()), ai_agent::isEnabled() && !g_world.isNapping());
        audio_sfx::setMuted(g_world.isSfxMuted());
        {
            int rt_year = 0, rt_mon = 0, rt_mday = 0;
            float rt_min = 0.0f;
            const bool synced = ai_agent::getLocalTime(rt_year, rt_mon, rt_mday, rt_min);
            g_world.setRealClock(synced, rt_year, rt_mon, rt_mday, rt_min);
            ai_agent::setWeatherCity(g_world.weatherCity());
            ai_agent::WeatherInfo wi{};
            if (ai_agent::getWeather(wi)) {
                g_world.setRealWeather(wi.valid, wi.city, wi.temp_c, wi.wmo_code, wi.sunrise_min, wi.sunset_min);
            }
            if (g_world.isBootSplash()) {
                const bool wifi_up = (ai_agent::getStatus() != ai_agent::Status::Connecting);
                if (!wifi_up) g_world.updateBootStatus(0, "Connecting Wi-Fi...");
                else if (!synced) g_world.updateBootStatus(1, "Syncing real clock...");
                else if (!wi.valid) g_world.updateBootStatus(2, "Fetching weather...");
                else g_world.updateBootStatus(3, "Welcome Home!");
            }
        }
        if (now_us - ai_sync_us >= 250000) {
            ai_sync_us = now_us;
            g_world.exportAiStateJson(g_ai_json, sizeof(g_ai_json));
            ai_agent::updateStateSnapshot(g_ai_json);
        }

        char ai_cmd[96], ai_lbl[16], ai_rsn[48];
        if (ai_agent::pollCommand(ai_cmd, sizeof(ai_cmd), ai_lbl, sizeof(ai_lbl), ai_rsn, sizeof(ai_rsn))) {
            const bool ok = g_world.executeAiCommand(ai_cmd);
            const char* res = g_world.lastAiOutcome();
            const char* final_res = (res && res[0]) ? res : (ok ? "OK" : "FAIL");
            ai_agent::recordActionResult(ai_cmd, final_res);
            char safe_cmd[96]{}, safe_res[96]{};
            auto json_clean = [](const char* src, char* dst, size_t cap) {
                size_t j = 0;
                for (const char* p = src; p && *p && j + 1 < cap; ++p) {
                    const unsigned char c = static_cast<unsigned char>(*p);
                    if (c < 32 || c == 127) continue;
                    dst[j++] = (c == '"' || c == '\\') ? '\'' : static_cast<char>(c);
                }
                dst[j] = '\0';
            };
            json_clean(ai_cmd, safe_cmd, sizeof(safe_cmd));
            json_clean(final_res, safe_res, sizeof(safe_res));
            std::printf("AI_EVENT {\"type\":\"exec\",\"cmd\":\"%s\",\"ok\":%s,\"outcome\":\"%s\"}\n",
                        safe_cmd, ok ? "true" : "false", safe_res);
            std::fflush(stdout);
            char lbl_cmd[24];
            std::snprintf(lbl_cmd, sizeof(lbl_cmd), "AI %s", ai_lbl);
            g_world.executeAiCommand(lbl_cmd);
            if (ai_rsn[0]) g_world.setAiReason(ai_rsn, 7.5f);
            g_world.exportAiStateJson(g_ai_json, sizeof(g_ai_json));
            ai_agent::updateStateSnapshot(g_ai_json);
        }

        char fish_rep[48];
        if (g_world.consumeAiFishReport(fish_rep, sizeof(fish_rep))) {
            const bool caught = (std::strncmp(fish_rep, "CAUGHT", 6) == 0);
            ai_agent::recordActionResult("CMD FISH", fish_rep);
            std::printf("AI_EVENT {\"type\":\"exec\",\"cmd\":\"CMD FISH\",\"ok\":%s,\"outcome\":\"%s\"}\n",
                        caught ? "true" : "false", fish_rep);
            std::fflush(stdout);
            g_world.exportAiStateJson(g_ai_json, sizeof(g_ai_json));
            ai_agent::updateStateSnapshot(g_ai_json);
        }

        const raw_hw::InputEvent ev = g_hw.pollInput(static_cast<uint64_t>(now_us), touch);
        if (ev == raw_hw::InputEvent::PrevScene) {
            g_world.onCycleSeed();
        } else if (ev == raw_hw::InputEvent::NextScene) {
            g_world.onSleepAction();
        }
        if (touch.pressed && !prev_touch_pressed) {
            g_world.onTapScreen(touch.x, touch.y);
        }
        g_world.setTouchHeld(touch.pressed);
        prev_touch_pressed = touch.pressed;

        g_world.update(dt);

        uint32_t wait_te_us = 0;
        uint32_t q_wait_us = 0;
        g_hw.beginFrame(g_hw.teAvailable(), wait_te_us);

        uint64_t render_us = 0;
        for (int s = 0; s < raw_hw::kNumStrips; ++s) {
            const int slot = g_hw.nextSlot();
            uint16_t* dst = g_hw.acquireSlot(slot, q_wait_us);
            const int64_t tr0 = esp_timer_get_time();
            g_world.renderStrip(g_hw.strip(s), dst);
            render_us += static_cast<uint64_t>(esp_timer_get_time() - tr0);
            g_hw.submitStrip(slot, s);
        }

        if (g_world.consumeSaveDirty()) {
            g_world.exportSave(g_save_buf);
            if (!store_save(g_save_buf)) {
                ESP_LOGW(kTag, "NVS save failed");
            }
            g_world.exportAiStateJson(g_ai_json, sizeof(g_ai_json));
            ai_agent::updateStateSnapshot(g_ai_json);
        }

        cpu_sum_us += render_us;
        te_wait_sum_us += wait_te_us;
        q_wait_sum_us += q_wait_us;
        ++frames;

        if (now_us - stat_us >= 1000000) {
            const float span_s = static_cast<float>(now_us - stat_us) * 1e-6f;
            const float fps = static_cast<float>(frames) / span_s;
            const float cpu_ms = frames ? (static_cast<float>(cpu_sum_us) / frames * 0.001f) : 0.0f;
            const float te_wait_ms = frames ? (static_cast<float>(te_wait_sum_us) / frames * 0.001f) : 0.0f;
            const float q_wait_ms = frames ? (static_cast<float>(q_wait_sum_us) / frames * 0.001f) : 0.0f;
            const float te_hz = g_hw.sampleTeHz();
            g_world.exportAiStateJson(g_ai_json, sizeof(g_ai_json));
            ai_agent::updateStateSnapshot(g_ai_json);
            g_world.exportSave(g_save_buf);
            ESP_LOGI(kTag, "PFARM fps=%.1f cpu=%.2fms te_wait=%.2fms q_wait=%.2fms te_hz=%.1f day=%u gold=%lu eggs=%u ai=%d/%d sram=%uB psram=%uB",
                     fps, cpu_ms, te_wait_ms, q_wait_ms, te_hz,
                     static_cast<unsigned>(g_save_buf.day),
                     static_cast<unsigned long>(g_save_buf.gold),
                     static_cast<unsigned>(g_save_buf.eggs),
                     ai_agent::isEnabled() ? 1 : 0, static_cast<int>(ai_agent::getStatus()),
                     static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
                     static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
            stat_us = now_us;
            frames = 0;
            cpu_sum_us = 0;
            te_wait_sum_us = 0;
            q_wait_sum_us = 0;
        }
    }
}
