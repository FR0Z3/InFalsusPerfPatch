#include "boss_vfx_opt.h"
#include "config.h"
#include "render_vfx_opt.h"
#include "video_opt.h"

#include <windows.h>

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <sstream>

PerfFixConfig g_cfg;

namespace {

constexpr wchar_t kConfigFileName[] = L"infalsus_perf_fix.ini";
constexpr wchar_t kLegacyConfigFileName[] = L"infalsus_mouse_fix.ini";
constexpr wchar_t kLogFileName[] = L"infalsus_perf_fix.log";

std::mutex g_log_mutex;
FILE* g_log_file = nullptr;
std::atomic<PerfFixLogCallback> g_log_callback{nullptr};

constexpr size_t kLogMessageBytes = 1024;
constexpr size_t kLogQueueCapacity = 256;

struct LogMessage {
    int32_t level = 0;
    char text[kLogMessageBytes]{};
};

std::mutex g_log_queue_mutex;
std::condition_variable g_log_queue_cv;
std::array<LogMessage, kLogQueueCapacity> g_log_queue{};
size_t g_log_queue_head = 0;
size_t g_log_queue_count = 0;
bool g_log_worker_stop = false;
std::atomic<uint32_t> g_log_dropped{0};
std::atomic<bool> g_log_closed{false};
HANDLE g_log_worker_thread = nullptr;
std::mutex g_log_worker_lifecycle_mutex;

void WriteLogMessage(const LogMessage& msg) {
    {
        std::lock_guard<std::mutex> lock(g_log_mutex);
        if (g_log_file) {
            SYSTEMTIME st{};
            GetLocalTime(&st);
            std::fprintf(g_log_file, "[%02u:%02u:%02u.%03u] %s\n",
                         st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, msg.text);
            std::fflush(g_log_file);
        }
    }

    PerfFixLogCallback cb = g_log_callback.load(std::memory_order_acquire);
    if (cb) {
        cb(msg.level, msg.text);
    }
}

void WriteDroppedSummary(uint32_t dropped) {
    if (dropped == 0) return;
    LogMessage summary;
    summary.level = kPerfFixLogInfo;
    std::snprintf(summary.text, sizeof(summary.text),
                  "[LOG] dropped %u diagnostic message(s) while the async log queue was full",
                  dropped);
    WriteLogMessage(summary);
}

DWORD WINAPI LogWorkerProc(LPVOID) {
    for (;;) {
        WriteDroppedSummary(g_log_dropped.exchange(0, std::memory_order_relaxed));
        LogMessage msg;
        bool have = false;
        {
            std::unique_lock<std::mutex> lock(g_log_queue_mutex);
            g_log_queue_cv.wait(lock, [] { return g_log_worker_stop || g_log_queue_count > 0; });
            if (g_log_queue_count > 0) {
                msg = g_log_queue[g_log_queue_head];
                g_log_queue_head = (g_log_queue_head + 1) % kLogQueueCapacity;
                --g_log_queue_count;
                have = true;
            } else if (g_log_worker_stop) {
                break;
            }
        }
        if (have) WriteLogMessage(msg);
    }
    WriteDroppedSummary(g_log_dropped.exchange(0, std::memory_order_relaxed));
    return 0;
}

bool EnsureLogWorkerStarted() {
    std::lock_guard<std::mutex> lifecycle(g_log_worker_lifecycle_mutex);
    if (g_log_closed.load(std::memory_order_acquire)) return false;
    if (g_log_worker_thread) return true;
    {
        std::lock_guard<std::mutex> lock(g_log_queue_mutex);
        g_log_worker_stop = false;
        g_log_queue_head = 0;
        g_log_queue_count = 0;
    }
    HANDLE thread = CreateThread(nullptr, 0, LogWorkerProc, nullptr, 0, nullptr);
    if (!thread) return false;
    g_log_worker_thread = thread;
    return true;
}

bool StopLogWorker() {
    std::lock_guard<std::mutex> lifecycle(g_log_worker_lifecycle_mutex);
    if (!g_log_worker_thread) return true;
    {
        std::lock_guard<std::mutex> lock(g_log_queue_mutex);
        g_log_worker_stop = true;
    }
    g_log_queue_cv.notify_all();
    if (WaitForSingleObject(g_log_worker_thread, 5000) != WAIT_OBJECT_0) {
        return false;
    }
    CloseHandle(g_log_worker_thread);
    g_log_worker_thread = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_log_queue_mutex);
        g_log_worker_stop = false;
        g_log_queue_head = 0;
        g_log_queue_count = 0;
    }
    g_log_dropped.store(0, std::memory_order_relaxed);
    return true;
}

