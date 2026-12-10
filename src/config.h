#pragma once

#include "bepinex_compat.h"
#include "perf_fix_api.h"

#include <cstdint>
#include <string>

struct PerfFixConfig {
    bool enabled = true;
    std::wstring target_process; // empty = auto-detect any Unity IL2CPP host next to GameAssembly.dll
    bool fix_physics_raycast = true;
    bool fix_cursor_spam = true;
    bool cache_display_metrics = true;
    int display_cache_refresh_ms = 500;
    bool coalesce_menu_mouse = true;
    bool batch_gameplay_visuals = true;
    bool fix_audio_thread_leak = true;
    bool legacy_gameplay_coalesce_ignored = false;
    bool loaded_legacy_config_file = false;
    bool managed_by_host = false;
    bool write_file_log = true;
    std::wstring custom_log_dir;
    int il2cpp_init_grace_ms = 300;
    int init_timeout_sec = 60;
    mousefix::BepInExCompatMode bepinex_compat_mode = mousefix::BepInExCompatMode::Auto;
    int bepinex_init_timeout_sec = 180;
    int bepinex_post_window_grace_ms = 1500;
    bool log_enabled = true;
    int log_stats_interval_sec = 10;
    int log_hitch_ms = 0;
};

extern PerfFixConfig g_cfg;

std::wstring GetExecutableDirectory();
std::wstring GetExecutableFileName();
void LoadPerfFixConfig(const std::wstring& exeDir);
void ApplyExternalPerfFixConfig(const PerfFixExternalConfig& cfg, bool initialLoad);
void SetPerfFixLogCallback(PerfFixLogCallback cb);
void ClearPerfFixLogCallback();
void InitPerfFixLog(const std::wstring& exeDir);
void PerfFixLog(const char* fmt, ...);
void ClosePerfFixLog();
