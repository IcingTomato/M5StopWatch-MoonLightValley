#pragma once

#include <cstddef>
#include <cstdint>

namespace ai_agent {

enum class Status : uint8_t {
    Off = 0,
    Connecting,
    Ready,
    Thinking,
    Error,
};

// Starts Wi-Fi STA and a Core-1 background task that queries DeepSeek when enabled.
void init();
void setEnabled(bool enabled);
bool isEnabled();
void setNapPaused(bool paused);
bool isNapPaused();
void resetContext(); // Wipes multi-turn memory, goals, history & pending command on New Game!
Status getStatus();

// Called periodically on Core 0 to pass the latest single-line JSON farm snapshot.
void updateStateSnapshot(const char* state_json);

// Records the actual execution outcome of an AI command so DeepSeek learns from history.
void recordActionResult(const char* cmd, const char* result);

// User intervention & direct chat (UTF-8 supported, zero secrets exposed):
void setDirectorHint(const char* hint);
void queueChatMessage(const char* msg);
void dumpContextJson();

// Called on Core 0 render loop; returns true if a new DeepSeek command arrived.
bool pollCommand(char* cmd_out, size_t cmd_sz, char* label_out, size_t label_sz,
                 char* reason_out, size_t reason_sz);

// Returns true once SNTP synced real local date/time (Asia/Shanghai, CST-8).
bool getLocalTime(int& out_year, int& out_mon, int& out_mday, float& out_minutes);
bool isTimeSynced();

struct WeatherInfo {
    bool valid = false;
    uint8_t city = 0;       // 0=Shanghai, 1=Beijing, 2=Hangzhou, 3=Shenzhen, 4=Tokyo
    float temp_c = 0.0f;
    uint8_t wmo_code = 0;
    int sunrise_min = 420;  // minutes since midnight (e.g. 07:00)
    int sunset_min = 1020;  // minutes since midnight (e.g. 17:00)
};
void setWeatherCity(uint8_t city_idx);
bool getWeather(WeatherInfo& out);

} // namespace ai_agent
