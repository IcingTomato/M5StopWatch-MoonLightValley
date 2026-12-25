#include "audio_sfx.h"

#include <driver/i2c_master.h>
#include <driver/i2s_std.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace audio_sfx {

namespace {

constexpr const char* kTag = "AUDIO_SFX";
constexpr int kSampleRate = 44100; // Matches factory M5StopWatch hal_audio.cpp!
constexpr gpio_num_t kPinMclk = GPIO_NUM_18;
constexpr gpio_num_t kPinBclk = GPIO_NUM_17;
constexpr gpio_num_t kPinLrck = GPIO_NUM_15;
constexpr gpio_num_t kPinDout = GPIO_NUM_21;

struct Note {
    float freq_hz;
    uint16_t dur_ms;
    uint8_t wave; // 0=bell-sine, 1=kalimba-tri, 2=soft-wood, 3=earth-thud
    float gain;
};

static i2s_chan_handle_t g_tx = nullptr;
static QueueHandle_t g_q = nullptr;
static bool g_ready = false;
static bool g_muted = false;

static bool es_write(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t val)
{
    const uint8_t b[2] = {reg, val};
    return i2c_master_transmit(dev, b, 2, 20) == ESP_OK;
}

static bool init_es8311(i2c_master_bus_handle_t bus)
{
    uint8_t addr = 0;
    const uint8_t cands[2] = {0x18, 0x19};
    for (uint8_t a : cands) {
        if (i2c_master_probe(bus, a, 25) == ESP_OK) {
            addr = a;
            break;
        }
    }
    if (!addr) {
        ESP_LOGW(kTag, "ES8311 not found on I2C bus");
        return false;
    }

    i2c_device_config_t dc{};
    dc.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dc.device_address = addr;
    dc.scl_speed_hz = 100000;
    i2c_master_dev_handle_t dev = nullptr;
    if (i2c_master_bus_add_device(bus, &dc, &dev) != ESP_OK) return false;

    // Exact ES8311 slave startup sequence @ 44.1 kHz, MCLK = 11.2896 MHz (256 * fs)
    // Coeffs from es8311.c: pre_div=1, pre_multi=1, adc_div=1, dac_div=1,
    // fs_mode=0, lrck_h=0x00, lrck_l=0xFF, bclk_div=4(3), adc_osr=0x10, dac_osr=0x10.
    bool ok = true;
    ok &= es_write(dev, 0x44, 0x08);
    ok &= es_write(dev, 0x44, 0x08);
    ok &= es_write(dev, 0x01, 0x30);
    ok &= es_write(dev, 0x02, 0x00); // pre_div=1, pre_multi=1
    ok &= es_write(dev, 0x03, 0x10); // fs_mode=0, adc_osr=0x10
    ok &= es_write(dev, 0x04, 0x10); // dac_osr=0x10 (44.1 kHz!)
    ok &= es_write(dev, 0x05, 0x00); // adc_div=1, dac_div=1
    ok &= es_write(dev, 0x06, 0x03); // bclk_div=4 (4-1)
    ok &= es_write(dev, 0x07, 0x00); // lrck_h
    ok &= es_write(dev, 0x08, 0xFF); // lrck_l
    ok &= es_write(dev, 0x09, 0x0C); // SDPIN: I2S 16-bit
    ok &= es_write(dev, 0x0A, 0x0C); // SDPOUT: I2S 16-bit
    ok &= es_write(dev, 0x0B, 0x00);
    ok &= es_write(dev, 0x0C, 0x00);
    ok &= es_write(dev, 0x10, 0x1F);
    ok &= es_write(dev, 0x11, 0x7F);
    ok &= es_write(dev, 0x00, 0x80); // power up CSM, slave mode
    ok &= es_write(dev, 0x01, 0x3F); // enable all clocks (MCLK pin)
    ok &= es_write(dev, 0x13, 0x10);
    ok &= es_write(dev, 0x1B, 0x0A);
    ok &= es_write(dev, 0x1C, 0x6A);
    ok &= es_write(dev, 0x0E, 0x02); // analog power up
    ok &= es_write(dev, 0x12, 0x00); // enable DAC
    ok &= es_write(dev, 0x14, 0x1A);
    ok &= es_write(dev, 0x0D, 0x01); // power up analog/VMID
    ok &= es_write(dev, 0x37, 0x08); // DAC ramp rate
    ok &= es_write(dev, 0x31, 0x00); // unmute DAC
    ok &= es_write(dev, 0x32, 0xB2); // warm crisp volume, zero clipping
    ESP_LOGI(kTag, "ES8311 @ 0x%02X init %s (44.1kHz)", addr, ok ? "OK" : "partial");
    return ok;
}

static void emit_note(const Note& n, uint32_t& lfsr)
{
    static int16_t buf[256 * 2];
    const int total = std::max(1, (kSampleRate * n.dur_ms) / 1000);
    const int attack = std::max(1, std::min(total / 4, kSampleRate * 4 / 1000));
    constexpr float kTwoPi = 6.283185307f;
    float phase = 0.0f;
    float freq = n.freq_hz;
    int done = 0;

    while (done < total) {
        const int chunk = std::min(256, total - done);
        for (int i = 0; i < chunk; ++i) {
            const int idx = done + i;
            const float u = static_cast<float>(idx) / static_cast<float>(total);
            // Smooth raised-cosine attack + exponential musical decay (zero clicks/pops!)
            float env = 1.0f;
            if (idx < attack) {
                env = 0.5f * (1.0f - std::cos(3.14159265f * static_cast<float>(idx) / static_cast<float>(attack)));
            } else {
                const float d = static_cast<float>(idx - attack) / static_cast<float>(std::max(1, total - attack));
                env = std::exp(-3.4f * d) * (1.0f - d * d);
            }

            float s = 0.0f;
            if (n.wave == 0) {
                // Pure warm bell sine + subtle 2nd harmonic shimmer
                s = 0.85f * std::sin(phase * kTwoPi) + 0.15f * std::sin(phase * kTwoPi * 2.0f) * (1.0f - u);
            } else if (n.wave == 1) {
                // Soft triangle kalimba chime
                const float f = phase - std::floor(phase);
                s = (f < 0.5f) ? (4.0f * f - 1.0f) : (3.0f - 4.0f * f);
            } else if (n.wave == 2) {
                // Muted wooden marimba knock
                s = 0.80f * std::sin(phase * kTwoPi) + 0.20f * std::sin(phase * kTwoPi * 3.0f) * std::exp(-8.0f * u);
            } else {
                // Tight earthy hoe thud (quick pitch drop + short soft noise transient)
                freq = n.freq_hz * (0.55f + 0.45f * (1.0f - u));
                lfsr ^= lfsr << 13; lfsr ^= lfsr >> 17; lfsr ^= lfsr << 5;
                const float nz = (static_cast<int32_t>(lfsr & 0xFFFF) - 32768) / 32768.0f;
                s = 0.35f * nz * std::exp(-6.0f * u) + 0.65f * std::sin(phase * kTwoPi);
            }
            phase += freq / static_cast<float>(kSampleRate);
            const int16_t v = static_cast<int16_t>(std::clamp(s * env * n.gain * 16500.0f, -28000.0f, 28000.0f));
            buf[i * 2] = v;
            buf[i * 2 + 1] = v;
        }
        size_t written = 0;
        i2s_channel_write(g_tx, buf, static_cast<size_t>(chunk) * 4u, &written, pdMS_TO_TICKS(100));
        done += chunk;
    }
}

static void emit_silence(int ms)
{
    static const int16_t zero[256 * 2]{};
    int left = (kSampleRate * ms) / 1000;
    while (left > 0) {
        const int n = std::min(256, left);
        size_t w = 0;
        i2s_channel_write(g_tx, zero, static_cast<size_t>(n) * 4u, &w, pdMS_TO_TICKS(100));
        left -= n;
    }
}

static void play_pattern(Sfx sfx, uint32_t& lfsr)
{
    switch (sfx) {
        case Sfx::Click:
            emit_note({1046.5f, 28, 2, 0.50f}, lfsr); // crisp wooden tick (C6)
            break;
        case Sfx::Hoe:
            emit_note({195.0f, 70, 3, 0.72f}, lfsr);  // tight earthy thud
            break;
        case Sfx::Water:
            emit_note({784.0f, 38, 0, 0.48f}, lfsr);  // light sparkling droplets (G5-C6-E6)
            emit_note({1046.5f, 42, 0, 0.48f}, lfsr);
            emit_note({1318.5f, 70, 0, 0.46f}, lfsr);
            break;
        case Sfx::Plant:
            emit_note({523.25f, 36, 1, 0.55f}, lfsr); // soft seed pluck (C5-E5)
            emit_note({659.25f, 48, 1, 0.52f}, lfsr);
            break;
        case Sfx::Harvest:
            emit_note({587.33f, 55, 1, 0.60f}, lfsr); // happy crop pop (D5-A5-D6)
            emit_note({880.0f, 65, 0, 0.60f}, lfsr);
            emit_note({1174.66f, 110, 0, 0.58f}, lfsr);
            break;
        case Sfx::Coin:
            emit_note({987.77f, 65, 0, 0.65f}, lfsr); // classic B5 -> E6 bell chime
            emit_note({1318.51f, 210, 0, 0.68f}, lfsr);
            break;
        case Sfx::Pet:
            emit_note({659.25f, 55, 0, 0.55f}, lfsr); // warm gentle heart chime (E5-G#5-B5)
            emit_note({830.61f, 60, 0, 0.56f}, lfsr);
            emit_note({987.77f, 130, 0, 0.58f}, lfsr);
            break;
        case Sfx::Egg:
            emit_note({784.0f, 48, 1, 0.58f}, lfsr);  // crisp egg pluck (G5-C6)
            emit_note({1046.5f, 95, 0, 0.60f}, lfsr);
            break;
        case Sfx::Door:
            emit_note({240.0f, 45, 2, 0.50f}, lfsr);  // cozy wooden door double-knock
            emit_silence(18);
            emit_note({185.0f, 55, 2, 0.45f}, lfsr);
            break;
        case Sfx::Sleep:
            emit_note({523.25f, 110, 0, 0.56f}, lfsr); // warm C-E-G-C lullaby
            emit_note({659.25f, 110, 0, 0.56f}, lfsr);
            emit_note({784.0f, 130, 0, 0.58f}, lfsr);
            emit_note({1046.5f, 280, 0, 0.58f}, lfsr);
            break;
        case Sfx::Error:
            emit_note({220.0f, 55, 2, 0.55f}, lfsr);  // gentle double bonk
            emit_silence(16);
            emit_note({174.6f, 80, 2, 0.50f}, lfsr);
            break;
        case Sfx::Meow:
            emit_note({784.0f, 70, 1, 0.48f}, lfsr);  // cute cat meow chirp (G5-B5-E5)
            emit_note({987.77f, 85, 0, 0.50f}, lfsr);
            emit_note({659.25f, 110, 0, 0.44f}, lfsr);
            break;
        case Sfx::Woof:
            emit_note({320.0f, 55, 3, 0.62f}, lfsr);  // playful dog double-woof
            emit_silence(28);
            emit_note({260.0f, 65, 3, 0.56f}, lfsr);
            break;
    }
    // Flush full DMA ring (> 23ms) so nothing stale remains; auto_clear keeps idle dead silent!
    emit_silence(45);
}

static void sfx_task(void*)
{
    uint32_t lfsr = 0xA3C59AC3u;
    uint8_t code = 0;
    while (true) {
        if (xQueueReceive(g_q, &code, portMAX_DELAY) == pdTRUE) {
            play_pattern(static_cast<Sfx>(code), lfsr);
        }
    }
}

} // namespace

