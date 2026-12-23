#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include "../../src/ini_config_io.h"

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shellapi.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace {

constexpr int kClientW = 560;
constexpr int kClientH = 410;
constexpr int kNavW    = 138;
constexpr int kFooterH = 46;
constexpr int kBodyH   = kClientH - kFooterH; // 364

constexpr COLORREF kColNavBg      = RGB(243, 243, 243);
constexpr COLORREF kColNavHover   = RGB(234, 234, 234);
constexpr COLORREF kColNavActive  = RGB(228, 232, 238);
constexpr COLORREF kColNavAccent  = RGB(0,   103, 192);
constexpr COLORREF kColPaneBg     = RGB(255, 255, 255);
constexpr COLORREF kColBorder     = RGB(218, 218, 218);
constexpr COLORREF kColTextMain   = RGB(30,  30,  30);
constexpr COLORREF kColTextMuted  = RGB(102, 102, 102);
constexpr COLORREF kColTextOk     = RGB(16,  124, 16);
constexpr COLORREF kColTextWarn   = RGB(180, 90,  0);
constexpr COLORREF kColTextErr    = RGB(196, 43,  28);

struct UiStrings {
    const wchar_t* fontFace;
    const wchar_t* winTitle;
    const wchar_t* navItems[4];
    const wchar_t* pageTitles[4];

    // Page 0: Presets
    const wchar_t* presetNames[4];
    const wchar_t* presetDescs[4];
    const wchar_t* statusPresetPrefix;
    const wchar_t* statusCustom;
    const wchar_t* dirReady;
    const wchar_t* dirNoHid;
    const wchar_t* dirNoGame;

    // Page 1: Audio
    const wchar_t* audioSyncChk;
    const wchar_t* audioSyncDesc;
    const wchar_t* audioFollowChk;
    const wchar_t* audioFollowDesc;
    const wchar_t* audioBufLbl;
    const wchar_t* audioBufItems[3];
    const wchar_t* audioBufDesc;

    // Page 2: Graphics
    const wchar_t* gfxVfxBlurLbl;
    const wchar_t* gfxVfxBlurItems[3];
    const wchar_t* gfxBossLbl;
    const wchar_t* gfxJudgeLbl;
    const wchar_t* gfxScaleItems[3];
    const wchar_t* gfxVideoLbl;
    const wchar_t* gfxVideoItems[4];
    const wchar_t* gfxBlurChk;
    const wchar_t* gfxNote;

    // Page 3: Advanced
    const wchar_t* advEnabledChk;
    const wchar_t* advMouseChk;
    const wchar_t* advLeakChk;
    const wchar_t* advVideoVfxChk;
    const wchar_t* advLogChk;
    const wchar_t* advOpenDirBtn;
    const wchar_t* advNote;

    // Footer & dialogs
    const wchar_t* btnReset;
    const wchar_t* btnOpenLog;
    const wchar_t* btnSave;
    const wchar_t* btnClose;
    const wchar_t* msgUnsaved;
    const wchar_t* msgSaved;
    const wchar_t* msgSaveFailed;
    const wchar_t* msgSaveFailedTitle;
    const wchar_t* msgSaveFailedBody;
    const wchar_t* msgClosePromptTitle;
    const wchar_t* msgClosePromptBody;
};

#ifdef CONFIG_LANG_EN
constexpr wchar_t kWindowClassName[] = L"InFalsusPerfConfigEnWnd";
constexpr UiStrings kStr = {
    L"Segoe UI",
    L"In Falsus Patch Config",
    {L"Presets", L"Audio", L"Graphics", L"Advanced"},
    {L"Presets", L"Audio", L"Graphics", L"Advanced & Diagnostics"},

    {L"Default", L"Frequent Headset Switching", L"Integrated GPU / Laptop", L"Mac (CrossOver / Wine)"},
    {
        L"Fixes mouse stutter, thread/memory leaks, and audio UI desync. Keeps vanilla visuals.",
        L"Automatically switches game audio when Windows default playback device changes.",
        L"Lowers Boss VFX and cutscene RenderTexture resolution to reduce GPU load.",
        L"Reduces translation GPU load and increases audio buffer stability."
    },
    L"Current mode: ",
    L"Current mode: Custom",
    L"Folder status: Game directory detected (hid.dll ready)",
    L"Folder status: GameAssembly.dll found, but hid.dll is missing",
    L"Note: Place this tool in the In Falsus game folder next to infalsus.exe",

    L"Sync Settings UI with actual audio output",
    L"Fixes Settings showing Headphones while audio plays on Speakers; restores reconnected devices.",
    L"Follow system default playback device automatically",
    L"WASAPI only. ASIO is untouched; yields if you manually select a non-default device in-game.",
    L"Audio buffer:",
    {L"Default (256 x 3)", L"Stable (512 x 4)", L"Maximum (1024 x 4)"},
    L"Increase only if you hear audio crackles, dropouts, or drift under Wine/CrossOver.",

    L"BG & judgement blur:",
    {L"Native (Default)", L"Collapse blur passes", L"Collapse + Half-rate"},
    L"Boss VFX resolution:",
    L"Judgement RT scale:",
    {L"100% (Native)", L"75%", L"50%"},
    L"Cutscene max height:",
    {L"Match screen (Default)", L"1080p", L"720p", L"540p"},
    L"Use built-in downsampled blur",
    L"All graphics options default to native quality. Lower only if Boss stages or Wine/CrossOver drop frames. Cutscenes are never skipped.",

    L"Enable patch (uncheck for vanilla A/B testing)",
    L"Fix high-polling mouse & BongoCat stutter",
    L"Fix long-session thread & RenderTexture leaks",
    L"Fix 2K cutscene stalls & Boss shader keyword thrashing",
    L"Write diagnostic log (infalsus_perf_fix.log)",
    L"Open Folder",
    L"Keep these core fixes enabled for normal play. High sample-rate (>192 kHz) ASIO support is always active when the patch is enabled.",

    L"Reset",
    L"Open Log",
    L"Save",
    L"Close",
    L"Unsaved changes",
    L"Saved. Restart game to apply.",
    L"Save failed",
    L"Save Failed",
    L"Unable to write infalsus_perf_fix.ini.\nCheck folder permissions or run as administrator.",
    L"Save Changes",
    L"You have unsaved changes. Save before closing?"
};
#else
constexpr wchar_t kWindowClassName[] = L"InFalsusPerfConfigZhWnd";
constexpr UiStrings kStr = {
    L"Microsoft YaHei UI",
    L"补丁设置 - In Falsus",
    {L"推荐方案", L"音频", L"画面", L"高级与排错"},
    {L"推荐方案", L"音频", L"画面", L"高级与排错"},

    {L"默认", L"经常切换耳机 / 音箱", L"核显 / 轻薄本", L"Mac (CrossOver / Wine)"},
    {
        L"修复鼠标掉帧、内存/线程泄漏与音频不同步，画质保持原样。",
        L"在默认基础上，切换系统默认播放设备时自动跟换游戏声音。",
        L"降低魔王曲特效与过场视频分辨率，减轻显卡负担。",
        L"减轻转译渲染负担，并加大音频防爆音缓冲。"
    },
    L"当前配置：",
    L"当前配置：自定义",
    L"目录状态：已检测到游戏目录（hid.dll 就绪）",
    L"目录状态：已找到游戏，但缺少 hid.dll",
    L"提示：请将本工具放到游戏根目录（与 infalsus.exe 同级）",

    L"修复音频设置显示与实际播放不同步",
    L"解决“设置显示耳机但扬声器出声、须先切扬声器再切耳机”，耳机重连后自动恢复。",
    L"切换系统默认播放设备时自动切换声音",
    L"仅对 WASAPI 生效；不影响 ASIO 声卡，在游戏内手动指定其他设备时自动让步。",
    L"音频缓冲：",
    {L"默认 (256 × 3)", L"较稳 (512 × 4)", L"最高稳定 (1024 × 4)"},
    L"仅在出现音频爆音、断续或转译环境音画漂移时调高。",

    L"背景与判定线模糊：",
    {L"原画（默认）", L"折叠多层模糊（减负）", L"折叠 + 隔帧（转译/高刷）"},
    L"魔王曲特效分辨率：",
    L"判定线特效分辨率：",
    {L"100%（原画）", L"75%", L"50%"},
    L"过场动画最高分辨率：",
    {L"跟随屏幕（默认）", L"1080p", L"720p", L"540p"},
    L"全屏模糊改用内置降采样模式",
    L"以上选项默认全部保持原画，仅在魔王曲或转译环境掉帧时按需下调。不会跳过任何过场动画。",

    L"启用补丁（关闭后等同原版游戏，便于对比排查）",
    L"修复高回报率鼠标与 BongoCat 移动掉帧",
    L"修复连打多局越玩越卡与显存泄漏",
    L"修复 2K 过场动画与魔王曲材质重复切换",
    L"记录运行日志（infalsus_perf_fix.log）",
    L"打开所在目录",
    L"平时建议保持以上基础修复全部开启。高采样率 ASIO（>192 kHz）兼容在启用补丁时始终生效。",

    L"恢复默认",
    L"打开日志",
    L"保存",
    L"关闭",
    L"有未保存的更改",
    L"已保存，重启游戏后生效",
    L"保存失败",
    L"保存失败",
    L"无法写入 infalsus_perf_fix.ini。\n请确认当前目录可写，或右键以管理员身份运行。",
    L"保存更改",
    L"你修改了设置但尚未保存，是否保存后再关闭？"
};
#endif

enum ControlId : int {
    // Page 0: Presets
    IDC_RADIO_PRESET_0 = 101,
    IDC_RADIO_PRESET_1,
    IDC_RADIO_PRESET_2,
    IDC_RADIO_PRESET_3,
    IDC_LBL_PRESET_MODE,
    IDC_LBL_DIR_STATUS,

    // Page 1: Audio
    IDC_CHK_AUDIO_SYNC = 201,
    IDC_CHK_AUDIO_FOLLOW,
    IDC_CMB_AUDIO_BUF,

    // Page 2: Graphics
    IDC_CMB_VFX_BLUR = 301,
    IDC_CMB_BOSS_SCALE,
    IDC_CMB_JUDGE_SCALE,
    IDC_CMB_VIDEO_MAX_H,
    IDC_CHK_BLUR_DOWN,

    // Page 3: Advanced
    IDC_CHK_ENABLED = 401,
    IDC_CHK_MOUSE,
    IDC_CHK_LEAKS,
    IDC_CHK_VIDEO_VFX,
    IDC_CHK_LOG,
    IDC_BTN_OPEN_DIR,

    // Footer
    IDC_BTN_RESET = 501,
    IDC_BTN_OPEN_LOG,
    IDC_LBL_FOOTER_STATUS,
    IDC_BTN_SAVE,
    IDC_BTN_CLOSE,

    // Decorative muted static range
    IDC_MUTED_STATIC_BASE = 700,
};

struct CtrlPlacement {
    HWND hwnd = nullptr;
    int page = -1; // -1 = always visible (footer), 0..3 = specific tab
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    bool isMuted = false;
    bool isFooter = false;
    bool isTitleFont = false;
    bool isDescFont = false;
};

struct AppState {
    HWND hwnd = nullptr;
    UINT dpi = 96;

    HFONT fNormal = nullptr;
    HFONT fBold = nullptr;
    HFONT fHeading = nullptr;
    HFONT fDesc = nullptr;

    HBRUSH brWhite = nullptr;
    HBRUSH brNav = nullptr;

    std::wstring exeDir;
    std::wstring iniPath;
    std::wstring logPath;
    bool hasGameAssembly = false;
    bool hasHidDll = false;

    mousefix::GuiConfigValues cfg{};
    int activePage = 0;
    int hoverNav = -1;
    bool trackingMouse = false;
    bool dirty = false;
    bool savedOk = false;
    bool saveError = false;
    bool updatingUi = false;

    std::vector<CtrlPlacement> controls;

    // Direct control handles
    HWND hRadioPreset[4]{};
    HWND hLblPresetMode = nullptr;
    HWND hLblDirStatus = nullptr;

    HWND hChkAudioSync = nullptr;
    HWND hChkAudioFollow = nullptr;
    HWND hCmbAudioBuf = nullptr;

    HWND hCmbVfxBlur = nullptr;
    HWND hCmbBossScale = nullptr;
    HWND hCmbJudgeScale = nullptr;
    HWND hCmbVideoMaxH = nullptr;
    HWND hChkBlurDown = nullptr;

    HWND hChkEnabled = nullptr;
    HWND hChkMouse = nullptr;
    HWND hChkLeaks = nullptr;
    HWND hChkVideoVfx = nullptr;
    HWND hChkLog = nullptr;
    HWND hBtnOpenDir = nullptr;

    HWND hBtnReset = nullptr;
    HWND hBtnOpenLog = nullptr;
    HWND hLblFooterStatus = nullptr;
    HWND hBtnSave = nullptr;
    HWND hBtnClose = nullptr;
};

AppState g_app;

int S(int v) {
    return MulDiv(v, static_cast<int>(g_app.dpi), 96);
}

bool FileExistsW(const std::wstring& path) {
    DWORD attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

std::wstring GetExeDirectory() {
    wchar_t buf[MAX_PATH * 4]{};
    DWORD len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    if (len == 0) return L".";
    std::wstring s(buf, len);
    size_t slash = s.find_last_of(L"\\/");
    return (slash == std::wstring::npos) ? L"." : s.substr(0, slash);
}

bool ReadFileUtf8(const std::wstring& path, std::string& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 0 || sz.QuadPart > 4 * 1024 * 1024) {
        CloseHandle(h);
        return false;
    }
    out.resize(static_cast<size_t>(sz.QuadPart));
    DWORD total = 0;
    while (total < static_cast<DWORD>(out.size())) {
        DWORD chunk = 0;
        if (!ReadFile(h, out.data() + total, static_cast<DWORD>(out.size()) - total, &chunk, nullptr) || chunk == 0) {
            break;
        }
        total += chunk;
    }
    out.resize(total);
    CloseHandle(h);
    return true;
}

bool WriteFileUtf8Atomic(const std::wstring& path, const std::string& content) {
    std::wstring tmpPath = path + L".tmp";
    HANDLE h = CreateFileW(tmpPath.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    bool ok = true;
    while (written < static_cast<DWORD>(content.size())) {
        DWORD chunk = 0;
        if (!WriteFile(h, content.data() + written, static_cast<DWORD>(content.size()) - written, &chunk, nullptr)) {
            ok = false;
            break;
        }
        written += chunk;
    }
    FlushFileBuffers(h);
    CloseHandle(h);
    if (!ok) {
        DeleteFileW(tmpPath.c_str());
        return false;
    }
    if (!MoveFileExW(tmpPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmpPath.c_str());
        return false;
    }
    return true;
}

UINT QueryWindowDpi(HWND hwnd) {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
        auto fn = reinterpret_cast<GetDpiForWindowFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "GetDpiForWindow")));
        if (fn) {
            UINT d = fn(hwnd);
            if (d >= 72 && d <= 480) return d;
        }
    }
    HDC dc = GetDC(hwnd);
    UINT d = dc ? static_cast<UINT>(GetDeviceCaps(dc, LOGPIXELSX)) : 96;
    if (dc) ReleaseDC(hwnd, dc);
    return (d >= 72 && d <= 480) ? d : 96;
}

