#pragma once

#include "boss_vfx_opt.h"
#include "render_vfx_opt.h"
#include "video_opt.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace mousefix {

struct GuiConfigValues {
    bool enabled = true;
    // Core lossless groups
    bool fix_physics_raycast = true;
    bool fix_cursor_spam = true;
    bool cache_display_metrics = true;
    bool coalesce_menu_mouse = true;
    bool batch_gameplay_visuals = true;
    bool fix_audio_thread_leak = true;
    bool fix_rt_leak = true;
    bool optimize_video_player = true;
    bool video_rt_cap_to_screen = true;
    bool fix_boss_vfx_keyword_thrash = true;
    // v1.6.0 core lossless hardening
    bool fix_fmod_spin_thread = true;
    bool skip_idle_postprocess = true;
    // Audio device sync & auto-follow
    bool fix_fmod_audio_device_sync = true;
    bool fmod_auto_follow_default_device = false;
    // Optional graphics / audio buffer tuning
    int vfx_blur_mode = 0; // 0=Native (default), 1=Collapse 16->3, 2=Collapse+Half-Rate
    int video_rt_max_height = 0;
    bool reduce_post_process_blur = false;
    int boss_vfx_rt_scale = 100;
    int judgement_vfx_rt_scale = 100;
    int fmod_dsp_buffer_length = 0;
    int fmod_dsp_num_buffers = 0;
    // Diagnostics
    bool log_enabled = true;

    bool IsMouseLayersEnabled() const {
        return fix_physics_raycast || fix_cursor_spam || cache_display_metrics ||
               coalesce_menu_mouse || batch_gameplay_visuals;
    }

    void SetMouseLayersEnabled(bool on) {
        fix_physics_raycast = on;
        fix_cursor_spam = on;
        cache_display_metrics = on;
        coalesce_menu_mouse = on;
        batch_gameplay_visuals = on;
    }

    bool IsLeakLayersEnabled() const {
        return fix_audio_thread_leak || fix_rt_leak || fix_fmod_spin_thread;
    }

    void SetLeakLayersEnabled(bool on) {
        fix_audio_thread_leak = on;
        fix_rt_leak = on;
        fix_fmod_spin_thread = on;
    }

    bool IsVideoLosslessEnabled() const {
        return optimize_video_player || video_rt_cap_to_screen || fix_boss_vfx_keyword_thrash ||
               skip_idle_postprocess;
    }

    void SetVideoLosslessEnabled(bool on) {
        optimize_video_player = on;
        video_rt_cap_to_screen = on;
        fix_boss_vfx_keyword_thrash = on;
        skip_idle_postprocess = on;
    }
};

enum class GuiPreset {
    DefaultLossless = 0,
    FrequentHeadsetSwitch,
    LowSpecGpu,
    MacCrossOverWine,
};

inline GuiConfigValues MakeGuiPreset(GuiPreset preset) {
    GuiConfigValues v{};
    switch (preset) {
        case GuiPreset::DefaultLossless:
            break;
        case GuiPreset::FrequentHeadsetSwitch:
            v.fix_fmod_audio_device_sync = true;
            v.fmod_auto_follow_default_device = true;
            break;
        case GuiPreset::LowSpecGpu:
            v.vfx_blur_mode = 1;
            v.boss_vfx_rt_scale = 75;
            v.judgement_vfx_rt_scale = 75;
            v.video_rt_max_height = 720;
            v.reduce_post_process_blur = true;
            break;
        case GuiPreset::MacCrossOverWine:
            v.vfx_blur_mode = 2;
            v.fmod_dsp_buffer_length = 512;
            v.fmod_dsp_num_buffers = 4;
            v.boss_vfx_rt_scale = 75;
            v.video_rt_max_height = 720;
            break;
    }
    return v;
}

