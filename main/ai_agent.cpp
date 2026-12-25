#include "ai_agent.h"

#ifdef HAS_LOCAL_SECRETS
#include "local_secrets.h"
#endif

#include <cJSON.h>
#include <esp_crt_bundle.h>
#include <esp_event.h>
#include <esp_heap_caps.h>
#include <esp_http_client.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_sntp.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

namespace ai_agent {

namespace {

constexpr const char* kTag = "AI_AGENT";

#ifdef HAS_LOCAL_SECRETS
constexpr const char* kSystemPrompt =
    "You are an autonomous Stardew-style farmer playing a tiny watch farm. You have multi-turn memory of your recent plans and actions—THINK strategically!\n"
    "Output ONLY strict JSON: {\"think\":\"<=110 chars reasoning\",\"goal\":\"<=56 ASCII chars current plan\",\"cmd\":\"CMD ...\",\"label\":\"<=9 CHARS\",\"reason\":\"<=34 ASCII CHARS\",\"reply\":\"optional, <=220 chars when USER_CHAT is present\"}.\n"
    "Farmer stamina: max_e=2500 (huge full-day endurance!). Prefer food/tea/drinks over bed naps during the day!\n"
    "If USER_HINT is present, prioritize following it. If USER_CHAT is present, answer the user directly in \"reply\" using the user's language (Chinese if Chinese), and use \"cmd\":\"CMD NONE\" if no farm action is needed.\n"
    "Valid commands:\n"
    "- CMD HOE x y (clear/expand untamed raw soil! -3 energy; essential to grow farm size)\n"
    "- CMD PLANT x y (plant seeds[sel] on empty_tilled soil, 0 energy)\n"
    "- CMD WATER x y (water dry tilled soil; -2 energy)\n"
    "- CMD HARVEST x y (harvest ripe crop into basket, 0 energy)\n"
    "- CMD SEED 0..4 (choose crop: 0=PARSNIP 20g/35g/2d Spr, 1=CAULI 50g/95g/3d Spr, 2=BERRY 80g/140g/3d Fal, 3=MELON 60g/120g/3d Sum, 4=PUMPKIN 100g/195g/4d Fal+Win; +20% sell bonus in-season!)\n"
    "- CMD BUY (buy +4 seeds of selected crop at seed crate)\n"
    "- CMD EGG idx (pick egg from egg_pos=[idx,x,y], use next_egg)\n"
    "- CMD PET idx (pet chicken from unpetted=[idx,x,y], boosts 25% Golden Egg chance!)\n"
    "- CMD COW (pet & milk cow for +1 MILK worth 125G/day)\n"
    "- CMD REFILL (refill watering can at pond)\n"
    "- CMD MAP 0..3 (Standard/Riverland/Forest/Hill-top farm)\n"
    "- CMD SELL (Shipping Bin OVERNIGHT w/ exact lossless undo!)\n"
    "- CMD SELL_SHOP (instant Pierre sale, skips Shipping Collection!)\n"
    "- CMD SELL_FISH (sell fish_bag instantly at Willy/Pierre!)\n"
    "- CMD COOP | CMD FEED (enter Coop/fill hay trough from silo!)\n"
    "- CMD GH (enter 8x6 year-round Greenhouse if repaired!)\n"
    "- CMD COLLECT (collect finished timed machines!)\n"
    "- CMD SWORD | CMD MINE_ROCK (inside Mine: walk to attack slime / smash ore rock w/ pickaxe!)\n"
    "- CMD PROF 0..4 1..2 (pick Lv5 profession branch!)\n"
    "- CMD FERT 0..3 | CMD BUY_HAY | CMD PAIL | CMD SHEARS\n"
    "- CMD CHOP (tree->stump->regrows 4d!) | CMD ROCK | CMD TV\n"
    "- CMD CRAFT 0..4 | CMD PROCESS (timed w/ coal!)\n"
    "- CMD FISH (casts->AI auto-hooks & plays green bar->stores in fish_bag!)\n"
    "- CMD RECYCLE | CMD FORAGE | CMD MINE (walks into cave & mines rocks / takes ladder!) | CMD BUNDLE 0..3 | CMD GIFT 0..3 (2/week, trash=-1!)\n"
    "- CMD SNACK | CMD MEAL | CMD TEA | CMD DRINK | CMD UPGRADE | CMD PET_CAT | CMD PET_DOG | CMD TOWN | CMD FARM | CMD QUEST\n"
    "- CMD ROAM (take a cozy scenic stroll around farm/orchard/mine/pasture/town when idle or owl_m>0!)\n"
    "- CMD NAP / CMD SLEEP (FORBIDDEN when owl_m>0 OR unless energy<60 & gold<35 OR time>=23:10! Outdoors 2am faint costs 10% gold up to 1000G!)\n"
    "Wiki Rules (v20): 32x24 farm, 28-day seasons, 5 skills Lv1-10 (incl Combat), per-breed eggs, HP & energy, timed machines, playable Mine & Coop & Greenhouse! Friendly ASCII only.";

static std::atomic<bool> g_enabled{false};
static std::atomic<bool> g_nap_paused{false};
static std::atomic<bool> g_reset_req{false};
static std::atomic<bool> g_wifi_up{false};
static std::atomic<uint8_t> g_weather_city{0}; // 0=Shanghai default
static std::atomic<bool> g_weather_dirty{true};
static WeatherInfo g_weather{};
static int64_t g_last_weather_us = 0;

struct CityCoord { const char* name; const char* lat; const char* lon; };
static constexpr CityCoord kCities[5] = {
    {"Shanghai", "31.2304", "121.4737"},
    {"Beijing",  "39.9042", "116.4074"},
    {"Hangzhou", "30.2741", "120.1551"},
    {"Shenzhen", "22.5431", "114.0579"},
    {"Tokyo",    "35.6762", "139.6503"},
};

static std::atomic<bool> g_sntp_started{false};
static std::atomic<bool> g_logged_sntp{false};
static std::atomic<Status> g_status{Status::Connecting};

static SemaphoreHandle_t g_lock = nullptr;
static char* g_state_json = nullptr;  // 1024 B in PSRAM
static constexpr size_t kStateBufSize = 1536;
static bool g_has_cmd = false;
static char g_pending_cmd[96]{};
static char g_pending_label[16]{};
static char g_pending_reason[48]{};

// Persistent append-only multi-turn context in PSRAM (preserves DeepSeek 64-token prefix cache!)
static constexpr int kHistCap = 6;
static constexpr int kMaxTurns = 12;
static constexpr size_t kTurnUserSize = 1664;
static constexpr size_t kTurnAsstSize = 768;
static constexpr size_t kReqBufSize = 32768;
static constexpr size_t kHintSize = 384;
static constexpr size_t kChatSize = 384;
static constexpr size_t kEvBufSize = 4096;
struct TurnEntry {
    char user[kTurnUserSize];
    char asst[kTurnAsstSize];
};
static char* g_goal = nullptr;          // 96 B (live latest goal, guarded by g_lock)
static char* g_history = nullptr;       // 6 * 80 B (recent outcomes, guarded by g_lock)
static char* g_last_result = nullptr;   // 96 B (single latest outcome, guarded by g_lock)
static char* g_hint = nullptr;          // 384 B persistent director hint (UTF-8, guarded by g_lock)
static char* g_chat_msg = nullptr;      // 384 B pending user chat (UTF-8, guarded by g_lock)
static std::atomic<bool> g_chat_pending{false};
static int g_hist_head = 0;
static int g_hist_count = 0;

// Guarded by g_lock when snapshotting via dumpContextJson(); written solely by ai_task (Core 1):
static TurnEntry* g_turns = nullptr;    // ~29 KB in PSRAM
static int g_turn_count = 0;
static char* g_batch_goal = nullptr;    // 96 B frozen across current batch
static char* g_batch_events = nullptr;  // 384 B frozen across current batch
static char* g_req_buf = nullptr;       // 32 KB POST body built straight in PSRAM (0 B SRAM spike!)
static char* g_ev_buf = nullptr;        // 4 KB AI_EVENT JSON buffer in PSRAM

static char* g_resp_buf = nullptr;      // 8 KB allocated in PSRAM in init()
static constexpr size_t kRespBufSize = 8192;
static size_t g_resp_len = 0;
static esp_http_client_handle_t g_http_client = nullptr; // Reusable keep-alive TLS client (Core 1 only)

static size_t append_raw(char* dst, size_t cap, size_t off, const char* s)
{
    if (!s || off + 1 >= cap) return off;
    while (*s && off + 1 < cap) dst[off++] = *s++;
    dst[off] = '\0';
    return off;
}

static size_t append_json_str(char* dst, size_t cap, size_t off, const char* s)
{
    off = append_raw(dst, cap, off, "\"");
    if (s) {
        for (const unsigned char* p = reinterpret_cast<const unsigned char*>(s); *p && off + 6 < cap; ++p) {
            const unsigned char c = *p;
            if (c == '\"') { dst[off++] = '\\'; dst[off++] = '\"'; }
            else if (c == '\\') { dst[off++] = '\\'; dst[off++] = '\\'; }
            else if (c == '\n') { dst[off++] = '\\'; dst[off++] = 'n'; }
            else if (c == '\r') { dst[off++] = '\\'; dst[off++] = 'r'; }
            else if (c == '\t') { dst[off++] = '\\'; dst[off++] = 't'; }
            else if (c >= 32 && c != 127) { dst[off++] = static_cast<char>(c); }
        }
    }
    if (off + 1 < cap) dst[off++] = '\"';
    if (off < cap) dst[off] = '\0';
    return off;
}

static void sanitize_ascii(const char* src, char* dst, size_t dst_sz)
{
    size_t j = 0;
    if (src) {
        for (const char* p = src; *p && j + 1 < dst_sz; ++p) {
            const unsigned char ch = static_cast<unsigned char>(*p);
            if (ch >= 32 && ch <= 126) dst[j++] = static_cast<char>(ch);
        }
    }
    dst[j] = '\0';
}

static void wifi_event_handler(void*, esp_event_base_t base, int32_t id, void* data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        g_status.store(Status::Connecting);
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        g_wifi_up.store(false);
        g_status.store(Status::Connecting);
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        auto* ev = static_cast<ip_event_got_ip_t*>(data);
        ESP_LOGI(kTag, "Wi-Fi connected! ip=" IPSTR, IP2STR(&ev->ip_info.ip));
        g_wifi_up.store(true);
        g_status.store(g_enabled.load() ? Status::Ready : Status::Off);
        if (!g_sntp_started.exchange(true)) {
            setenv("TZ", "CST-8", 1);
            tzset();
            esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
            esp_sntp_setservername(0, "ntp.aliyun.com");
            esp_sntp_setservername(1, "pool.ntp.org");
            esp_sntp_init();
            ESP_LOGI(kTag, "SNTP real-time clock sync started (CST-8)");
        }
    }
}

static esp_err_t http_event_cb(esp_http_client_event_t* ev)
{
    if (ev->event_id == HTTP_EVENT_ON_DATA && ev->data && ev->data_len > 0 && g_resp_buf) {
        const size_t space = kRespBufSize - 1 - g_resp_len;
        const size_t n = std::min(space, static_cast<size_t>(ev->data_len));
        if (n > 0) {
            std::memcpy(g_resp_buf + g_resp_len, ev->data, n);
            g_resp_len += n;
            g_resp_buf[g_resp_len] = '\0';
        }
    }
    return ESP_OK;
}

static int parse_iso_hhmm(const char* iso)
{
    if (!iso) return -1;
    const char* t = std::strchr(iso, 'T');
    if (!t) return -1;
    int hh = 0, mm = 0;
    if (std::sscanf(t + 1, "%d:%d", &hh, &mm) == 2 && hh >= 0 && hh < 24 && mm >= 0 && mm < 60) {
        return hh * 60 + mm;
    }
    return -1;
}

static bool fetch_weather()
{
    if (!g_resp_buf || !g_lock) return false;
    const uint8_t ci = std::min<uint8_t>(4, g_weather_city.load());
    char url[224];
    std::snprintf(url, sizeof(url),
                  "https://api.open-meteo.com/v1/forecast?latitude=%s&longitude=%s"
                  "&current=temperature_2m,weather_code&daily=sunrise,sunset&timezone=auto&forecast_days=1",
                  kCities[ci].lat, kCities[ci].lon);
    g_resp_len = 0;
    g_resp_buf[0] = '\0';

    esp_http_client_config_t cfg{};
    cfg.url = url;
    cfg.method = HTTP_METHOD_GET;
    cfg.timeout_ms = 9000;
    cfg.event_handler = http_event_cb;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.buffer_size = 1024;
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) return false;
    const esp_err_t err = esp_http_client_perform(c);
    const int sc = esp_http_client_get_status_code(c);
    esp_http_client_cleanup(c);
    if (err != ESP_OK || sc != 200) {
        ESP_LOGW(kTag, "Weather fetch err=%d status=%d (%s)", static_cast<int>(err), sc, kCities[ci].name);
        return false;
    }
    cJSON* root = cJSON_Parse(g_resp_buf);
    if (!root) return false;
    bool ok = false;
    cJSON* cur = cJSON_GetObjectItem(root, "current");
    cJSON* daily = cJSON_GetObjectItem(root, "daily");
    if (cur && daily) {
        const cJSON* tc = cJSON_GetObjectItem(cur, "temperature_2m");
        const cJSON* wc = cJSON_GetObjectItem(cur, "weather_code");
        const cJSON* sr = cJSON_GetObjectItem(daily, "sunrise");
        const cJSON* ss = cJSON_GetObjectItem(daily, "sunset");
        const cJSON* sr0 = sr ? cJSON_GetArrayItem(sr, 0) : nullptr;
        const cJSON* ss0 = ss ? cJSON_GetArrayItem(ss, 0) : nullptr;
        const int sr_raw = (sr0 && cJSON_IsString(sr0)) ? parse_iso_hhmm(sr0->valuestring) : -1;
        const int ss_raw = (ss0 && cJSON_IsString(ss0)) ? parse_iso_hhmm(ss0->valuestring) : -1;
        const int sr_m = (sr_raw >= 0) ? sr_raw : 420;
        const int ss_m = (ss_raw >= 0) ? ss_raw : 1020;
        if (xSemaphoreTake(g_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
            g_weather.valid = true;
            g_weather.city = ci;
            g_weather.temp_c = cJSON_IsNumber(tc) ? static_cast<float>(tc->valuedouble) : 12.0f;
            g_weather.wmo_code = cJSON_IsNumber(wc) ? static_cast<uint8_t>(wc->valueint) : 0;
            g_weather.sunrise_min = sr_m;
            g_weather.sunset_min = ss_m;
            xSemaphoreGive(g_lock);
        }
        ESP_LOGI(kTag, "Weather synced (%s): %.1fC wmo=%d sunrise=%02d:%02d sunset=%02d:%02d",
                 kCities[ci].name,
                 cJSON_IsNumber(tc) ? tc->valuedouble : 0.0,
                 cJSON_IsNumber(wc) ? wc->valueint : 0,
                 sr_m / 60, sr_m % 60, ss_m / 60, ss_m % 60);
        ok = true;
    }
    cJSON_Delete(root);
    return ok;
}

static void snapshot_batch_summary()
{
    if (!g_batch_goal || !g_batch_events) return;
    g_batch_goal[0] = '\0';
    g_batch_events[0] = '\0';
    if (xSemaphoreTake(g_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
        if (g_goal && g_goal[0]) std::snprintf(g_batch_goal, 96, "%s", g_goal);
        else std::snprintf(g_batch_goal, 96, "(none yet, plan farm expansion!)");
        size_t off = 0;
        const int take = std::min(g_hist_count, 4);
        for (int i = 0; i < take && off + 84 < 384; ++i) {
            const int idx = (g_hist_head - take + i + kHistCap) % kHistCap;
            off += std::snprintf(g_batch_events + off, 384 - off, "- %s\n", g_history + idx * 80);
        }
        if (take == 0) std::snprintf(g_batch_events, 384, "- (fresh session)\n");
        xSemaphoreGive(g_lock);
    }
}

static void emit_json_line(const char* prefix, const char* json_body)
{
    std::printf("%s%s\n", prefix, json_body ? json_body : "{}");
    std::fflush(stdout);
}

static bool query_deepseek(const char* user_msg, bool is_chat, const char* chat_txt, const char* hint_txt)
{
    if (!g_req_buf || !g_resp_buf || !g_turns) return false;

    // Serialize directly into PSRAM buffer (0 B internal SRAM allocation spike during TLS!)
    size_t off = 0;
    off = append_raw(g_req_buf, kReqBufSize, off, "{\"model\":");
    off = append_json_str(g_req_buf, kReqBufSize, off, PFARM_DEEPSEEK_MODEL);
    off = append_raw(g_req_buf, kReqBufSize, off,
                     ",\"temperature\":0.65,\"max_tokens\":380,\"response_format\":{\"type\":\"json_object\"},\"messages\":[{\"role\":\"system\",\"content\":");
    off = append_json_str(g_req_buf, kReqBufSize, off, kSystemPrompt);
    off = append_raw(g_req_buf, kReqBufSize, off, "}");
    for (int i = 0; i < g_turn_count; ++i) {
        off = append_raw(g_req_buf, kReqBufSize, off, ",{\"role\":\"user\",\"content\":");
        off = append_json_str(g_req_buf, kReqBufSize, off, g_turns[i].user);
        off = append_raw(g_req_buf, kReqBufSize, off, "},{\"role\":\"assistant\",\"content\":");
        off = append_json_str(g_req_buf, kReqBufSize, off, g_turns[i].asst);
        off = append_raw(g_req_buf, kReqBufSize, off, "}");
    }
    off = append_raw(g_req_buf, kReqBufSize, off, ",{\"role\":\"user\",\"content\":");
    off = append_json_str(g_req_buf, kReqBufSize, off, user_msg);
    off = append_raw(g_req_buf, kReqBufSize, off, "}]}");
    if (off + 4 >= kReqBufSize) {
        ESP_LOGW(kTag, "Request buffer full at turn %d, rolling over batch", g_turn_count);
        snapshot_batch_summary();
        if (g_lock && xSemaphoreTake(g_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
            g_turn_count = 0;
            xSemaphoreGive(g_lock);
        } else {
            g_turn_count = 0;
        }
        return false;
    }

    g_resp_len = 0;
    g_resp_buf[0] = '\0';

    if (!g_http_client) {
        esp_http_client_config_t cfg{};
        cfg.url = PFARM_DEEPSEEK_URL;
        cfg.method = HTTP_METHOD_POST;
        cfg.timeout_ms = 14000;
        cfg.event_handler = http_event_cb;
        cfg.crt_bundle_attach = esp_crt_bundle_attach;
        cfg.buffer_size = 1024;
        cfg.buffer_size_tx = 2048;
        cfg.keep_alive_enable = true;
        cfg.keep_alive_idle = 30;
        cfg.keep_alive_interval = 5;
        cfg.keep_alive_count = 3;

        g_http_client = esp_http_client_init(&cfg);
        if (!g_http_client) return false;

        char auth[160];
        std::snprintf(auth, sizeof(auth), "Bearer %s", PFARM_DEEPSEEK_KEY);
        esp_http_client_set_header(g_http_client, "Content-Type", "application/json");
        esp_http_client_set_header(g_http_client, "Authorization", auth);
    }
    esp_http_client_set_post_field(g_http_client, g_req_buf, static_cast<int>(off));

    const esp_err_t err = esp_http_client_perform(g_http_client);
    const int status_code = esp_http_client_get_status_code(g_http_client);

    if (err != ESP_OK || status_code != 200) {
        ESP_LOGW(kTag, "DeepSeek HTTP err=%d status=%d req_bytes=%u (resetting keep-alive)",
                 static_cast<int>(err), status_code, static_cast<unsigned>(off));
        char eb[128];
        std::snprintf(eb, sizeof(eb), "{\"type\":\"error\",\"kind\":\"%s\",\"status\":%d,\"err\":%d}",
                      is_chat ? "chat" : "auto", status_code, static_cast<int>(err));
        emit_json_line("AI_EVENT ", eb);
        esp_http_client_cleanup(g_http_client);
        g_http_client = nullptr;
        return false;
    }

    cJSON* resp = cJSON_Parse(g_resp_buf);
    if (!resp) return false;

    int pti = 0, hiti = 0, missi = 0, cti = 0;
    float pct = 0.0f;
    // Log real DeepSeek Context Caching hit/miss metrics!
    cJSON* usage = cJSON_GetObjectItem(resp, "usage");
    if (usage) {
        const cJSON* pt = cJSON_GetObjectItem(usage, "prompt_tokens");
        const cJSON* hit = cJSON_GetObjectItem(usage, "prompt_cache_hit_tokens");
        const cJSON* miss = cJSON_GetObjectItem(usage, "prompt_cache_miss_tokens");
        const cJSON* ct = cJSON_GetObjectItem(usage, "completion_tokens");
        pti = cJSON_IsNumber(pt) ? pt->valueint : 0;
        hiti = cJSON_IsNumber(hit) ? hit->valueint : 0;
        missi = cJSON_IsNumber(miss) ? miss->valueint : (pti - hiti);
        cti = cJSON_IsNumber(ct) ? ct->valueint : 0;
        pct = (pti > 0) ? (100.0f * static_cast<float>(hiti) / static_cast<float>(pti)) : 0.0f;
        ESP_LOGI(kTag, "DeepSeek USAGE: prompt=%d hit=%d miss=%d (%.1f%%) comp=%d turn=%d/%d req=%uB%s",
                 pti, hiti, missi, pct, cti, g_turn_count + 1, kMaxTurns, static_cast<unsigned>(off),
                 is_chat ? " [CHAT]" : "");
    }

    cJSON* choices = cJSON_GetObjectItem(resp, "choices");
    cJSON* c0 = choices ? cJSON_GetArrayItem(choices, 0) : nullptr;
    cJSON* msg = c0 ? cJSON_GetObjectItem(c0, "message") : nullptr;
    cJSON* content = msg ? cJSON_GetObjectItem(msg, "content") : nullptr;
    bool ok = false;
    if (content && cJSON_IsString(content) && content->valuestring) {
        cJSON* act = cJSON_Parse(content->valuestring);
        if (act) {
            cJSON* cmd = cJSON_GetObjectItem(act, "cmd");
            cJSON* lbl = cJSON_GetObjectItem(act, "label");
            cJSON* rsn = cJSON_GetObjectItem(act, "reason");
            cJSON* goal = cJSON_GetObjectItem(act, "goal");
            cJSON* think = cJSON_GetObjectItem(act, "think");
            cJSON* reply = cJSON_GetObjectItem(act, "reply");
            const char* cmd_raw = (cmd && cJSON_IsString(cmd) && cmd->valuestring) ? cmd->valuestring : "";
            const bool is_none_cmd = (!cmd_raw[0] || std::strcmp(cmd_raw, "CMD NONE") == 0);
            const bool valid_exec_cmd = (!is_none_cmd && std::strncmp(cmd_raw, "CMD ", 4) == 0);
            const bool accept_turn = valid_exec_cmd || (is_chat && (reply && cJSON_IsString(reply) && reply->valuestring && reply->valuestring[0]));
            if (accept_turn) {
                char clean_r[48]{}, clean_g[96]{}, clean_t[128]{};
                const char* raw_r = (rsn && cJSON_IsString(rsn) && rsn->valuestring) ? rsn->valuestring : "";
                const char* raw_g = (goal && cJSON_IsString(goal) && goal->valuestring) ? goal->valuestring : "";
                const char* raw_t = (think && cJSON_IsString(think) && think->valuestring) ? think->valuestring : "";
                const char* raw_rep = (reply && cJSON_IsString(reply) && reply->valuestring) ? reply->valuestring : "";
                const char* raw_lbl = (lbl && cJSON_IsString(lbl) && lbl->valuestring) ? lbl->valuestring : "AI";
                sanitize_ascii(raw_r, clean_r, sizeof(clean_r));
                sanitize_ascii(raw_g, clean_g, sizeof(clean_g));
                sanitize_ascii(raw_t, clean_t, sizeof(clean_t));
                ESP_LOGI(kTag, "DeepSeek THINK: %s", clean_t);
                ESP_LOGI(kTag, "DeepSeek GOAL : %s", clean_g);
                if (valid_exec_cmd) ESP_LOGI(kTag, "DeepSeek CMD  : %s (%s)", cmd_raw, clean_r);
                else ESP_LOGI(kTag, "DeepSeek CMD  : CMD NONE (chat reply)");
                if (xSemaphoreTake(g_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
                    if (valid_exec_cmd) {
                        std::snprintf(g_pending_cmd, sizeof(g_pending_cmd), "%s", cmd_raw);
                        std::snprintf(g_pending_label, sizeof(g_pending_label), "%s", raw_lbl);
                        std::snprintf(g_pending_reason, sizeof(g_pending_reason), "%s", clean_r);
                        g_has_cmd = true;
                    }
                    if (g_goal && clean_g[0]) std::snprintf(g_goal, 96, "%s", clean_g);
                    xSemaphoreGive(g_lock);
                }

                // Emit full UTF-8 AI_EVENT JSON over serial for live web console / monitor!
                if (g_ev_buf) {
                    char hdr[192];
                    std::snprintf(hdr, sizeof(hdr),
                                  "{\"type\":\"turn\",\"kind\":\"%s\",\"turn\":%d,\"max_turns\":%d,\"prompt\":%d,\"hit\":%d,\"miss\":%d,\"hit_pct\":%.1f,\"comp\":%d,\"user_chat\":",
                                  is_chat ? "chat" : "auto", g_turn_count + 1, kMaxTurns,
                                  pti, hiti, missi, pct, cti);
                    size_t eo = 0;
                    eo = append_raw(g_ev_buf, kEvBufSize, eo, hdr);
                    eo = append_json_str(g_ev_buf, kEvBufSize, eo, chat_txt ? chat_txt : "");
                    eo = append_raw(g_ev_buf, kEvBufSize, eo, ",\"hint\":");
                    eo = append_json_str(g_ev_buf, kEvBufSize, eo, hint_txt ? hint_txt : "");
                    eo = append_raw(g_ev_buf, kEvBufSize, eo, ",\"think\":");
                    eo = append_json_str(g_ev_buf, kEvBufSize, eo, raw_t);
                    eo = append_raw(g_ev_buf, kEvBufSize, eo, ",\"goal\":");
                    eo = append_json_str(g_ev_buf, kEvBufSize, eo, raw_g);
                    eo = append_raw(g_ev_buf, kEvBufSize, eo, ",\"cmd\":");
                    eo = append_json_str(g_ev_buf, kEvBufSize, eo, valid_exec_cmd ? cmd_raw : "CMD NONE");
                    eo = append_raw(g_ev_buf, kEvBufSize, eo, ",\"label\":");
                    eo = append_json_str(g_ev_buf, kEvBufSize, eo, raw_lbl);
                    eo = append_raw(g_ev_buf, kEvBufSize, eo, ",\"reason\":");
                    eo = append_json_str(g_ev_buf, kEvBufSize, eo, raw_r);
                    eo = append_raw(g_ev_buf, kEvBufSize, eo, ",\"reply\":");
                    eo = append_json_str(g_ev_buf, kEvBufSize, eo, raw_rep);
                    eo = append_raw(g_ev_buf, kEvBufSize, eo, "}");
                    emit_json_line("AI_EVENT ", g_ev_buf);
                }

                // Append verbatim user + assistant turn to preserve exact byte-identical prefix cache!
                if (g_turn_count < kMaxTurns && std::strlen(content->valuestring) < kTurnAsstSize) {
                    if (g_lock && xSemaphoreTake(g_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
                        std::snprintf(g_turns[g_turn_count].user, kTurnUserSize, "%s", user_msg);
                        std::snprintf(g_turns[g_turn_count].asst, kTurnAsstSize, "%s", content->valuestring);
                        ++g_turn_count;
                        xSemaphoreGive(g_lock);
                    }
                    if (g_turn_count >= kMaxTurns) {
                        snapshot_batch_summary();
                        if (g_lock && xSemaphoreTake(g_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
                            g_turn_count = 0;
                            xSemaphoreGive(g_lock);
                        } else {
                            g_turn_count = 0;
                        }
                        ESP_LOGI(kTag, "AI multi-turn batch full (%d turns); compacted into next batch summary", kMaxTurns);
                    }
                }
                ok = true;
            }
            cJSON_Delete(act);
        }
    }
    cJSON_Delete(resp);
    return ok;
}

static void ai_task(void*)
{
    char* snap = static_cast<char*>(heap_caps_malloc(kStateBufSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    char* user_msg = static_cast<char*>(heap_caps_malloc(kTurnUserSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    char* last_res = static_cast<char*>(heap_caps_malloc(96, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    char* chat_txt = static_cast<char*>(heap_caps_malloc(kChatSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    char* hint_txt = static_cast<char*>(heap_caps_malloc(kHintSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!snap || !user_msg || !last_res || !chat_txt || !hint_txt) {
        ESP_LOGE(kTag, "Failed to alloc AI context in PSRAM");
        vTaskDelete(nullptr);
        return;
    }
    snapshot_batch_summary();
    while (true) {
        if (!g_wifi_up.load()) {
            if (g_http_client) {
                esp_http_client_cleanup(g_http_client);
                g_http_client = nullptr;
            }
            g_status.store(Status::Connecting);
            vTaskDelay(pdMS_TO_TICKS(600));
            continue;
        }
        // Poll real city weather & sunrise/sunset every 20 min (works even when AI is paused/napping!)
        const int64_t now_us = xTaskGetTickCount() * static_cast<int64_t>(portTICK_PERIOD_MS) * 1000LL;
        if (g_weather_dirty.load() || g_last_weather_us == 0 || (now_us - g_last_weather_us) >= 1200LL * 1000000LL) {
            if (g_http_client) {
                esp_http_client_cleanup(g_http_client);
                g_http_client = nullptr;
            }
            g_weather_dirty.store(false);
            g_last_weather_us = fetch_weather() ? now_us : (now_us - 1170LL * 1000000LL);
        }
        if (g_reset_req.exchange(false)) {
            if (g_lock && xSemaphoreTake(g_lock, pdMS_TO_TICKS(50)) == pdTRUE) {
                g_turn_count = 0;
                if (g_turns) std::memset(g_turns, 0, kMaxTurns * sizeof(TurnEntry));
                xSemaphoreGive(g_lock);
            } else {
                g_turn_count = 0;
            }
            if (g_batch_goal) g_batch_goal[0] = '\0';
            if (g_batch_events) g_batch_events[0] = '\0';
            if (g_http_client) {
                esp_http_client_cleanup(g_http_client);
                g_http_client = nullptr;
            }
            ESP_LOGI(kTag, "AI context wiped for New Game");
        }
        const bool is_chat = g_chat_pending.exchange(false);
        if (!is_chat && (!g_enabled.load() || g_nap_paused.load())) {
            if (g_http_client) {
                esp_http_client_cleanup(g_http_client);
                g_http_client = nullptr;
                ESP_LOGI(kTag, "%s", g_nap_paused.load() ? "AI disconnected for Power Nap (saving tokens)" : "AI disconnected (paused)");
            }
            if (g_nap_paused.load() && g_enabled.load()) {
                g_status.store(Status::Off);
            }
            vTaskDelay(pdMS_TO_TICKS(150));
            continue;
        }
        snap[0] = '\0';
        last_res[0] = '\0';
        chat_txt[0] = '\0';
        hint_txt[0] = '\0';
        if (xSemaphoreTake(g_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
            if (g_state_json) std::snprintf(snap, kStateBufSize, "%s", g_state_json);
            if (g_last_result) std::snprintf(last_res, 96, "%s", g_last_result);
            if (g_hint) std::snprintf(hint_txt, kHintSize, "%s", g_hint);
            if (is_chat && g_chat_msg) std::snprintf(chat_txt, kChatSize, "%s", g_chat_msg);
            xSemaphoreGive(g_lock);
        }
        if (!is_chat && (snap[0] == '\0' || std::strstr(snap, "\"walking\":1") != nullptr || std::strstr(snap, "\"fishing\":1") != nullptr)) {
            vTaskDelay(pdMS_TO_TICKS(200));
            continue;
        }
        size_t uo = 0;
        if (g_turn_count == 0) {
            uo += std::snprintf(user_msg + uo, kTurnUserSize - uo,
                                "SESSION_NOTES:\nGOAL: %s\nRECENT:\n%s",
                                (g_batch_goal && g_batch_goal[0]) ? g_batch_goal : "(fresh start)",
                                (g_batch_events && g_batch_events[0]) ? g_batch_events : "- (none)\n");
        } else {
            uo += std::snprintf(user_msg + uo, kTurnUserSize - uo, "PREV: %s\n", last_res[0] ? last_res : "OK");
        }
        if (hint_txt[0] && uo + 24 < kTurnUserSize) {
            uo += std::snprintf(user_msg + uo, kTurnUserSize - uo, "USER_HINT: %s\n", hint_txt);
        }
        if (is_chat && uo + 24 < kTurnUserSize) {
            if (!g_enabled.load()) uo += std::snprintf(user_msg + uo, kTurnUserSize - uo, "(NOTE: auto-play is paused)\n");
            uo += std::snprintf(user_msg + uo, kTurnUserSize - uo, "USER_CHAT: %s\n", chat_txt);
        }
        if (snap[0] && uo + 16 < kTurnUserSize) {
            std::snprintf(user_msg + uo, kTurnUserSize - uo, "STATE: %s", snap);
        }

        g_status.store(Status::Thinking);
        const bool ok = query_deepseek(user_msg, is_chat, chat_txt, hint_txt);
        if (g_reset_req.load()) {
            // Discard any stale reply that raced with New Game Reset!
            if (xSemaphoreTake(g_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
                g_has_cmd = false;
                g_pending_cmd[0] = '\0';
                g_pending_label[0] = '\0';
                g_pending_reason[0] = '\0';
                g_turn_count = 0;
                xSemaphoreGive(g_lock);
            } else {
                g_turn_count = 0;
            }
        }
        g_status.store(g_enabled.load() ? (ok ? Status::Ready : Status::Error) : Status::Off);
        // Interruptible delay so USER_CHAT gets answered promptly!
        const int wait_ms = is_chat ? 300 : (ok ? 2400 : 4500);
        for (int waited = 0; waited < wait_ms; waited += 100) {
            if (g_chat_pending.load() || g_reset_req.load()) break;
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }
}
#endif

} // namespace

void init()
{
#ifdef HAS_LOCAL_SECRETS
    g_lock = xSemaphoreCreateMutex();
    if (!g_resp_buf) g_resp_buf = static_cast<char*>(heap_caps_malloc(kRespBufSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!g_state_json) {
        g_state_json = static_cast<char*>(heap_caps_calloc(1, kStateBufSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    }
    if (!g_goal) g_goal = static_cast<char*>(heap_caps_calloc(1, 96, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!g_history) g_history = static_cast<char*>(heap_caps_calloc(kHistCap, 80, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!g_last_result) g_last_result = static_cast<char*>(heap_caps_calloc(1, 96, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!g_hint) g_hint = static_cast<char*>(heap_caps_calloc(1, kHintSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!g_chat_msg) g_chat_msg = static_cast<char*>(heap_caps_calloc(1, kChatSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!g_turns) g_turns = static_cast<TurnEntry*>(heap_caps_calloc(kMaxTurns, sizeof(TurnEntry), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!g_batch_goal) g_batch_goal = static_cast<char*>(heap_caps_calloc(1, 96, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!g_batch_events) g_batch_events = static_cast<char*>(heap_caps_calloc(1, 384, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!g_req_buf) g_req_buf = static_cast<char*>(heap_caps_malloc(kReqBufSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!g_ev_buf) g_ev_buf = static_cast<char*>(heap_caps_malloc(kEvBufSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    esp_err_t e = esp_netif_init();
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(kTag, "netif init failed: %d", e);
        return;
    }
    e = esp_event_loop_create_default();
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(kTag, "event loop failed: %d", e);
        return;
    }
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t wcfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wcfg));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, nullptr));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, nullptr));

    wifi_config_t sta{};
    std::snprintf(reinterpret_cast<char*>(sta.sta.ssid), sizeof(sta.sta.ssid), "%s", PFARM_WIFI_SSID);
    std::snprintf(reinterpret_cast<char*>(sta.sta.password), sizeof(sta.sta.password), "%s", PFARM_WIFI_PASS);
    sta.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta));
    ESP_ERROR_CHECK(esp_wifi_start());
    g_status.store(Status::Connecting);

    xTaskCreatePinnedToCore(ai_task, "deepseek_ai", 12288, nullptr, 2, nullptr, 1);
    ESP_LOGI(kTag, "Wi-Fi Direct DeepSeek agent started (SSID=%s, tap AI badge to toggle)", PFARM_WIFI_SSID);
#else
    ESP_LOGI(kTag, "No main/local_secrets.h found; Wi-Fi AI disabled (USB bridge still active)");
#endif
}

void setEnabled(bool enabled)
{
#ifdef HAS_LOCAL_SECRETS
    g_enabled.store(enabled);
    if (!enabled) g_status.store(g_wifi_up.load() ? Status::Off : Status::Connecting);
    else g_status.store(g_wifi_up.load() ? Status::Ready : Status::Connecting);
#else
    (void)enabled;
#endif
}

bool isEnabled()
{
#ifdef HAS_LOCAL_SECRETS
    return g_enabled.load();
#else
    return false;
#endif
}

void setNapPaused(bool paused)
{
#ifdef HAS_LOCAL_SECRETS
    const bool prev = g_nap_paused.exchange(paused);
    if (prev != paused) {
        if (paused) g_status.store(Status::Off);
        else g_status.store(g_enabled.load() ? (g_wifi_up.load() ? Status::Ready : Status::Connecting) : Status::Off);
    }
#else
    (void)paused;
#endif
}

bool isNapPaused()
{
#ifdef HAS_LOCAL_SECRETS
    return g_nap_paused.load();
#else
    return false;
#endif
}

void resetContext()
{
#ifdef HAS_LOCAL_SECRETS
    if (g_lock && xSemaphoreTake(g_lock, pdMS_TO_TICKS(50)) == pdTRUE) {
        g_has_cmd = false;
        g_pending_cmd[0] = '\0';
        g_pending_label[0] = '\0';
        g_pending_reason[0] = '\0';
        if (g_state_json) g_state_json[0] = '\0';
        if (g_goal) g_goal[0] = '\0';
        if (g_last_result) g_last_result[0] = '\0';
        if (g_history) std::memset(g_history, 0, static_cast<size_t>(kHistCap) * 80);
        g_hist_head = 0;
        g_hist_count = 0;
        xSemaphoreGive(g_lock);
    }
    g_reset_req.store(true);
#endif
}

Status getStatus()
{
#ifdef HAS_LOCAL_SECRETS
    return g_status.load();
#else
    return Status::Off;
#endif
}

void updateStateSnapshot(const char* state_json)
{
#ifdef HAS_LOCAL_SECRETS
    if (!g_lock || !state_json || !g_state_json) return;
    if (xSemaphoreTake(g_lock, pdMS_TO_TICKS(5)) == pdTRUE) {
        std::snprintf(g_state_json, kStateBufSize, "%s", state_json);
        xSemaphoreGive(g_lock);
    }
#else
    (void)state_json;
#endif
}

void recordActionResult(const char* cmd, const char* result)
{
#ifdef HAS_LOCAL_SECRETS
    if (!g_lock || !g_history || !cmd) return;
    if (xSemaphoreTake(g_lock, pdMS_TO_TICKS(10)) == pdTRUE) {
        char* slot = g_history + g_hist_head * 80;
        std::snprintf(slot, 80, "%s -> %s", cmd, (result && result[0]) ? result : "OK");
        if (g_last_result) std::snprintf(g_last_result, 96, "%s", slot);
        g_hist_head = (g_hist_head + 1) % kHistCap;
        if (g_hist_count < kHistCap) ++g_hist_count;
        xSemaphoreGive(g_lock);
    }
#else
    (void)cmd; (void)result;
#endif
}

void setDirectorHint(const char* hint)
{
#ifdef HAS_LOCAL_SECRETS
    if (!g_lock || !g_hint) return;
    char safe[kHintSize]{};
    if (hint) std::snprintf(safe, sizeof(safe), "%s", hint);
    if (xSemaphoreTake(g_lock, pdMS_TO_TICKS(30)) == pdTRUE) {
        std::snprintf(g_hint, kHintSize, "%s", safe);
        xSemaphoreGive(g_lock);
    }
    char eb[512];
    size_t eo = 0;
    eo = append_raw(eb, sizeof(eb), eo, "{\"type\":\"hint\",\"text\":");
    eo = append_json_str(eb, sizeof(eb), eo, safe);
    eo = append_raw(eb, sizeof(eb), eo, "}");
    emit_json_line("AI_EVENT ", eb);
#else
    (void)hint;
#endif
}

void queueChatMessage(const char* msg)
{
#ifdef HAS_LOCAL_SECRETS
    if (!g_lock || !g_chat_msg || !msg || !msg[0]) return;
    char safe[kChatSize]{};
    std::snprintf(safe, sizeof(safe), "%s", msg);
    if (xSemaphoreTake(g_lock, pdMS_TO_TICKS(30)) == pdTRUE) {
        std::snprintf(g_chat_msg, kChatSize, "%s", safe);
        xSemaphoreGive(g_lock);
    }
    g_chat_pending.store(true);
    char eb[512];
    size_t eo = 0;
    eo = append_raw(eb, sizeof(eb), eo, "{\"type\":\"user_chat\",\"text\":");
    eo = append_json_str(eb, sizeof(eb), eo, safe);
    eo = append_raw(eb, sizeof(eb), eo, "}");
    emit_json_line("AI_EVENT ", eb);
#else
    (void)msg;
#endif
}

void dumpContextJson()
{
#ifdef HAS_LOCAL_SECRETS
    if (!g_lock || !g_turns) {
        emit_json_line("AI_CTX ", "{\"error\":\"uninitialized\"}");
        return;
    }
    // Snapshot into temporary PSRAM buffer so g_lock is only held briefly and nothing truncates!
    constexpr size_t kOutCap = 20480;
    char* out = static_cast<char*>(heap_caps_malloc(kOutCap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!out) {
        emit_json_line("AI_CTX ", "{\"error\":\"oom\"}");
        return;
    }
    size_t off = 0;
    if (xSemaphoreTake(g_lock, pdMS_TO_TICKS(50)) == pdTRUE) {
        char hdr[192];
        std::snprintf(hdr, sizeof(hdr),
                      "{\"enabled\":%s,\"status\":%d,\"nap_paused\":%s,\"turn_count\":%d,\"max_turns\":%d,\"goal\":",
                      g_enabled.load() ? "true" : "false",
                      static_cast<int>(g_status.load()),
                      g_nap_paused.load() ? "true" : "false",
                      g_turn_count, kMaxTurns);
        off = append_raw(out, kOutCap, off, hdr);
        off = append_json_str(out, kOutCap, off, g_goal ? g_goal : "");
        off = append_raw(out, kOutCap, off, ",\"hint\":");
        off = append_json_str(out, kOutCap, off, g_hint ? g_hint : "");
        off = append_raw(out, kOutCap, off, ",\"last_result\":");
        off = append_json_str(out, kOutCap, off, g_last_result ? g_last_result : "");
        off = append_raw(out, kOutCap, off, ",\"turns\":[");
        for (int i = 0; i < g_turn_count && off + 1800 < kOutCap; ++i) {
            if (i > 0) off = append_raw(out, kOutCap, off, ",");
            // Keep compact excerpt of user STATE if needed so all 12 turns fit comfortably in 12 KB!
            const char* st = std::strstr(g_turns[i].user, "STATE:");
            char u_short[512]{};
            if (st && st > g_turns[i].user) {
                const size_t prefix_len = std::min<size_t>(sizeof(u_short) - 16, static_cast<size_t>(st - g_turns[i].user));
                std::memcpy(u_short, g_turns[i].user, prefix_len);
                std::snprintf(u_short + prefix_len, sizeof(u_short) - prefix_len, "STATE:{...}");
            } else {
                std::snprintf(u_short, sizeof(u_short), "%.511s", g_turns[i].user);
            }
            off = append_raw(out, kOutCap, off, "{\"u\":");
            off = append_json_str(out, kOutCap, off, u_short);
            off = append_raw(out, kOutCap, off, ",\"a\":");
            off = append_json_str(out, kOutCap, off, g_turns[i].asst);
            off = append_raw(out, kOutCap, off, "}");
        }
        off = append_raw(out, kOutCap, off, "]}");
        xSemaphoreGive(g_lock);
    } else {
        off = append_raw(out, kOutCap, off, "{\"error\":\"busy\"}");
    }
    emit_json_line("AI_CTX ", out);
    heap_caps_free(out);
#else
    emit_json_line("AI_CTX ", "{\"enabled\":false,\"error\":\"no_secrets\"}");
#endif
}

bool pollCommand(char* cmd_out, size_t cmd_sz, char* label_out, size_t label_sz,
                 char* reason_out, size_t reason_sz)
{
#ifdef HAS_LOCAL_SECRETS
    if (!g_lock) return false;
    bool got = false;
    if (xSemaphoreTake(g_lock, 0) == pdTRUE) {
        if (g_has_cmd) {
            std::snprintf(cmd_out, cmd_sz, "%s", g_pending_cmd);
            std::snprintf(label_out, label_sz, "%s", g_pending_label);
            if (reason_out && reason_sz > 0) {
                std::snprintf(reason_out, reason_sz, "%s", g_pending_reason);
            }
            g_has_cmd = false;
            got = true;
        }
        xSemaphoreGive(g_lock);
    }
    return got;
#else
    (void)cmd_out; (void)cmd_sz; (void)label_out; (void)label_sz; (void)reason_out; (void)reason_sz;
    return false;
#endif
}

bool isTimeSynced()
{
#ifdef HAS_LOCAL_SECRETS
    std::time_t now = 0;
    std::time(&now);
    struct tm t{};
    localtime_r(&now, &t);
    return t.tm_year >= 120; // >= 2020
#else
    return false;
#endif
}

void setWeatherCity(uint8_t city_idx)
{
#ifdef HAS_LOCAL_SECRETS
    const uint8_t ci = std::min<uint8_t>(4, city_idx);
    if (g_weather_city.exchange(ci) != ci) {
        g_weather_dirty.store(true);
    }
#else
    (void)city_idx;
#endif
}

bool getWeather(WeatherInfo& out)
{
#ifdef HAS_LOCAL_SECRETS
    if (!g_lock) return false;
    bool ok = false;
    if (xSemaphoreTake(g_lock, 0) == pdTRUE) {
        if (g_weather.valid) { out = g_weather; ok = true; }
        xSemaphoreGive(g_lock);
    }
    return ok;
#else
    (void)out;
    return false;
#endif
}

bool getLocalTime(int& out_year, int& out_mon, int& out_mday, float& out_minutes)
{
#ifdef HAS_LOCAL_SECRETS
    std::time_t now = 0;
    std::time(&now);
    struct tm t{};
    localtime_r(&now, &t);
    if (t.tm_year < 120) return false;
    out_year = t.tm_year + 1900;
    out_mon = t.tm_mon + 1;
    out_mday = t.tm_mday;
    out_minutes = static_cast<float>(t.tm_hour * 60 + t.tm_min) + static_cast<float>(t.tm_sec) / 60.0f;
    if (!g_logged_sntp.exchange(true)) {
        ESP_LOGI(kTag, "SNTP synced real local date/time: %04d-%02d-%02d %02d:%02d:%02d CST-8",
                 out_year, out_mon, out_mday, t.tm_hour, t.tm_min, t.tm_sec);
    }
    return true;
#else
    (void)out_year; (void)out_mon; (void)out_mday; (void)out_minutes;
    return false;
#endif
}

} // namespace ai_agent
