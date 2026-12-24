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
    // v1.3.0 Layer 7: VideoPlayer & Boss CG/VFX optimization
    bool optimize_video_player = true;     // default ON: skipOnDrop=true + screen-capped RT (lossless)
    bool disable_title_frame_skipping = false; // startup only; requires optimize_video_player
    bool disable_reveal_frame_skipping = false;
    bool disable_bga_intro_frame_skipping = false;
    bool disable_dive_records_frame_skipping = false;
    bool video_rt_cap_to_screen = true;    // default ON: cap oversized 2560x1440 video RT to screen res
    int video_rt_max_height = 0;           // default OFF (0): optional lower height cap (e.g. 720, 540)
    bool reduce_post_process_blur = false; // default OFF: optional force downsampled BlurRendererFeature
    // v1.3.0 Layer 8: RenderTexture native object leak fix
    bool fix_rt_leak = true;               // default ON: Object.Destroy() leaked RTs on OnDestroy/OnDisable
    // v1.3.0 Layer 9: Wine/CrossOver FMOD DSP buffer optional override (default 0 = vanilla)
    int fmod_dsp_buffer_length = 0;
    int fmod_dsp_num_buffers = 0;
    // v1.4.0 Layer 10: Lossless Boss VFX Material LocalKeyword thrash elimination (default ON)
    bool fix_boss_vfx_keyword_thrash = true;
    // v1.4.0 Layer 11: Optional low-spec / CrossOver Boss VFX RenderGraph RT resolution scale (default 100 = OFF)
    int boss_vfx_rt_scale = 100;
    int judgement_vfx_rt_scale = 100;
    // v1.5.0 Layer 12: FMOD WASAPI audio device sync & auto-follow
    bool fix_fmod_audio_device_sync = true;        // Layer 12A (default ON): fix Case 2 UI/FMOD desync + reconnect recovery
    bool fmod_auto_follow_default_device = false;  // Layer 12B (default OFF): follow Windows default WASAPI device live
    // v1.6.0 Layers 13, 14, 15: FMOD spin thread fix, VFX blur collapse/half-rate, idle post-process pruning
    bool fix_fmod_spin_thread = true;              // Layer 13 (default ON): eliminate 100% single-core FMOD-UpdateThread busy spin
    int vfx_blur_mode = 0;                         // Layer 14 (default 0=Native): 1=Collapse 16->3, 2=Collapse+Half-Rate
    bool skip_idle_postprocess = true;             // Layer 15 (default ON): prune inactive URP post-process features losslessly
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
    bool noisy_logging = false; // API v6: allow high-frequency hitch/focus/lock/periodic logs
    bool exclude_logging_from_timing = false; // API v6/BepInEx: keep diagnostic logging out of hitch timing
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
// Returns true only after the bounded async log worker has fully stopped.
// A false result leaves the worker handle intact so a later shutdown attempt can retry.
bool ClosePerfFixLog();