bool TryEnqueueLogMessage(const LogMessage& msg) {
    if (!EnsureLogWorkerStarted()) return false;
    std::lock_guard<std::mutex> lock(g_log_queue_mutex);
    if (g_log_worker_stop || g_log_queue_count >= kLogQueueCapacity) {
        g_log_dropped.fetch_add(1, std::memory_order_relaxed);
        return true;
    }
    const size_t tail = (g_log_queue_head + g_log_queue_count) % kLogQueueCapacity;
    g_log_queue[tail] = msg;
    ++g_log_queue_count;
    g_log_queue_cv.notify_one();
    return true;
}

std::string Trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n')) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) {
        --end;
    }
    return s.substr(start, end - start);
}

bool ParseBool(const std::string& v, bool fallback) {
    if (v == "1" || v == "true" || v == "TRUE" || v == "True" || v == "yes" || v == "on") return true;
    if (v == "0" || v == "false" || v == "FALSE" || v == "False" || v == "no" || v == "off") return false;
    return fallback;
}

double ParseDouble(const std::string& v, double fallback) {
    if (v.empty()) return fallback;
    char* end = nullptr;
    double val = std::strtod(v.c_str(), &end);
    if (end == v.c_str()) return fallback;
    return val;
}

int ParseInt(const std::string& v, int fallback) {
    if (v.empty()) return fallback;
    char* end = nullptr;
    long val = std::strtol(v.c_str(), &end, 0);
    if (end == v.c_str()) return fallback;
    return static_cast<int>(val);
}

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) return {};
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), len);
    return out;
}

} // namespace

std::wstring GetExecutableDirectory() {
    wchar_t buf[MAX_PATH * 4]{};
    DWORD len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    if (len == 0) return L".";
    std::wstring path(buf, len);
    size_t sep = path.find_last_of(L"\\/");
    if (sep == std::wstring::npos) return L".";
    return path.substr(0, sep);
}

std::wstring GetExecutableFileName() {
    wchar_t buf[MAX_PATH * 4]{};
    DWORD len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    if (len == 0) return {};
    std::wstring path(buf, len);
    size_t sep = path.find_last_of(L"\\/");
    return (sep == std::wstring::npos) ? path : path.substr(sep + 1);
}

