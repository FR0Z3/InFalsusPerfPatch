#pragma once

#include <cstddef>
#include <cstdint>

extern "C" {

constexpr uint32_t kPerfFixApiVersionV1 = 1;
constexpr uint32_t kPerfFixApiVersionV2 = 2;
constexpr uint32_t kPerfFixApiVersionV3 = 3;
constexpr uint32_t kPerfFixApiVersionV4 = 4;
constexpr uint32_t kPerfFixApiVersionV5 = 5;
constexpr uint32_t kPerfFixApiVersionV6 = 6;
constexpr uint32_t kPerfFixApiVersionV7 = 7;
constexpr uint32_t kPerfFixApiVersionV8 = 8;
constexpr uint32_t kPerfFixApiVersion = 9;
constexpr uint32_t kPerfFixConfigSizeV1 = 80;
constexpr uint32_t kPerfFixConfigSizeV2 = 112;
constexpr uint32_t kPerfFixConfigSizeV3 = 128;
constexpr uint32_t kPerfFixConfigSizeV4 = 144;
constexpr uint32_t kPerfFixConfigSizeV5 = 160;
constexpr uint32_t kPerfFixConfigSizeV6 = 176;
constexpr uint32_t kPerfFixConfigSizeV7 = 192;
constexpr uint32_t kPerfFixConfigSizeV8 = 208;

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

    // API v2 additions (v1.3.0): Layers 7, 8, 9 (appended at offset 80 for v1 binary compatibility)
    int32_t optimize_video_player;    // Layer 7A: skipOnDrop=true & video RT capping master switch (default 1)
    int32_t video_rt_cap_to_screen;   // Layer 7A: cap VideoPlayer RenderTexture to screen resolution (default 1)
    int32_t video_rt_max_height;      // Layer 7B: optional lower height cap (0 = disabled, e.g. 720 / 540)
    int32_t reduce_post_process_blur; // Layer 7B: optional force downsampled BlurRendererFeature (default 0)
    int32_t fix_rt_leak;              // Layer 8: destroy leaked RenderTextures in VideoPlayer & JudgementLine (default 1)
    int32_t fmod_dsp_buffer_length;   // Layer 9: optional FMOD DSP buffer length override (0 = vanilla)
    int32_t fmod_dsp_num_buffers;     // Layer 9: optional FMOD DSP buffer count override (0 = vanilla)
    int32_t reserved_v2_pad;          // Reserved (must be 0; keeps 8-byte alignment)

    // API v3 additions (v1.4.0): Layers 10 & 11 Boss VFX optimization (appended at offset 112)
    int32_t fix_boss_vfx_keyword_thrash; // Layer 10: lossless Material LocalKeyword OFF->ON dedup (default 1)
    int32_t boss_vfx_rt_scale;           // Layer 11: optional % scale for _SpecialScene_* & HQ Blur RTs (default 100)
    int32_t judgement_vfx_rt_scale;      // Layer 11: optional % scale for JudgementLine/BackgroundDiamond RTs (default 100)
    int32_t reserved_v3_pad;             // Reserved (must be 0; keeps 16-byte alignment)

    // API v4 additions (v1.5.0): Layer 12 FMOD WASAPI audio device sync & auto-follow (appended at offset 128)
    int32_t fix_fmod_audio_device_sync;     // Layer 12A: lossless UI/FMOD audio device sync & reconnect recovery (default 1)
    int32_t fmod_auto_follow_default_device;// Layer 12B: optional WASAPI auto-follow Windows default playback device (default 0)
    int32_t reserved_v4_pad0;               // Reserved (must be 0; keeps 16-byte alignment)
    int32_t reserved_v4_pad1;               // Reserved (must be 0; keeps 16-byte alignment)

    // API v5: startup-only title playback experiment. Leave v4 padding untouched.
    int32_t disable_title_frame_skipping;   // 1 = opt in; all other values preserve vanilla
    int32_t reserved_v5_pad[3];             // Reserved (must be 0)

    // API v6: independent startup-only options, never read from v5 padding.
    int32_t disable_reveal_frame_skipping;
    int32_t disable_bga_intro_frame_skipping;
    int32_t reserved_v6_pad[2];

    // API v7: keep the Dive Records menu independent of existing opt-ins.
    int32_t disable_dive_records_frame_skipping;
    int32_t reserved_v7_pad[3];

    // API v8: optional diagnostic-log timing separation (default 0 preserves prior timing).
    int32_t exclude_logging_from_timing;
    int32_t reserved_v8_pad[3];

    // API v9: opt-in high-frequency diagnostic logs (hitch/focus/lock/periodic stats).
    int32_t noisy_logging;
    int32_t reserved_v9_pad[3];
};

static_assert(offsetof(PerfFixExternalConfig, optimize_video_player) == kPerfFixConfigSizeV1,
              "PerfFixExternalConfig v1 prefix must remain 80 bytes");
static_assert(offsetof(PerfFixExternalConfig, fix_boss_vfx_keyword_thrash) == kPerfFixConfigSizeV2,
              "PerfFixExternalConfig v2 prefix must remain 112 bytes");