void DestroyGdiResources() {
    auto killFont = [](HFONT& f) {
        if (f) { DeleteObject(f); f = nullptr; }
    };
    killFont(g_app.fNormal);
    killFont(g_app.fBold);
    killFont(g_app.fHeading);
    killFont(g_app.fDesc);
    if (g_app.brWhite) { DeleteObject(g_app.brWhite); g_app.brWhite = nullptr; }
    if (g_app.brNav)   { DeleteObject(g_app.brNav);   g_app.brNav = nullptr; }
}

HFONT MakeFont(int ptTenths, int weight) {
    LOGFONTW lf{};
    lf.lfHeight = -MulDiv(ptTenths, static_cast<int>(g_app.dpi), 720);
    lf.lfWeight = weight;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = CLEARTYPE_QUALITY;
    lf.lfPitchAndFamily = VARIABLE_PITCH | FF_SWISS;
    wcscpy_s(lf.lfFaceName, kStr.fontFace);
    return CreateFontIndirectW(&lf);
}

void RecreateFonts() {
    auto killFont = [](HFONT& f) {
        if (f) { DeleteObject(f); f = nullptr; }
    };
    killFont(g_app.fNormal);
    killFont(g_app.fBold);
    killFont(g_app.fHeading);
    killFont(g_app.fDesc);

    g_app.fNormal  = MakeFont(90,  FW_NORMAL);
    g_app.fBold    = MakeFont(90,  FW_SEMIBOLD);
    g_app.fHeading = MakeFont(115, FW_SEMIBOLD);
    g_app.fDesc    = MakeFont(85,  FW_NORMAL);
}