inline int MatchGuiPreset(const GuiConfigValues& cfg) {
    for (int i = 0; i < 4; ++i) {
        const GuiConfigValues p = MakeGuiPreset(static_cast<GuiPreset>(i));
        if (cfg.enabled == p.enabled &&
            cfg.IsMouseLayersEnabled() == p.IsMouseLayersEnabled() &&
            cfg.IsLeakLayersEnabled() == p.IsLeakLayersEnabled() &&
            cfg.IsVideoLosslessEnabled() == p.IsVideoLosslessEnabled() &&
            cfg.fix_fmod_audio_device_sync == p.fix_fmod_audio_device_sync &&
            cfg.fmod_auto_follow_default_device == p.fmod_auto_follow_default_device &&
            cfg.vfx_blur_mode == p.vfx_blur_mode &&
            cfg.video_rt_max_height == p.video_rt_max_height &&
            cfg.reduce_post_process_blur == p.reduce_post_process_blur &&
            cfg.boss_vfx_rt_scale == p.boss_vfx_rt_scale &&
            cfg.judgement_vfx_rt_scale == p.judgement_vfx_rt_scale &&
            cfg.fmod_dsp_buffer_length == p.fmod_dsp_buffer_length &&
            cfg.fmod_dsp_num_buffers == p.fmod_dsp_num_buffers) {
            return i;
        }
    }
    return -1;
}