void LoadPerfFixConfig(const std::wstring& exeDir) {
    std::wstring iniPath = exeDir + L"\\" + kConfigFileName;
    FILE* fp = _wfopen(iniPath.c_str(), L"rb");
    if (!fp) {
        std::wstring legacyPath = exeDir + L"\\" + kLegacyConfigFileName;
        fp = _wfopen(legacyPath.c_str(), L"rb");
        if (!fp) return;
        g_cfg.loaded_legacy_config_file = true;
    }

    std::string content;
    char buf[4096];
    while (size_t n = std::fread(buf, 1, sizeof(buf), fp)) {
        content.append(buf, n);
    }
    std::fclose(fp);

    std::istringstream in(content);

    std::string section;
    std::string line;
    while (std::getline(in, line)) {
        if (line.size() >= 3 &&
            static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB &&
            static_cast<unsigned char>(line[2]) == 0xBF) {
            line.erase(0, 3);
        }

        size_t semi = line.find(';');
        if (semi != std::string::npos) line.erase(semi);
        size_t hash = line.find('#');
        if (hash != std::string::npos) line.erase(hash);

        line = Trim(line);
        if (line.empty()) continue;

        if (line.front() == '[' && line.back() == ']') {
            section = Trim(line.substr(1, line.size() - 2));
            continue;
        }

        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;

        std::string key = Trim(line.substr(0, eq));
        std::string val = Trim(line.substr(eq + 1));

        if (section == "General" || section.empty()) {
            if (key == "enabled") g_cfg.enabled = ParseBool(val, true);
            else if (key == "target_process") g_cfg.target_process = Utf8ToWide(val);
            else if (key == "fix_physics_raycast") g_cfg.fix_physics_raycast = ParseBool(val, true);
            else if (key == "fix_cursor_spam") g_cfg.fix_cursor_spam = ParseBool(val, true);
            else if (key == "cache_display_metrics") g_cfg.cache_display_metrics = ParseBool(val, true);
            else if (key == "display_cache_refresh_ms") {
                int ms = ParseInt(val, 500);
                if (ms < 50) ms = 50;
                if (ms > 10000) ms = 10000;
                g_cfg.display_cache_refresh_ms = ms;
            }
            else if (key == "coalesce_menu_mouse") g_cfg.coalesce_menu_mouse = ParseBool(val, true);
            else if (key == "batch_gameplay_visuals") g_cfg.batch_gameplay_visuals = ParseBool(val, true);
            else if (key == "fix_audio_thread_leak") g_cfg.fix_audio_thread_leak = ParseBool(val, true);
            else if (key == "optimize_video_player") g_cfg.optimize_video_player = ParseBool(val, true);
            else if (key == "disable_title_frame_skipping") g_cfg.disable_title_frame_skipping = ParseBool(val, false);
            else if (key == "disable_reveal_frame_skipping") g_cfg.disable_reveal_frame_skipping = ParseBool(val, false);
            else if (key == "disable_bga_intro_frame_skipping") g_cfg.disable_bga_intro_frame_skipping = ParseBool(val, false);
            else if (key == "disable_dive_records_frame_skipping") g_cfg.disable_dive_records_frame_skipping = ParseBool(val, false);
            else if (key == "video_rt_cap_to_screen") g_cfg.video_rt_cap_to_screen = ParseBool(val, true);
            else if (key == "video_rt_max_height") {
                g_cfg.video_rt_max_height = mousefix::ClampVideoMaxHeight(ParseInt(val, 0));
            }
            else if (key == "reduce_post_process_blur") g_cfg.reduce_post_process_blur = ParseBool(val, false);
            else if (key == "fix_rt_leak") g_cfg.fix_rt_leak = ParseBool(val, true);
            else if (key == "fmod_dsp_buffer_length") {
                g_cfg.fmod_dsp_buffer_length = mousefix::ClampFmodDspBufferLength(ParseInt(val, 0));
            }
            else if (key == "fmod_dsp_num_buffers") {
                g_cfg.fmod_dsp_num_buffers = mousefix::ClampFmodDspNumBuffers(ParseInt(val, 0));
            }
            else if (key == "fix_boss_vfx_keyword_thrash") {
                g_cfg.fix_boss_vfx_keyword_thrash = ParseBool(val, true);
            }
            else if (key == "boss_vfx_rt_scale") {
                g_cfg.boss_vfx_rt_scale = mousefix::ClampBossVfxRtScale(ParseInt(val, 100));
            }
            else if (key == "judgement_vfx_rt_scale") {
                g_cfg.judgement_vfx_rt_scale = mousefix::ClampBossVfxRtScale(ParseInt(val, 100));
            }
            else if (key == "fix_fmod_audio_device_sync") {
                g_cfg.fix_fmod_audio_device_sync = ParseBool(val, true);
            }
            else if (key == "fmod_auto_follow_default_device") {
                g_cfg.fmod_auto_follow_default_device = ParseBool(val, false);
            }
            else if (key == "fix_fmod_spin_thread") {
                g_cfg.fix_fmod_spin_thread = ParseBool(val, true);
            }
            else if (key == "vfx_blur_mode") {
                g_cfg.vfx_blur_mode = mousefix::ClampVfxBlurMode(ParseInt(val, 0));
            }
            else if (key == "skip_idle_postprocess") {
                g_cfg.skip_idle_postprocess = ParseBool(val, true);
            }
            else if (key == "gameplay_coalesce_ms") {
                if (ParseDouble(val, 0.0) > 0.0) {
                    g_cfg.legacy_gameplay_coalesce_ignored = true;
                }
            }
            else if (key == "il2cpp_init_grace_ms") {
                int ms = ParseInt(val, 300);
                if (ms < 0) ms = 0;
                if (ms > 5000) ms = 5000;
                g_cfg.il2cpp_init_grace_ms = ms;
            }
            else if (key == "init_timeout_sec") {
                int sec = ParseInt(val, 60);
                if (sec < 5) sec = 5;
                if (sec > 300) sec = 300;
                g_cfg.init_timeout_sec = sec;
            }
            else if (key == "bepinex_compat_mode") {
                g_cfg.bepinex_compat_mode = mousefix::ParseBepInExCompatMode(val, mousefix::BepInExCompatMode::Auto);
            }
            else if (key == "bepinex_init_timeout_sec") {
                int sec = ParseInt(val, 180);
                if (sec < 30) sec = 30;
                if (sec > 600) sec = 600;
                g_cfg.bepinex_init_timeout_sec = sec;
            }
            else if (key == "bepinex_post_window_grace_ms") {
                int ms = ParseInt(val, 1500);
                if (ms < 0) ms = 0;
                if (ms > 15000) ms = 15000;
                g_cfg.bepinex_post_window_grace_ms = ms;
            }
            else if (key == "log_enabled") g_cfg.log_enabled = ParseBool(val, true);
            else if (key == "log_stats_interval_sec") {
                int sec = ParseInt(val, 10);
                g_cfg.log_stats_interval_sec = sec < 0 ? 0 : sec;
            }
            else if (key == "log_hitch_ms") {
                int ms = ParseInt(val, 0);
                g_cfg.log_hitch_ms = ms < 0 ? 0 : ms;
            }
            else if (key == "noisy_logging") g_cfg.noisy_logging = ParseBool(val, false);
            else if (key == "exclude_logging_from_timing") g_cfg.exclude_logging_from_timing = ParseBool(val, false);
        }
    }
}