void ApplyFontsAndLayout() {
    for (const auto& c : g_app.controls) {
        if (!c.hwnd) continue;
        HFONT f = c.isTitleFont ? g_app.fHeading : (c.isDescFont ? g_app.fDesc : g_app.fNormal);
        SendMessageW(c.hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(f), TRUE);
        MoveWindow(c.hwnd, S(c.x), S(c.y), S(c.w), S(c.h), TRUE);
    }
}

HWND AddCtrl(int page, const wchar_t* cls, const wchar_t* text, DWORD style,
             int x, int y, int w, int h, int id,
             bool isMuted = false, bool isFooter = false, bool isDescFont = false) {
    HWND ctl = CreateWindowExW(
        0, cls, text, WS_CHILD | style,
        S(x), S(y), S(w), S(h),
        g_app.hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandleW(nullptr), nullptr);
    CtrlPlacement cp{};
    cp.hwnd = ctl;
    cp.page = page;
    cp.x = x;
    cp.y = y;
    cp.w = w;
    cp.h = h;
    cp.isMuted = isMuted;
    cp.isFooter = isFooter;
    cp.isDescFont = isDescFont;
    g_app.controls.push_back(cp);
    return ctl;
}

RECT GetNavItemRect(int idx) {
    RECT r{0, S(12 + idx * 34), S(kNavW), S(12 + (idx + 1) * 34)};
    return r;
}

