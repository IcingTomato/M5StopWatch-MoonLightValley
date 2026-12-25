#pragma once

#include <cstdint>

namespace audio_sfx {

enum class Sfx : uint8_t {
    Click = 0,
    Hoe,
    Water,
    Plant,
    Harvest,
    Coin,
    Pet,
    Egg,
    Door,
    Sleep,
    Error,
    Meow,
    Woof,
};

// Initializes bare-metal ES8311 DAC + I2S0 TX + Core-1 synth task using existing I2C bus.
bool init(void* i2c_bus, void (*pa_cb)(bool enable, void* ctx), void* pa_ctx);

// Non-blocking sound trigger (safe from Core-0 render loop).
void play(Sfx sfx);
void setMuted(bool muted);
bool isMuted();

} // namespace audio_sfx