void ApplyExternalPerfFixConfig(const PerfFixExternalConfig& cfg, bool initialLoad) {
    g_cfg.enabled = (cfg.enabled != 0);
    g_cfg.fix_physics_raycast = (cfg.fix_physics_raycast != 0);
    g_cfg.fix_cursor_spam = (cfg.fix_cursor_spam != 0);
    g_cfg.cache_display_metrics = (cfg.cache_display_metrics != 0);
    g_cfg.display_cache_refresh_ms = mousefix::ClampDisplayRefreshMs(cfg.display_cache_refresh_ms);
    g_cfg.coalesce_menu_mouse = (cfg.coalesce_menu_mouse != 0);
    g_cfg.batch_gameplay_visuals = (cfg.batch_gameplay_visuals != 0);
    g_cfg.fix_audio_thread_leak = (cfg.fix_audio_thread_leak != 0);
    if (mousefix::HasExternalConfigV2Fields(cfg)) {
        g_cfg.optimize_video_player = (cfg.optimize_video_player != 0);
        g_cfg.video_rt_cap_to_screen = (cfg.video_rt_cap_to_screen != 0);
        g_cfg.video_rt_max_height = mousefix::ClampVideoMaxHeight(cfg.video_rt_max_height);
        g_cfg.reduce_post_process_blur = (cfg.reduce_post_process_blur != 0);
        g_cfg.fix_rt_leak = (cfg.fix_rt_leak != 0);
        g_cfg.fmod_dsp_buffer_length = mousefix::ClampFmodDspBufferLength(cfg.fmod_dsp_buffer_length);
        g_cfg.fmod_dsp_num_buffers = mousefix::ClampFmodDspNumBuffers(cfg.fmod_dsp_num_buffers);
    }
    if (mousefix::HasExternalConfigV3Fields(cfg)) {
        g_cfg.fix_boss_vfx_keyword_thrash = (cfg.fix_boss_vfx_keyword_thrash != 0);
        g_cfg.boss_vfx_rt_scale = mousefix::ClampBossVfxRtScale(cfg.boss_vfx_rt_scale);
        g_cfg.judgement_vfx_rt_scale = mousefix::ClampBossVfxRtScale(cfg.judgement_vfx_rt_scale);
    }
    if (mousefix::HasExternalConfigV4Fields(cfg)) {
        g_cfg.fix_fmod_audio_device_sync = (cfg.fix_fmod_audio_device_sync != 0);
        g_cfg.fmod_auto_follow_default_device = (cfg.fmod_auto_follow_default_device != 0);
    }
    if (mousefix::HasExternalConfigV5Fields(cfg)) {
        g_cfg.fix_fmod_spin_thread = (cfg.fix_fmod_spin_thread != 0);
        g_cfg.vfx_blur_mode = mousefix::ClampVfxBlurMode(cfg.vfx_blur_mode);
        g_cfg.skip_idle_postprocess = (cfg.skip_idle_postprocess != 0);
    }
    g_cfg.log_enabled = (cfg.log_enabled != 0);
    g_cfg.log_stats_interval_sec = mousefix::ClampNonNegative(cfg.log_stats_interval_sec);
    g_cfg.log_hitch_ms = mousefix::ClampNonNegative(cfg.log_hitch_ms);
    const bool hasPrOptions = mousefix::HasExternalConfigV6Fields(cfg);
    if (hasPrOptions) {
        g_cfg.exclude_logging_from_timing = (cfg.exclude_logging_from_timing == 1);
        g_cfg.noisy_logging = (cfg.noisy_logging == 1);
    }

    if (initialLoad) {
        g_cfg.disable_title_frame_skipping = mousefix::TitleFrameSkippingDisabledByHost(cfg);
        g_cfg.disable_reveal_frame_skipping = hasPrOptions && cfg.disable_reveal_frame_skipping == 1;
        g_cfg.disable_bga_intro_frame_skipping = hasPrOptions && cfg.disable_bga_intro_frame_skipping == 1;
        g_cfg.disable_dive_records_frame_skipping = hasPrOptions &&
                                                    cfg.disable_dive_records_frame_skipping == 1;
        g_cfg.managed_by_host = true;
        g_cfg.bepinex_compat_mode = mousefix::BepInExCompatMode::ForceEnabled;
        g_cfg.bepinex_init_timeout_sec = mousefix::ClampBepInExTimeoutSec(cfg.bepinex_init_timeout_sec);
        g_cfg.bepinex_post_window_grace_ms = mousefix::ClampBepInExPostWindowGraceMs(cfg.bepinex_post_window_grace_ms);
        g_cfg.write_file_log = (cfg.write_file_log != 0);
        g_cfg.custom_log_dir.clear();
        if (cfg.log_dir_utf16 && cfg.log_dir_utf16[0] != 0) {
            g_cfg.custom_log_dir.assign(reinterpret_cast<const wchar_t*>(cfg.log_dir_utf16));
        }
    }
}