bool init(void* i2c_bus, void (*pa_cb)(bool enable, void* ctx), void* pa_ctx)
{
    if (!i2c_bus) return false;
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = 4;
    chan_cfg.dma_frame_num = 256;
    chan_cfg.auto_clear_after_cb = true; // CRITICAL: send zeros when idle instead of looping stale DMA buffers!
    if (i2s_new_channel(&chan_cfg, &g_tx, nullptr) != ESP_OK) {
        ESP_LOGW(kTag, "i2s_new_channel failed");
        return false;
    }
    i2s_std_config_t std_cfg{};
    std_cfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(kSampleRate);
    std_cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
    std_cfg.gpio_cfg.mclk = kPinMclk;
    std_cfg.gpio_cfg.bclk = kPinBclk;
    std_cfg.gpio_cfg.ws = kPinLrck;
    std_cfg.gpio_cfg.dout = kPinDout;
    std_cfg.gpio_cfg.din = I2S_GPIO_UNUSED;
    if (i2s_channel_init_std_mode(g_tx, &std_cfg) != ESP_OK || i2s_channel_enable(g_tx) != ESP_OK) {
        ESP_LOGW(kTag, "i2s_channel init/enable failed");
        return false;
    }
    emit_silence(30); // Pre-fill DMA ring with zeros before enabling codec & PA (zero startup pop!)
    vTaskDelay(pdMS_TO_TICKS(10));
    if (!init_es8311(static_cast<i2c_master_bus_handle_t>(i2c_bus))) {
        return false;
    }
    if (pa_cb) pa_cb(true, pa_ctx);

    g_q = xQueueCreate(8, sizeof(uint8_t));
    if (!g_q) return false;
    xTaskCreatePinnedToCore(sfx_task, "audio_sfx", 3072, nullptr, 3, nullptr, 1);
    g_ready = true;
    ESP_LOGI(kTag, "Cozy synth SFX ready @ %d Hz (auto_clear=1, Core 1)", kSampleRate);
    return true;
}

void play(Sfx sfx)
{
    if (!g_ready || !g_q || g_muted) return;
    const uint8_t code = static_cast<uint8_t>(sfx);
    xQueueSend(g_q, &code, 0);
}

void setMuted(bool muted) { g_muted = muted; }
bool isMuted() { return g_muted; }

} // namespace audio_sfx
