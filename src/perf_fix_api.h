#pragma once

#include <cstddef>
#include <cstdint>

extern "C" {

constexpr uint32_t kPerfFixApiVersion = 1;

enum PerfFixLogLevel : int32_t {
    kPerfFixLogInfo = 0,
    kPerfFixLogWarn = 1,
    kPerfFixLogError = 2,
};

enum PerfFixInitResult : int32_t {
    kPerfFixInitStarted = 0,
    kPerfFixInitAlreadyActive = 1,
    kPerfFixInitInvalidArg = -1,
    kPerfFixInitThreadFailed = -2,
};

using PerfFixLogCallback = void (*)(int32_t level, const char* utf8Message);

// Versioned, fixed-layout C ABI struct shared between native InFalsusPerfPatch.dll
// and managed hosts (e.g., BepInEx 6 IL2CPP loader plugin).
// Uses fixed-width integer types & UTF-16 code units (uint16_t) for identical layout on
// Windows x64 and macOS/Linux host unit tests.
struct PerfFixExternalConfig {
    uint32_t struct_size;
    uint32_t api_version;
    int32_t enabled;
    int32_t fix_physics_raycast;
    int32_t fix_cursor_spam;
    int32_t cache_display_metrics;
    int32_t display_cache_refresh_ms;
    int32_t coalesce_menu_mouse;
    int32_t batch_gameplay_visuals;
    int32_t fix_audio_thread_leak;
    int32_t bepinex_init_timeout_sec;
    int32_t bepinex_post_window_grace_ms;
    int32_t log_enabled;
    int32_t log_stats_interval_sec;
    int32_t log_hitch_ms;
    int32_t write_file_log;
    const uint16_t* log_dir_utf16;
    PerfFixLogCallback log_callback;
};

static_assert(sizeof(PerfFixExternalConfig) == 80,
              "PerfFixExternalConfig must stay 80 bytes on 64-bit platforms");

} // extern "C"

namespace mousefix {

inline bool IsValidExternalConfigHeader(const PerfFixExternalConfig* cfg) {
    return cfg != nullptr &&
           cfg->struct_size == sizeof(PerfFixExternalConfig) &&
           cfg->api_version == kPerfFixApiVersion;
}

inline int ClampDisplayRefreshMs(int ms) {
    if (ms < 50) return 50;
    if (ms > 10000) return 10000;
    return ms;
}

inline int ClampBepInExTimeoutSec(int sec) {
    if (sec < 30) return 30;
    if (sec > 600) return 600;
    return sec;
}

inline int ClampBepInExPostWindowGraceMs(int ms) {
    if (ms < 0) return 0;
    if (ms > 15000) return 15000;
    return ms;
}

inline int ClampNonNegative(int val) {
    return val < 0 ? 0 : val;
}

inline int32_t ClassifyLogLevel(const char* msg) {
    if (!msg) return kPerfFixLogInfo;
    if (msg[0] == '[' && msg[1] == 'E' && msg[2] == 'R' && msg[3] == 'R' &&
        msg[4] == 'O' && msg[5] == 'R' && msg[6] == ']') {
        return kPerfFixLogError;
    }
    if (msg[0] == '[' && msg[1] == 'W' && msg[2] == 'A' && msg[3] == 'R' &&
        msg[4] == 'N' && msg[5] == ']') {
        return kPerfFixLogWarn;
    }
    return kPerfFixLogInfo;
}

} // namespace mousefix