int HitTestNav(int x, int y) {
    if (x < 0 || x >= S(kNavW) || y < 0 || y >= S(kBodyH)) return -1;
    POINT pt{x, y};
    for (int i = 0; i < 4; ++i) {
        RECT r = GetNavItemRect(i);
        if (PtInRect(&r, pt)) return i;
    }
    return -1;
}

void UpdateFooterStatus() {
    if (!g_app.hLblFooterStatus) return;
    if (g_app.saveError) {
        SetWindowTextW(g_app.hLblFooterStatus, kStr.msgSaveFailed);
    } else if (g_app.savedOk) {
        SetWindowTextW(g_app.hLblFooterStatus, kStr.msgSaved);
    } else if (g_app.dirty) {
        SetWindowTextW(g_app.hLblFooterStatus, kStr.msgUnsaved);
    } else {
        SetWindowTextW(g_app.hLblFooterStatus, L"");
    }
    InvalidateRect(g_app.hLblFooterStatus, nullptr, TRUE);
}

void MarkDirty() {
    g_app.dirty = true;
    g_app.savedOk = false;
    g_app.saveError = false;
    UpdateFooterStatus();
}

void SyncUiFromConfig() {
    g_app.updatingUi = true;
    const auto& c = g_app.cfg;

    // Page 0: Presets
    int matched = mousefix::MatchGuiPreset(c);
    for (int i = 0; i < 4; ++i) {
        SendMessageW(g_app.hRadioPreset[i], BM_SETCHECK, (matched == i) ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    if (matched >= 0 && matched < 4) {
        std::wstring s = std::wstring(kStr.statusPresetPrefix) + kStr.presetNames[matched];
        SetWindowTextW(g_app.hLblPresetMode, s.c_str());
    } else {
        SetWindowTextW(g_app.hLblPresetMode, kStr.statusCustom);
    }

    // Page 1: Audio
    SendMessageW(g_app.hChkAudioSync, BM_SETCHECK, c.fix_fmod_audio_device_sync ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_app.hChkAudioFollow, BM_SETCHECK, c.fmod_auto_follow_default_device ? BST_CHECKED : BST_UNCHECKED, 0);
    int dspIdx = 0;
    if (c.fmod_dsp_buffer_length >= 1024) dspIdx = 2;
    else if (c.fmod_dsp_buffer_length > 0) dspIdx = 1;
    SendMessageW(g_app.hCmbAudioBuf, CB_SETCURSEL, dspIdx, 0);

    // Page 2: Graphics
    SendMessageW(g_app.hCmbVfxBlur, CB_SETCURSEL, mousefix::ClampVfxBlurMode(c.vfx_blur_mode), 0);
    auto scaleToIdx = [](int sc) {
        if (sc <= 62) return 2;
        if (sc <= 87) return 1;
        return 0;
    };
    SendMessageW(g_app.hCmbBossScale, CB_SETCURSEL, scaleToIdx(c.boss_vfx_rt_scale), 0);
    SendMessageW(g_app.hCmbJudgeScale, CB_SETCURSEL, scaleToIdx(c.judgement_vfx_rt_scale), 0);

    int vidIdx = 0;
    if (c.video_rt_max_height > 0 && c.video_rt_max_height <= 600) vidIdx = 3;
    else if (c.video_rt_max_height > 600 && c.video_rt_max_height <= 900) vidIdx = 2;
    else if (c.video_rt_max_height > 900) vidIdx = 1;
    SendMessageW(g_app.hCmbVideoMaxH, CB_SETCURSEL, vidIdx, 0);
    SendMessageW(g_app.hChkBlurDown, BM_SETCHECK, c.reduce_post_process_blur ? BST_CHECKED : BST_UNCHECKED, 0);

    // Page 3: Advanced
    SendMessageW(g_app.hChkEnabled, BM_SETCHECK, c.enabled ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_app.hChkMouse, BM_SETCHECK, c.IsMouseLayersEnabled() ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_app.hChkLeaks, BM_SETCHECK, c.IsLeakLayersEnabled() ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_app.hChkVideoVfx, BM_SETCHECK, c.IsVideoLosslessEnabled() ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_app.hChkLog, BM_SETCHECK, c.log_enabled ? BST_CHECKED : BST_UNCHECKED, 0);

    g_app.updatingUi = false;
}

void ReadConfigFromControls() {
    auto checked = [](HWND h) {
        return SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED;
    };
    auto& c = g_app.cfg;

    // Audio
    c.fix_fmod_audio_device_sync = checked(g_app.hChkAudioSync);
    c.fmod_auto_follow_default_device = checked(g_app.hChkAudioFollow);
    int dspIdx = static_cast<int>(SendMessageW(g_app.hCmbAudioBuf, CB_GETCURSEL, 0, 0));
    if (dspIdx == 1) { c.fmod_dsp_buffer_length = 512; c.fmod_dsp_num_buffers = 4; }
    else if (dspIdx == 2) { c.fmod_dsp_buffer_length = 1024; c.fmod_dsp_num_buffers = 4; }
    else { c.fmod_dsp_buffer_length = 0; c.fmod_dsp_num_buffers = 0; }

    // Graphics
    c.vfx_blur_mode = mousefix::ClampVfxBlurMode(
        static_cast<int>(SendMessageW(g_app.hCmbVfxBlur, CB_GETCURSEL, 0, 0)));
    auto idxToScale = [](int idx) {
        if (idx == 2) return 50;
        if (idx == 1) return 75;
        return 100;
    };
    c.boss_vfx_rt_scale = idxToScale(static_cast<int>(SendMessageW(g_app.hCmbBossScale, CB_GETCURSEL, 0, 0)));
    c.judgement_vfx_rt_scale = idxToScale(static_cast<int>(SendMessageW(g_app.hCmbJudgeScale, CB_GETCURSEL, 0, 0)));
    int vidIdx = static_cast<int>(SendMessageW(g_app.hCmbVideoMaxH, CB_GETCURSEL, 0, 0));
    if (vidIdx == 1) c.video_rt_max_height = 1080;
    else if (vidIdx == 2) c.video_rt_max_height = 720;
    else if (vidIdx == 3) c.video_rt_max_height = 540;
    else c.video_rt_max_height = 0;
    c.reduce_post_process_blur = checked(g_app.hChkBlurDown);

    // Advanced
    c.enabled = checked(g_app.hChkEnabled);
    c.SetMouseLayersEnabled(checked(g_app.hChkMouse));
    c.SetLeakLayersEnabled(checked(g_app.hChkLeaks));
    c.SetVideoLosslessEnabled(checked(g_app.hChkVideoVfx));
    c.log_enabled = checked(g_app.hChkLog);
}

void SwitchPage(int page) {
    if (page < 0 || page > 3) return;
    g_app.activePage = page;
    for (const auto& cp : g_app.controls) {
        if (cp.page < 0) continue;
        ShowWindow(cp.hwnd, (cp.page == page) ? SW_SHOW : SW_HIDE);
    }
    InvalidateRect(g_app.hwnd, nullptr, TRUE);
}

bool SaveConfig() {
    std::string existing;
    ReadFileUtf8(g_app.iniPath, existing);
    std::string updated = mousefix::UpdateGuiConfigIni(existing, g_app.cfg);
    if (!WriteFileUtf8Atomic(g_app.iniPath, updated)) {
        g_app.saveError = true;
        g_app.savedOk = false;
        UpdateFooterStatus();
        MessageBoxW(g_app.hwnd, kStr.msgSaveFailedBody, kStr.msgSaveFailedTitle, MB_OK | MB_ICONERROR);
        return false;
    }
    g_app.dirty = false;
    g_app.savedOk = true;
    g_app.saveError = false;
    UpdateFooterStatus();
    return true;
}

void CreateAllControls() {
    int mutedId = IDC_MUTED_STATIC_BASE;
    const int rx = kNavW + 20;      // 158
    const int rw = kClientW - rx - 18; // 384

    // ---- Page 0: Presets ----
    for (int i = 0; i < 4; ++i) {
        int y = 58 + i * 58;
        g_app.hRadioPreset[i] = AddCtrl(
            0, L"BUTTON", kStr.presetNames[i], BS_RADIOBUTTON | WS_TABSTOP,
            rx, y, rw, 20, IDC_RADIO_PRESET_0 + i);
        AddCtrl(0, L"STATIC", kStr.presetDescs[i], SS_LEFT | SS_NOPREFIX,
                rx + 18, y + 21, rw - 18, 30, mutedId++, true, false, true);
    }
    g_app.hLblPresetMode = AddCtrl(
        0, L"STATIC", L"", SS_LEFT | SS_NOPREFIX,
        rx, 304, rw, 18, IDC_LBL_PRESET_MODE, true, false, true);

    const wchar_t* dirMsg = (g_app.hasGameAssembly && g_app.hasHidDll)
                                ? kStr.dirReady
                                : (g_app.hasGameAssembly ? kStr.dirNoHid : kStr.dirNoGame);
    g_app.hLblDirStatus = AddCtrl(
        0, L"STATIC", dirMsg, SS_LEFT | SS_NOPREFIX,
        rx, 326, rw, 18, IDC_LBL_DIR_STATUS, false, false, true);

    // ---- Page 1: Audio ----
    g_app.hChkAudioSync = AddCtrl(
        1, L"BUTTON", kStr.audioSyncChk, BS_AUTOCHECKBOX | WS_TABSTOP,
        rx, 60, rw, 20, IDC_CHK_AUDIO_SYNC);
    AddCtrl(1, L"STATIC", kStr.audioSyncDesc, SS_LEFT | SS_NOPREFIX,
            rx + 18, 82, rw - 18, 34, mutedId++, true, false, true);

    g_app.hChkAudioFollow = AddCtrl(
        1, L"BUTTON", kStr.audioFollowChk, BS_AUTOCHECKBOX | WS_TABSTOP,
        rx, 128, rw, 20, IDC_CHK_AUDIO_FOLLOW);
    AddCtrl(1, L"STATIC", kStr.audioFollowDesc, SS_LEFT | SS_NOPREFIX,
            rx + 18, 150, rw - 18, 34, mutedId++, true, false, true);

    AddCtrl(1, L"STATIC", kStr.audioBufLbl, SS_LEFT | SS_NOPREFIX | SS_CENTERIMAGE,
            rx, 202, 128, 22, mutedId++, false, false, false);
    g_app.hCmbAudioBuf = AddCtrl(
        1, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP,
        rx + 132, 200, rw - 132, 140, IDC_CMB_AUDIO_BUF);
    for (int i = 0; i < 3; ++i) {
        SendMessageW(g_app.hCmbAudioBuf, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(kStr.audioBufItems[i]));
    }
    AddCtrl(1, L"STATIC", kStr.audioBufDesc, SS_LEFT | SS_NOPREFIX,
            rx, 232, rw, 34, mutedId++, true, false, true);

    // ---- Page 2: Graphics ----
    const int lblW = 166;
    const int cmbX = rx + lblW + 6;
    const int cmbW = rw - lblW - 6;

    AddCtrl(2, L"STATIC", kStr.gfxVfxBlurLbl, SS_LEFT | SS_NOPREFIX | SS_CENTERIMAGE,
            rx, 60, lblW, 22, mutedId++, false, false, false);
    g_app.hCmbVfxBlur = AddCtrl(
        2, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP,
        cmbX, 58, cmbW, 140, IDC_CMB_VFX_BLUR);
    for (int i = 0; i < 3; ++i) {
        SendMessageW(g_app.hCmbVfxBlur, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(kStr.gfxVfxBlurItems[i]));
    }

    AddCtrl(2, L"STATIC", kStr.gfxBossLbl, SS_LEFT | SS_NOPREFIX | SS_CENTERIMAGE,
            rx, 96, lblW, 22, mutedId++, false, false, false);
    g_app.hCmbBossScale = AddCtrl(
        2, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP,
        cmbX, 94, cmbW, 140, IDC_CMB_BOSS_SCALE);

    AddCtrl(2, L"STATIC", kStr.gfxJudgeLbl, SS_LEFT | SS_NOPREFIX | SS_CENTERIMAGE,
            rx, 132, lblW, 22, mutedId++, false, false, false);
    g_app.hCmbJudgeScale = AddCtrl(
        2, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP,
        cmbX, 130, cmbW, 140, IDC_CMB_JUDGE_SCALE);

    for (int i = 0; i < 3; ++i) {
        SendMessageW(g_app.hCmbBossScale, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(kStr.gfxScaleItems[i]));
        SendMessageW(g_app.hCmbJudgeScale, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(kStr.gfxScaleItems[i]));
    }

    AddCtrl(2, L"STATIC", kStr.gfxVideoLbl, SS_LEFT | SS_NOPREFIX | SS_CENTERIMAGE,
            rx, 168, lblW, 22, mutedId++, false, false, false);
    g_app.hCmbVideoMaxH = AddCtrl(
        2, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP,
        cmbX, 166, cmbW, 160, IDC_CMB_VIDEO_MAX_H);
    for (int i = 0; i < 4; ++i) {
        SendMessageW(g_app.hCmbVideoMaxH, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(kStr.gfxVideoItems[i]));
    }

    g_app.hChkBlurDown = AddCtrl(
        2, L"BUTTON", kStr.gfxBlurChk, BS_AUTOCHECKBOX | WS_TABSTOP,
        rx, 210, rw, 20, IDC_CHK_BLUR_DOWN);
    AddCtrl(2, L"STATIC", kStr.gfxNote, SS_LEFT | SS_NOPREFIX,
            rx, 244, rw, 48, mutedId++, true, false, true);

    // ---- Page 3: Advanced ----
    g_app.hChkEnabled = AddCtrl(
        3, L"BUTTON", kStr.advEnabledChk, BS_AUTOCHECKBOX | WS_TABSTOP,
        rx, 60, rw, 20, IDC_CHK_ENABLED);
    g_app.hChkMouse = AddCtrl(
        3, L"BUTTON", kStr.advMouseChk, BS_AUTOCHECKBOX | WS_TABSTOP,
        rx, 94, rw, 20, IDC_CHK_MOUSE);
    g_app.hChkLeaks = AddCtrl(
        3, L"BUTTON", kStr.advLeakChk, BS_AUTOCHECKBOX | WS_TABSTOP,
        rx, 128, rw, 20, IDC_CHK_LEAKS);
    g_app.hChkVideoVfx = AddCtrl(
        3, L"BUTTON", kStr.advVideoVfxChk, BS_AUTOCHECKBOX | WS_TABSTOP,
        rx, 162, rw, 20, IDC_CHK_VIDEO_VFX);
    g_app.hChkLog = AddCtrl(
        3, L"BUTTON", kStr.advLogChk, BS_AUTOCHECKBOX | WS_TABSTOP,
        rx, 196, rw, 20, IDC_CHK_LOG);
    g_app.hBtnOpenDir = AddCtrl(
        3, L"BUTTON", kStr.advOpenDirBtn, BS_PUSHBUTTON | WS_TABSTOP,
        rx, 238, 120, 26, IDC_BTN_OPEN_DIR);
    AddCtrl(3, L"STATIC", kStr.advNote, SS_LEFT | SS_NOPREFIX,
            rx, 278, rw, 44, mutedId++, true, false, true);

    // ---- Footer (always visible) ----
    int fy = kBodyH + 10;
    g_app.hBtnReset = AddCtrl(
        -1, L"BUTTON", kStr.btnReset, BS_PUSHBUTTON | WS_TABSTOP | WS_VISIBLE,
        14, fy, 82, 26, IDC_BTN_RESET, false, true);
    g_app.hBtnOpenLog = AddCtrl(
        -1, L"BUTTON", kStr.btnOpenLog, BS_PUSHBUTTON | WS_TABSTOP | WS_VISIBLE,
        104, fy, 82, 26, IDC_BTN_OPEN_LOG, false, true);
    g_app.hLblFooterStatus = AddCtrl(
        -1, L"STATIC", L"", SS_RIGHT | SS_NOPREFIX | SS_CENTERIMAGE | WS_VISIBLE,
        192, fy + 2, 180, 22, IDC_LBL_FOOTER_STATUS, true, true, true);
    g_app.hBtnSave = AddCtrl(
        -1, L"BUTTON", kStr.btnSave, BS_DEFPUSHBUTTON | WS_TABSTOP | WS_VISIBLE,
        380, fy, 80, 26, IDC_BTN_SAVE, false, true);
    g_app.hBtnClose = AddCtrl(
        -1, L"BUTTON", kStr.btnClose, BS_PUSHBUTTON | WS_TABSTOP | WS_VISIBLE,
        468, fy, 78, 26, IDC_BTN_CLOSE, false, true);
}

void PaintChrome(HDC hdc, int w, int h) {
    // 1. Left navigation rail
    RECT rcNav{0, 0, S(kNavW), S(kBodyH)};
    FillRect(hdc, &rcNav, g_app.brNav);

    // 2. Right content pane
    RECT rcPane{S(kNavW), 0, w, S(kBodyH)};
    FillRect(hdc, &rcPane, g_app.brWhite);

    // 3. Bottom footer
    RECT rcFooter{0, S(kBodyH), w, h};
    FillRect(hdc, &rcFooter, g_app.brNav);

    // 4. Clean 1px dividers
    HBRUSH brDiv = CreateSolidBrush(kColBorder);
    RECT rcVert{S(kNavW), 0, S(kNavW) + 1, S(kBodyH)};
    RECT rcHorz{0, S(kBodyH), w, S(kBodyH) + 1};
    RECT rcHeadLine{S(kNavW + 20), S(44), S(kClientW - 18), S(44) + 1};
    FillRect(hdc, &rcVert, brDiv);
    FillRect(hdc, &rcHorz, brDiv);
    FillRect(hdc, &rcHeadLine, brDiv);
    if (g_app.activePage == 0) {
        RECT rcPresetDiv{S(kNavW + 20), S(294), S(kClientW - 18), S(294) + 1};
        FillRect(hdc, &rcPresetDiv, brDiv);
    }
    DeleteObject(brDiv);

    // 5. Navigation items
    SetBkMode(hdc, TRANSPARENT);
    for (int i = 0; i < 4; ++i) {
        RECT itemRc = GetNavItemRect(i);
        const bool active = (i == g_app.activePage);
        const bool hovered = (i == g_app.hoverNav && !active);
        if (active) {
            HBRUSH brAct = CreateSolidBrush(kColNavActive);
            FillRect(hdc, &itemRc, brAct);
            DeleteObject(brAct);

            HBRUSH brBar = CreateSolidBrush(kColNavAccent);
            RECT barRc{0, itemRc.top + S(6), std::max(3, S(3)), itemRc.bottom - S(6)};
            FillRect(hdc, &barRc, brBar);
            DeleteObject(brBar);
        } else if (hovered) {
            HBRUSH brHov = CreateSolidBrush(kColNavHover);
            FillRect(hdc, &itemRc, brHov);
            DeleteObject(brHov);
        }

        HGDIOBJ oldF = SelectObject(hdc, active ? g_app.fBold : g_app.fNormal);
        SetTextColor(hdc, kColTextMain);
        RECT txtRc = itemRc;
        txtRc.left += S(16);
        DrawTextW(hdc, kStr.navItems[i], -1, &txtRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(hdc, oldF);
    }

    // 6. Active page heading
    {
        HGDIOBJ oldF = SelectObject(hdc, g_app.fHeading);
        SetTextColor(hdc, kColTextMain);
        RECT rcH{S(kNavW + 20), S(14), S(kClientW - 18), S(38)};
        DrawTextW(hdc, kStr.pageTitles[g_app.activePage], -1, &rcH,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(hdc, oldF);
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            g_app.hwnd = hwnd;
            g_app.dpi = QueryWindowDpi(hwnd);
            g_app.brWhite = CreateSolidBrush(kColPaneBg);
            g_app.brNav = CreateSolidBrush(kColNavBg);
            RecreateFonts();

            std::string existing;
            if (ReadFileUtf8(g_app.iniPath, existing)) {
                g_app.cfg = mousefix::ParseGuiConfigIni(existing);
            } else {
                g_app.cfg = mousefix::MakeGuiPreset(mousefix::GuiPreset::DefaultLossless);
            }

            CreateAllControls();
            ApplyFontsAndLayout();
            SyncUiFromConfig();
            SwitchPage(0);
            return 0;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT cr{};
            GetClientRect(hwnd, &cr);
            PaintChrome(hdc, cr.right - cr.left, cr.bottom - cr.top);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            HWND ctl = reinterpret_cast<HWND>(lp);
            int id = GetDlgCtrlID(ctl);

            // Identify footer vs right pane controls
            bool isFooter = (id == IDC_BTN_RESET || id == IDC_BTN_OPEN_LOG ||
                             id == IDC_LBL_FOOTER_STATUS || id == IDC_BTN_SAVE || id == IDC_BTN_CLOSE);
            SetBkMode(hdc, TRANSPARENT);
            if (isFooter) {
                if (id == IDC_LBL_FOOTER_STATUS) {
                    SetTextColor(hdc, g_app.saveError ? kColTextErr
                                      : (g_app.savedOk ? kColTextOk
                                         : (g_app.dirty ? kColTextWarn : kColTextMuted)));
                } else {
                    SetTextColor(hdc, kColTextMain);
                }
                return reinterpret_cast<INT_PTR>(g_app.brNav);
            }

            if (id == IDC_LBL_DIR_STATUS) {
                bool ok = g_app.hasGameAssembly && g_app.hasHidDll;
                SetTextColor(hdc, ok ? kColTextOk : kColTextWarn);
            } else if (id >= IDC_MUTED_STATIC_BASE || id == IDC_LBL_PRESET_MODE) {
                SetTextColor(hdc, kColTextMuted);
            } else {
                SetTextColor(hdc, kColTextMain);
            }
            return reinterpret_cast<INT_PTR>(g_app.brWhite);
        }

        case WM_MOUSEMOVE: {
            if (!g_app.trackingMouse) {
                TRACKMOUSEEVENT tme{};
                tme.cbSize = sizeof(tme);
                tme.dwFlags = TME_LEAVE;
                tme.hwndTrack = hwnd;
                TrackMouseEvent(&tme);
                g_app.trackingMouse = true;
            }
            int nav = HitTestNav(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
            if (nav != g_app.hoverNav) {
                g_app.hoverNav = nav;
                RECT rcNav{0, 0, S(kNavW), S(kBodyH)};
                InvalidateRect(hwnd, &rcNav, FALSE);
            }
            return 0;
        }

        case WM_MOUSELEAVE:
            g_app.trackingMouse = false;
            if (g_app.hoverNav != -1) {
                g_app.hoverNav = -1;
                RECT rcNav{0, 0, S(kNavW), S(kBodyH)};
                InvalidateRect(hwnd, &rcNav, FALSE);
            }
            return 0;

        case WM_LBUTTONDOWN: {
            int nav = HitTestNav(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
            if (nav >= 0 && nav != g_app.activePage) {
                SwitchPage(nav);
            }
            return 0;
        }

        case WM_COMMAND: {
            if (g_app.updatingUi) return 0;
            int id = LOWORD(wp);
            int code = HIWORD(wp);

            if (id >= IDC_RADIO_PRESET_0 && id <= IDC_RADIO_PRESET_3 && code == BN_CLICKED) {
                int idx = id - IDC_RADIO_PRESET_0;
                g_app.cfg = mousefix::MakeGuiPreset(static_cast<mousefix::GuiPreset>(idx));
                SyncUiFromConfig();
                MarkDirty();
                return 0;
            }

            if (id == IDC_BTN_RESET && code == BN_CLICKED) {
                g_app.cfg = mousefix::MakeGuiPreset(mousefix::GuiPreset::DefaultLossless);
                SyncUiFromConfig();
                MarkDirty();
                return 0;
            }

            if (id == IDC_BTN_OPEN_LOG && code == BN_CLICKED) {
                if (FileExistsW(g_app.logPath)) {
                    ShellExecuteW(hwnd, L"open", g_app.logPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                } else {
                    ShellExecuteW(hwnd, L"open", g_app.exeDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                }
                return 0;
            }

            if (id == IDC_BTN_OPEN_DIR && code == BN_CLICKED) {
                ShellExecuteW(hwnd, L"open", g_app.exeDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                return 0;
            }

            if (id == IDC_BTN_SAVE && code == BN_CLICKED) {
                SaveConfig();
                return 0;
            }

            if (id == IDC_BTN_CLOSE && code == BN_CLICKED) {
                SendMessageW(hwnd, WM_CLOSE, 0, 0);
                return 0;
            }

            bool isSettingChange =
                (code == BN_CLICKED && (id == IDC_CHK_AUDIO_SYNC || id == IDC_CHK_AUDIO_FOLLOW ||
                                        id == IDC_CHK_BLUR_DOWN || id == IDC_CHK_ENABLED ||
                                        id == IDC_CHK_MOUSE || id == IDC_CHK_LEAKS ||
                                        id == IDC_CHK_VIDEO_VFX || id == IDC_CHK_LOG)) ||
                (code == CBN_SELCHANGE && (id == IDC_CMB_AUDIO_BUF || id == IDC_CMB_VFX_BLUR ||
                                           id == IDC_CMB_BOSS_SCALE || id == IDC_CMB_JUDGE_SCALE ||
                                           id == IDC_CMB_VIDEO_MAX_H));
            if (isSettingChange) {
                ReadConfigFromControls();
                SyncUiFromConfig(); // Refresh preset radio match state
                MarkDirty();
                return 0;
            }
            return 0;
        }

        case WM_DPICHANGED: {
            UINT newDpi = HIWORD(wp);
            if (newDpi >= 72 && newDpi <= 480) {
                g_app.dpi = newDpi;
                RecreateFonts();
                const RECT* suggested = reinterpret_cast<const RECT*>(lp);
                if (suggested) {
                    SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                                 suggested->right - suggested->left,
                                 suggested->bottom - suggested->top,
                                 SWP_NOZORDER | SWP_NOACTIVATE);
                }
                ApplyFontsAndLayout();
                InvalidateRect(hwnd, nullptr, TRUE);
            }
            return 0;
        }

        case WM_CLOSE: {
            if (g_app.dirty) {
                int ans = MessageBoxW(hwnd, kStr.msgClosePromptBody, kStr.msgClosePromptTitle,
                                      MB_YESNOCANCEL | MB_ICONQUESTION);
                if (ans == IDCANCEL) return 0;
                if (ans == IDYES && !SaveConfig()) return 0;
            }
            DestroyWindow(hwnd);
            return 0;
        }

        case WM_DESTROY:
            DestroyGdiResources();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void EnableDpiAwareness() {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        using SetDpiCtxFn = BOOL(WINAPI*)(HANDLE);
        auto fn = reinterpret_cast<SetDpiCtxFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "SetProcessDpiAwarenessContext")));
        if (fn) {
            fn(reinterpret_cast<HANDLE>(-4)); // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
            return;
        }
    }
    SetProcessDPIAware();
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow) {
    EnableDpiAwareness();

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    g_app.exeDir = GetExeDirectory();
    g_app.iniPath = g_app.exeDir + L"\\infalsus_perf_fix.ini";
    g_app.logPath = g_app.exeDir + L"\\infalsus_perf_fix.log";
    g_app.hasGameAssembly = FileExistsW(g_app.exeDir + L"\\GameAssembly.dll");
    g_app.hasHidDll = FileExistsW(g_app.exeDir + L"\\hid.dll");

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kWindowClassName;
    if (!RegisterClassExW(&wc)) return 1;

    HDC dc = GetDC(nullptr);
    g_app.dpi = dc ? static_cast<UINT>(GetDeviceCaps(dc, LOGPIXELSX)) : 96;
    if (dc) ReleaseDC(nullptr, dc);
    if (g_app.dpi < 72 || g_app.dpi > 480) g_app.dpi = 96;

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT wr{0, 0, S(kClientW), S(kClientH)};
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    int winW = wr.right - wr.left;
    int winH = wr.bottom - wr.top;

    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int posX = work.left + ((work.right - work.left) - winW) / 2;
    int posY = work.top + ((work.bottom - work.top) - winH) / 2;

    HWND hwnd = CreateWindowExW(
        0, kWindowClassName, kStr.winTitle, style,
        posX, posY, winW, winH,
        nullptr, nullptr, hInst, nullptr);
    if (!hwnd) return 1;

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN) {
            if (msg.wParam == VK_ESCAPE) {
                SendMessageW(hwnd, WM_CLOSE, 0, 0);
                continue;
            }
            if ((msg.wParam == 'S' || msg.wParam == 's') && (GetKeyState(VK_CONTROL) & 0x8000)) {
                SaveConfig();
                continue;
            }
        }
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return static_cast<int>(msg.wParam);
}