static_assert(offsetof(PerfFixExternalConfig, fix_fmod_audio_device_sync) == kPerfFixConfigSizeV3,
              "PerfFixExternalConfig v3 prefix must remain 128 bytes");
static_assert(offsetof(PerfFixExternalConfig, disable_title_frame_skipping) == kPerfFixConfigSizeV4,
              "PerfFixExternalConfig v4 prefix must remain 144 bytes");
static_assert(offsetof(PerfFixExternalConfig, disable_reveal_frame_skipping) == kPerfFixConfigSizeV5,
              "PerfFixExternalConfig v5 prefix must remain 160 bytes");
static_assert(offsetof(PerfFixExternalConfig, disable_dive_records_frame_skipping) == kPerfFixConfigSizeV6,
              "PerfFixExternalConfig v6 prefix must remain 176 bytes");
static_assert(offsetof(PerfFixExternalConfig, exclude_logging_from_timing) == kPerfFixConfigSizeV7,
              "PerfFixExternalConfig v7 prefix must remain 192 bytes");
static_assert(offsetof(PerfFixExternalConfig, noisy_logging) == kPerfFixConfigSizeV8,
              "PerfFixExternalConfig v8 prefix must remain 208 bytes");
static_assert(sizeof(PerfFixExternalConfig) == 224,
              "PerfFixExternalConfig v9 must stay 224 bytes on 64-bit platforms");

} // extern "C"

namespace mousefix {

inline bool IsValidExternalConfigHeader(const PerfFixExternalConfig* cfg) {
    if (!cfg) return false;
    if (cfg->api_version == kPerfFixApiVersion && cfg->struct_size == sizeof(PerfFixExternalConfig)) {
        return true;
    }
    if (cfg->api_version == kPerfFixApiVersionV7 && cfg->struct_size == kPerfFixConfigSizeV7) {
        return true;
    }
    if (cfg->api_version == kPerfFixApiVersionV8 && cfg->struct_size == kPerfFixConfigSizeV8) {
        return true;
    }
    if (cfg->api_version == kPerfFixApiVersionV6 && cfg->struct_size == kPerfFixConfigSizeV6) {
        return true;
    }
    if (cfg->api_version == kPerfFixApiVersionV5 && cfg->struct_size == kPerfFixConfigSizeV5) {
        return true;
    }
    if (cfg->api_version == kPerfFixApiVersionV4 && cfg->struct_size == kPerfFixConfigSizeV4) {
        return true;
    }
    if (cfg->api_version == kPerfFixApiVersionV3 && cfg->struct_size == kPerfFixConfigSizeV3) {
        return true;
    }
    if (cfg->api_version == kPerfFixApiVersionV2 && cfg->struct_size == kPerfFixConfigSizeV2) {
        return true;
    }
    if (cfg->api_version == kPerfFixApiVersionV1 && cfg->struct_size == kPerfFixConfigSizeV1) {
        return true;
    }
    return false;
}

inline bool HasExternalConfigV2Fields(const PerfFixExternalConfig& cfg) {
    return cfg.api_version >= kPerfFixApiVersionV2 && cfg.struct_size >= kPerfFixConfigSizeV2;
}

inline bool HasExternalConfigV3Fields(const PerfFixExternalConfig& cfg) {
    return cfg.api_version >= kPerfFixApiVersionV3 && cfg.struct_size >= kPerfFixConfigSizeV3;
}

inline bool HasExternalConfigV4Fields(const PerfFixExternalConfig& cfg) {
    return cfg.api_version >= kPerfFixApiVersionV4 && cfg.struct_size >= kPerfFixConfigSizeV4;
}

inline bool TitleFrameSkippingDisabledByHost(const PerfFixExternalConfig& cfg) {
    return cfg.api_version >= kPerfFixApiVersionV5 && IsValidExternalConfigHeader(&cfg) &&
           cfg.disable_title_frame_skipping == 1;
}

inline bool HasExternalConfigV6Fields(const PerfFixExternalConfig& cfg) {
    return cfg.api_version >= kPerfFixApiVersionV6 && IsValidExternalConfigHeader(&cfg);
}

inline bool HasExternalConfigV7Fields(const PerfFixExternalConfig& cfg) {
    return cfg.api_version >= kPerfFixApiVersionV7 && cfg.struct_size >= kPerfFixConfigSizeV7 &&
           IsValidExternalConfigHeader(&cfg);
}

inline bool HasExternalConfigV8Fields(const PerfFixExternalConfig& cfg) {
    return cfg.api_version >= kPerfFixApiVersionV8 && cfg.struct_size >= kPerfFixConfigSizeV8 &&
           IsValidExternalConfigHeader(&cfg);
}

inline bool HasExternalConfigV9Fields(const PerfFixExternalConfig& cfg) {
    return cfg.api_version == kPerfFixApiVersion && cfg.struct_size == sizeof(PerfFixExternalConfig);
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