namespace detail {

inline std::string TrimIni(const std::string& s) {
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

inline std::string IntToString(int value) {
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "%d", value);
    return std::string(buf);
}

inline bool ParseIniBool(const std::string& v, bool fallback) {
    if (v == "1" || v == "true" || v == "TRUE" || v == "True" || v == "yes" || v == "on") return true;
    if (v == "0" || v == "false" || v == "FALSE" || v == "False" || v == "no" || v == "off") return false;
    return fallback;
}

inline int ParseIniInt(const std::string& v, int fallback) {
    if (v.empty()) return fallback;
    char* end = nullptr;
    long val = std::strtol(v.c_str(), &end, 0);
    if (end == v.c_str()) return fallback;
    return static_cast<int>(val);
}

inline std::vector<std::string> SplitLines(const std::string& content) {
    std::vector<std::string> lines;
    size_t pos = 0;
    while (pos <= content.size()) {
        size_t nl = content.find('\n', pos);
        if (nl == std::string::npos) {
            if (pos < content.size()) {
                std::string tail = content.substr(pos);
                if (!tail.empty() && tail.back() == '\r') tail.pop_back();
                lines.push_back(std::move(tail));
            }
            break;
        }
        std::string line = content.substr(pos, nl - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(std::move(line));
        pos = nl + 1;
    }
    return lines;
}

} // namespace detail

inline GuiConfigValues ParseGuiConfigIni(const std::string& content) {
    GuiConfigValues cfg{};
    const auto lines = detail::SplitLines(content);
    std::string section;
    for (size_t i = 0; i < lines.size(); ++i) {
        std::string line = lines[i];
        if (i == 0 && line.size() >= 3 &&
            static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB &&
            static_cast<unsigned char>(line[2]) == 0xBF) {
            line.erase(0, 3);
        }
        size_t semi = line.find(';');
        if (semi != std::string::npos) line.erase(semi);
        size_t hash = line.find('#');
        if (hash != std::string::npos) line.erase(hash);
        line = detail::TrimIni(line);
        if (line.empty()) continue;

        if (line.front() == '[' && line.back() == ']') {
            section = detail::TrimIni(line.substr(1, line.size() - 2));
            continue;
        }
        if (!section.empty() && section != "General") continue;

        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = detail::TrimIni(line.substr(0, eq));
        std::string val = detail::TrimIni(line.substr(eq + 1));

        if (key == "enabled") cfg.enabled = detail::ParseIniBool(val, true);
        else if (key == "fix_physics_raycast") cfg.fix_physics_raycast = detail::ParseIniBool(val, true);
        else if (key == "fix_cursor_spam") cfg.fix_cursor_spam = detail::ParseIniBool(val, true);
        else if (key == "cache_display_metrics") cfg.cache_display_metrics = detail::ParseIniBool(val, true);
        else if (key == "coalesce_menu_mouse") cfg.coalesce_menu_mouse = detail::ParseIniBool(val, true);
        else if (key == "batch_gameplay_visuals") cfg.batch_gameplay_visuals = detail::ParseIniBool(val, true);
        else if (key == "fix_audio_thread_leak") cfg.fix_audio_thread_leak = detail::ParseIniBool(val, true);
        else if (key == "fix_rt_leak") cfg.fix_rt_leak = detail::ParseIniBool(val, true);
        else if (key == "optimize_video_player") cfg.optimize_video_player = detail::ParseIniBool(val, true);
        else if (key == "video_rt_cap_to_screen") cfg.video_rt_cap_to_screen = detail::ParseIniBool(val, true);
        else if (key == "fix_boss_vfx_keyword_thrash") cfg.fix_boss_vfx_keyword_thrash = detail::ParseIniBool(val, true);
        else if (key == "fix_fmod_audio_device_sync") cfg.fix_fmod_audio_device_sync = detail::ParseIniBool(val, true);
        else if (key == "fmod_auto_follow_default_device") cfg.fmod_auto_follow_default_device = detail::ParseIniBool(val, false);
        else if (key == "fix_fmod_spin_thread") cfg.fix_fmod_spin_thread = detail::ParseIniBool(val, true);
        else if (key == "vfx_blur_mode") cfg.vfx_blur_mode = ClampVfxBlurMode(detail::ParseIniInt(val, 0));
        else if (key == "skip_idle_postprocess") cfg.skip_idle_postprocess = detail::ParseIniBool(val, true);
        else if (key == "video_rt_max_height") cfg.video_rt_max_height = ClampVideoMaxHeight(detail::ParseIniInt(val, 0));
        else if (key == "reduce_post_process_blur") cfg.reduce_post_process_blur = detail::ParseIniBool(val, false);
        else if (key == "boss_vfx_rt_scale") cfg.boss_vfx_rt_scale = ClampBossVfxRtScale(detail::ParseIniInt(val, 100));
        else if (key == "judgement_vfx_rt_scale") cfg.judgement_vfx_rt_scale = ClampBossVfxRtScale(detail::ParseIniInt(val, 100));
        else if (key == "fmod_dsp_buffer_length") cfg.fmod_dsp_buffer_length = ClampFmodDspBufferLength(detail::ParseIniInt(val, 0));
        else if (key == "fmod_dsp_num_buffers") cfg.fmod_dsp_num_buffers = ClampFmodDspNumBuffers(detail::ParseIniInt(val, 0));
        else if (key == "log_enabled") cfg.log_enabled = detail::ParseIniBool(val, true);
    }
    return cfg;
}

inline std::vector<std::pair<std::string, std::string>> SerializeGuiConfigKeyValues(const GuiConfigValues& cfg) {
    auto bstr = [](bool b) -> std::string { return b ? "1" : "0"; };
    return {
        {"enabled", bstr(cfg.enabled)},
        {"fix_physics_raycast", bstr(cfg.fix_physics_raycast)},
        {"fix_cursor_spam", bstr(cfg.fix_cursor_spam)},
        {"cache_display_metrics", bstr(cfg.cache_display_metrics)},
        {"coalesce_menu_mouse", bstr(cfg.coalesce_menu_mouse)},
        {"batch_gameplay_visuals", bstr(cfg.batch_gameplay_visuals)},
        {"fix_audio_thread_leak", bstr(cfg.fix_audio_thread_leak)},
        {"optimize_video_player", bstr(cfg.optimize_video_player)},
        {"video_rt_cap_to_screen", bstr(cfg.video_rt_cap_to_screen)},
        {"video_rt_max_height", detail::IntToString(ClampVideoMaxHeight(cfg.video_rt_max_height))},
        {"reduce_post_process_blur", bstr(cfg.reduce_post_process_blur)},
        {"fix_rt_leak", bstr(cfg.fix_rt_leak)},
        {"fmod_dsp_buffer_length", detail::IntToString(ClampFmodDspBufferLength(cfg.fmod_dsp_buffer_length))},
        {"fmod_dsp_num_buffers", detail::IntToString(ClampFmodDspNumBuffers(cfg.fmod_dsp_num_buffers))},
        {"fix_boss_vfx_keyword_thrash", bstr(cfg.fix_boss_vfx_keyword_thrash)},
        {"boss_vfx_rt_scale", detail::IntToString(ClampBossVfxRtScale(cfg.boss_vfx_rt_scale))},
        {"judgement_vfx_rt_scale", detail::IntToString(ClampBossVfxRtScale(cfg.judgement_vfx_rt_scale))},
        {"fix_fmod_audio_device_sync", bstr(cfg.fix_fmod_audio_device_sync)},
        {"fmod_auto_follow_default_device", bstr(cfg.fmod_auto_follow_default_device)},
        {"fix_fmod_spin_thread", bstr(cfg.fix_fmod_spin_thread)},
        {"vfx_blur_mode", detail::IntToString(ClampVfxBlurMode(cfg.vfx_blur_mode))},
        {"skip_idle_postprocess", bstr(cfg.skip_idle_postprocess)},
        {"log_enabled", bstr(cfg.log_enabled)},
    };
}

// Updates an existing infalsus_perf_fix.ini in-place, preserving all comments, formatting, and
// advanced keys. If existingContent is empty, creates a clean commented INI file.
inline std::string UpdateGuiConfigIni(const std::string& existingContent, const GuiConfigValues& cfg) {
    const auto kvList = SerializeGuiConfigKeyValues(cfg);
    if (existingContent.empty()) {
        std::string out;
        out.reserve(512);
        out += "; In Falsus Performance Patch v1.6.0 Configuration\r\n";
        out += "[General]\r\n";
        for (const auto& kv : kvList) {
            out += kv.first;
            out += '=';
            out += kv.second;
            out += "\r\n";
        }
        return out;
    }

    std::vector<bool> written(kvList.size(), false);
    const bool useCrlf = existingContent.find("\r\n") != std::string::npos;
    const std::string nl = useCrlf ? "\r\n" : "\n";

    std::vector<std::string> lines = detail::SplitLines(existingContent);
    std::string section;
    size_t generalEndIdx = lines.size();
    bool sawGeneral = false;
    bool inGeneral = true;

    for (size_t i = 0; i < lines.size(); ++i) {
        std::string stripped = lines[i];
        if (i == 0 && stripped.size() >= 3 &&
            static_cast<unsigned char>(stripped[0]) == 0xEF &&
            static_cast<unsigned char>(stripped[1]) == 0xBB &&
            static_cast<unsigned char>(stripped[2]) == 0xBF) {
            stripped.erase(0, 3);
        }
        size_t semi = stripped.find(';');
        if (semi != std::string::npos) stripped.erase(semi);
        size_t hash = stripped.find('#');
        if (hash != std::string::npos) stripped.erase(hash);
        stripped = detail::TrimIni(stripped);
        if (stripped.empty()) continue;

        if (stripped.front() == '[' && stripped.back() == ']') {
            if (inGeneral && sawGeneral) {
                generalEndIdx = i;
            }
            section = detail::TrimIni(stripped.substr(1, stripped.size() - 2));
            inGeneral = (section == "General");
            if (inGeneral) sawGeneral = true;
            continue;
        }

        if (!inGeneral) continue;

        size_t eq = stripped.find('=');
        if (eq == std::string::npos) continue;
        std::string key = detail::TrimIni(stripped.substr(0, eq));
        for (size_t k = 0; k < kvList.size(); ++k) {
            if (kvList[k].first == key) {
                lines[i] = key + "=" + kvList[k].second;
                written[k] = true;
                break;
            }
        }
    }

    std::vector<std::string> missing;
    for (size_t k = 0; k < kvList.size(); ++k) {
        if (!written[k]) {
            missing.push_back(kvList[k].first + "=" + kvList[k].second);
        }
    }

    if (!missing.empty()) {
        if (!sawGeneral) {
            if (!lines.empty() && !lines.back().empty()) lines.push_back("");
            lines.push_back("[General]");
            generalEndIdx = lines.size();
        }
        lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(generalEndIdx),
                     missing.begin(),
                     missing.end());
    }

    std::string out;
    out.reserve(existingContent.size() + 256);
    for (size_t i = 0; i < lines.size(); ++i) {
        out += lines[i];
        out += nl;
    }
    return out;
}

} // namespace mousefix