void SetPerfFixLogCallback(PerfFixLogCallback cb) {
    if (cb) {
        g_log_closed.store(false, std::memory_order_release);
    }
    g_log_callback.store(cb, std::memory_order_release);
}

void ClearPerfFixLogCallback() {
    g_log_callback.store(nullptr, std::memory_order_release);
}

void InitPerfFixLog(const std::wstring& exeDir) {
    // A native DLL may be initialized again in the same process after a clean
    // shutdown (for example during a loader reload).  The closed gate belongs
    // to the previous logging lifetime, not to the DLL lifetime.
    g_log_closed.store(false, std::memory_order_release);
    if (!g_cfg.log_enabled || !g_cfg.write_file_log) return;
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (g_log_file) return;
    const std::wstring& dir = g_cfg.custom_log_dir.empty() ? exeDir : g_cfg.custom_log_dir;
    std::wstring logPath = dir + L"\\" + kLogFileName;
    g_log_file = _wfopen(logPath.c_str(), L"w");
}

void PerfFixLog(const char* fmt, ...) {
    if (!g_cfg.log_enabled || g_log_closed.load(std::memory_order_acquire)) return;

    LogMessage msg;
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(msg.text, sizeof(msg.text), fmt, args);
    va_end(args);
    msg.text[sizeof(msg.text) - 1] = '\0';
    msg.level = mousefix::ClassifyLogLevel(msg.text);

    if (!TryEnqueueLogMessage(msg) && !g_log_closed.load(std::memory_order_acquire)) {
        // Thread creation can fail on a constrained host; keep the diagnostic log rather than lose it.
        WriteLogMessage(msg);
    }
}

bool ClosePerfFixLog() {
    g_log_closed.store(true, std::memory_order_release);
    const bool workerStopped = StopLogWorker();
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (workerStopped && g_log_file) {
        std::fclose(g_log_file);
        g_log_file = nullptr;
    }
    return workerStopped;
}
