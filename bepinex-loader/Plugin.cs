using System;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using BepInEx;
using BepInEx.Configuration;
using BepInEx.Logging;
using BepInEx.Unity.IL2CPP;

namespace InFalsusPerfPatch.BepInEx;

[BepInPlugin(PluginGuid, PluginName, PluginVersion)]
public sealed class Plugin : BasePlugin
{
    public const string PluginGuid = "com.nanagokyuu.infalsusperfpatch";
    public const string PluginName = "In Falsus Performance Patch";
    public const string PluginVersion = "1.6.0";

    private const uint NativeApiVersion = 6;
    private const int InitStarted = 0;
    private const int InitAlreadyActive = 1;

    private const int LogLevelInfo = 0;
    private const int LogLevelWarn = 1;
    private const int LogLevelError = 2;

    [StructLayout(LayoutKind.Sequential)]
    private struct PerfFixExternalConfig
    {
        public uint StructSize;
        public uint ApiVersion;
        public int Enabled;
        public int FixPhysicsRaycast;
        public int FixCursorSpam;
        public int CacheDisplayMetrics;
        public int DisplayCacheRefreshMs;
        public int CoalesceMenuMouse;
        public int BatchGameplayVisuals;
        public int FixAudioThreadLeak;
        public int BepInExInitTimeoutSec;
        public int BepInExPostWindowGraceMs;
        public int LogEnabled;
        public int LogStatsIntervalSec;
        public int LogHitchMs;
        public int WriteFileLog;
        public IntPtr LogDirUtf16;
        public IntPtr LogCallback;
        // API v2 (v1.3.0): Layers 7, 8, 9
        public int OptimizeVideoPlayer;
        public int VideoRtCapToScreen;
        public int VideoRtMaxHeight;
        public int ReducePostProcessBlur;
        public int FixRtLeak;
        public int FmodDspBufferLength;
        public int FmodDspNumBuffers;
        public int ReservedV2Pad;
        // API v3 (v1.4.0): Layers 10 & 11 Boss VFX optimization
        public int FixBossVfxKeywordThrash;
        public int BossVfxRtScale;
        public int JudgementVfxRtScale;
        public int ReservedV3Pad;
        // API v4 (v1.5.0): Layer 12 FMOD WASAPI audio device sync & auto-follow
        public int FixFmodAudioDeviceSync;
        public int FmodAutoFollowDefaultDevice;
        public int ReservedV4Pad0;
        public int ReservedV4Pad1;
        // API v5 (v1.6.0): Layers 13, 14, 15
        public int FixFmodSpinThread;
        public int VfxBlurMode;
        public int SkipIdlePostProcess;
        public int ReservedV5Pad;
        // API v6 (this PR): playback experiments & diagnostic controls
        public int DisableTitleFrameSkipping;
        public int DisableRevealFrameSkipping;
        public int DisableBgaIntroFrameSkipping;
        public int DisableDiveRecordsFrameSkipping;
        public int ExcludeLoggingFromTiming;
        public int NoisyLogging;
        public int ReservedV6Pad0;
        public int ReservedV6Pad1;
    }

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate void NativeLogCallback(int level, IntPtr utf8Message);

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate int NativeInitExFn(ref PerfFixExternalConfig cfg);

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate int NativeUpdateRuntimeConfigFn(ref PerfFixExternalConfig cfg);

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate int NativeShutdownExFn();

    // Pinned in static fields so CoreCLR GC never collects the native callback thunk
    private static ManualLogSource? s_log;
    private static NativeLogCallback? s_logCallback;
    private static IntPtr s_nativeLib = IntPtr.Zero;
    private static NativeUpdateRuntimeConfigFn? s_updateConfig;
    private static NativeShutdownExFn? s_shutdownEx;
    private static bool s_coreActive;

    private ConfigEntry<bool> _enabled = null!;
    private ConfigEntry<bool> _fixPhysicsRaycast = null!;
    private ConfigEntry<bool> _fixCursorSpam = null!;
    private ConfigEntry<bool> _cacheDisplayMetrics = null!;
    private ConfigEntry<int> _displayCacheRefreshMs = null!;
    private ConfigEntry<bool> _coalesceMenuMouse = null!;
    private ConfigEntry<bool> _batchGameplayVisuals = null!;
    private ConfigEntry<bool> _fixAudioThreadLeak = null!;
    private ConfigEntry<bool> _optimizeVideoPlayer = null!;
    private bool _disableTitleFrameSkippingAtStartup;
    private bool _disableRevealFrameSkippingAtStartup;
    private bool _disableBgaIntroFrameSkippingAtStartup;
    private bool _disableDiveRecordsFrameSkippingAtStartup;
    private ConfigEntry<bool> _videoRtCapToScreen = null!;
    private ConfigEntry<int> _videoRtMaxHeight = null!;
    private ConfigEntry<bool> _reducePostProcessBlur = null!;
    private ConfigEntry<bool> _fixRtLeak = null!;
    private ConfigEntry<int> _fmodDspBufferLength = null!;
    private ConfigEntry<int> _fmodDspNumBuffers = null!;
    private ConfigEntry<bool> _fixFmodAudioDeviceSync = null!;
    private ConfigEntry<bool> _fmodAutoFollowDefaultDevice = null!;
    private ConfigEntry<bool> _fixFmodSpinThread = null!;
    private ConfigEntry<int> _vfxBlurMode = null!;
    private ConfigEntry<bool> _skipIdlePostProcess = null!;
    private ConfigEntry<bool> _fixBossVfxKeywordThrash = null!;
    private ConfigEntry<int> _bossVfxRtScale = null!;
    private ConfigEntry<int> _judgementVfxRtScale = null!;
    private ConfigEntry<int> _bepInExInitTimeoutSec = null!;
    private ConfigEntry<int> _bepInExPostWindowGraceMs = null!;
    private ConfigEntry<bool> _logEnabled = null!;
    private ConfigEntry<int> _logStatsIntervalSec = null!;
    private ConfigEntry<int> _logHitchMs = null!;
    private ConfigEntry<bool> _excludeLoggingFromTiming = null!;
    private ConfigEntry<bool> _noisyLogging = null!;
    private ConfigEntry<bool> _writeStandaloneLogFile = null!;

    public override void Load()
    {
        s_log = Log;
        BindConfiguration();
        Log.LogInfo($"Video experiments (API {NativeApiVersion}): DisableTitleFrameSkipping={_disableTitleFrameSkippingAtStartup}, " +
                    $"DisableRevealFrameSkipping={_disableRevealFrameSkippingAtStartup}, DisableBgaIntroFrameSkipping={_disableBgaIntroFrameSkippingAtStartup}, " +
                    $"DisableDiveRecordsFrameSkipping={_disableDiveRecordsFrameSkippingAtStartup}, " +
                    $"OptimizeVideoPlayer={_optimizeVideoPlayer.Value} (requested, not playback confirmation).");
        Log.LogInfo($"Diagnostics (API {NativeApiVersion}): NoisyLogging={_noisyLogging.Value}, ExcludeLoggingFromTiming={_excludeLoggingFromTiming.Value}.");

        if (!_enabled.Value)
        {
            Log.LogInfo("Disabled via config (General.Enabled = false). Native core was not loaded.");
            return;
        }

        string pluginDir = Path.GetDirectoryName(Assembly.GetExecutingAssembly().Location)
                           ?? Paths.PluginPath;
        string nativeDllPath = Path.Combine(pluginDir, "InFalsusPerfPatch.dll");

        if (!File.Exists(nativeDllPath))
        {
            Log.LogError($"Native core DLL not found at: {nativeDllPath}");
            Log.LogError("Please reinstall InFalsusPerfPatch (both InFalsusPerfPatch.BepInEx.dll and InFalsusPerfPatch.dll are required).");
            return;
        }

        try
        {
            s_nativeLib = NativeLibrary.Load(nativeDllPath);
        }
        catch (Exception ex)
        {
            Log.LogError($"Failed to load native core '{nativeDllPath}': {ex}");
            return;
        }

        if (!TryResolveExport<NativeInitExFn>(s_nativeLib, "PerfFix_InitializeEx", out var initEx) ||
            !TryResolveExport<NativeUpdateRuntimeConfigFn>(s_nativeLib, "PerfFix_UpdateRuntimeConfig", out s_updateConfig) ||
            !TryResolveExport<NativeShutdownExFn>(s_nativeLib, "PerfFix_ShutdownEx", out s_shutdownEx))
        {
            Log.LogError("InFalsusPerfPatch.dll is missing required C-ABI exports (version mismatch?).");
            if (s_nativeLib != IntPtr.Zero)
            {
                NativeLibrary.Free(s_nativeLib);
                s_nativeLib = IntPtr.Zero;
            }
            return;
        }

        s_logCallback = OnNativeLog;
        IntPtr callbackPtr = Marshal.GetFunctionPointerForDelegate(s_logCallback);
        IntPtr logDirPtr = IntPtr.Zero;

        try
        {
            if (_writeStandaloneLogFile.Value)
            {
                logDirPtr = Marshal.StringToHGlobalUni(Paths.BepInExRootPath);
            }

            PerfFixExternalConfig cfg = BuildNativeConfig(logDirPtr, callbackPtr);
            int rc = initEx!(ref cfg);

            if (rc == InitStarted)
            {
                s_coreActive = true;
                Config.SettingChanged += OnConfigSettingChanged;
                Log.LogInfo($"Loaded native C++ performance core v{PluginVersion} (pure native MinHook hot path, 0 managed overhead).");
            }
            else if (rc == InitAlreadyActive)
            {
                Log.LogWarning("InFalsusPerfPatch native core is already active in this process (for example via root hid.dll). Skipping duplicate initialization.");
            }
            else
            {
                Log.LogError($"PerfFix_InitializeEx failed with status code {rc} (struct_size={cfg.StructSize}, api_version={cfg.ApiVersion}).");
            }
        }
        finally
        {
            if (logDirPtr != IntPtr.Zero)
            {
                Marshal.FreeHGlobal(logDirPtr);
            }
        }
    }

    public override bool Unload()
    {
        Config.SettingChanged -= OnConfigSettingChanged;
        if (s_coreActive)
        {
            int shutdownResult = 0;
            try
            {
                shutdownResult = s_shutdownEx?.Invoke() ?? 1;
            }
            catch (Exception ex)
            {
                Log.LogWarning($"Exception during native core shutdown: {ex.Message}");
                shutdownResult = 1;
            }
            if (shutdownResult != 0)
            {
                // The native side could not prove that every worker/init thread
                // stopped.  Keep the delegate and DLL rooted rather than letting
                // a late native callback jump into unloaded managed code.
                Log.LogWarning("Native core shutdown did not complete cleanly; keeping the native DLL and callback rooted.");
                return false;
            }
            s_coreActive = false;
        }
        s_logCallback = null;
        s_log = null;
        s_updateConfig = null;
        s_shutdownEx = null;
        if (s_nativeLib != IntPtr.Zero)
        {
            NativeLibrary.Free(s_nativeLib);
            s_nativeLib = IntPtr.Zero;
        }
        return base.Unload();
    }

    private void BindConfiguration()
    {
        _enabled = Config.Bind(
            "General",
            "Enabled",
            true,
            "Master switch. Disable to bypass all optimization layers (for A/B testing). Live-toggleable once loaded.");

        _fixPhysicsRaycast = Config.Bind(
            "General",
            "FixPhysicsRaycast",
            true,
            "打歌时跳过无用的 3D 物理射线检测，菜单中每帧最多同步一次。Skip unused Physics.SyncTransforms, RaycastNonAlloc & Camera.ScreenPointToRay during gameplay; cap menu SyncTransforms to 1/frame.");

        _fixCursorSpam = Config.Bind(
            "General",
            "FixCursorSpam",
            true,
            "修复打歌时每帧重复锁定/隐藏光标导致的掉帧（含 BongoCat 场景）。Fix inverted cursor visibility check spamming OS cursor APIs every frame.");

        _cacheDisplayMetrics = Config.Bind(
            "General",
            "CacheDisplayMetrics",
            true,
            "缓存显示器与窗口尺寸查询，减少高回报率鼠标回调开销。Cache Display/Screen dimensions and platform during high-frequency input callbacks.");

        _displayCacheRefreshMs = Config.Bind(
            "General",
            "DisplayCacheRefreshMs",
            500,
            new ConfigDescription(
                "Minimum interval (ms) between Display dimension cache refreshes (still refreshes immediately on window resize).",
                new AcceptableValueRange<int>(50, 10000)));

        _coalesceMenuMouse = Config.Bind(
            "General",
            "CoalesceMenuMouse",
            true,
            "仅在菜单界面合并同帧冗余鼠标移动包。Coalesce redundant MousePosition events within a frame in menus only.");

        _batchGameplayVisuals = Config.Bind(
            "General",
            "BatchGameplayVisuals",
            true,
            "合并打歌时单帧内重复刷写的光标视觉与材质属性。Deduplicate per-packet cursor Transform & Material writes within a frame during gameplay.");

        _fixAudioThreadLeak = Config.Bind(
            "General",
            "FixAudioThreadLeak",
            true,
            "修复退局或重开时泄漏 1000 Hz 音频时钟线程导致越打越卡。Fix GameScene.OnDestroy() leaking 1000 Hz audio clock threads and FMOD handles.");

        _optimizeVideoPlayer = Config.Bind(
            "VideoAndVfx",
            "OptimizeVideoPlayer",
            true,
            "视频跳帧策略与画布封顶总开关。Enable video frame policy and RenderTexture capping. Non-startup/non-title videos default to skipOnDrop=true unless opted out below.");

        _disableTitleFrameSkippingAtStartup = Config.Bind(
            "VideoAndVfx",
            "DisableTitleFrameSkipping",
            false,
            "[实验，需重启] 仅对已识别的标题循环关闭跳帧纠偏，可能减慢播放或延迟换路。Experimental: disable skipOnDrop only on the known title loop. Requires OptimizeVideoPlayer and a restart; playback and transitions may slow down.").Value;

        _disableRevealFrameSkippingAtStartup = Config.Bind(
            "VideoAndVfx",
            "DisableRevealFrameSkipping",
            false,
            "[实验，需重启] 剧情转场和 Dive Records 的两段 Song Reveal 循环关闭跳帧，可能慢放。Experimental: disable skipping on Song Reveal and Song Reveal Normal loops. Requires OptimizeVideoPlayer and a restart; playback may slow down.").Value;

        _disableBgaIntroFrameSkippingAtStartup = Config.Bind(
            "VideoAndVfx",
            "DisableBgaIntroFrameSkipping",
            false,
            "[实验，需重启] 仅对剧情转场和 Dive Records 的 *-BGAIntro 片头（如 Zetta、Tactom）关闭跳帧，可能音画错位或延迟进曲。Experimental: disable skipping on all *-BGAIntro clips (e.g. Zetta, Tactom). Requires OptimizeVideoPlayer and a restart; audio drift or late transitions possible.").Value;

        _disableDiveRecordsFrameSkippingAtStartup = Config.Bind(
            "VideoAndVfx",
            "DisableDiveRecordsFrameSkipping",
            false,
            "[实验，需重启] 仅对探潜记录菜单的 Dive Records 循环背景关闭跳帧，可能慢放。Experimental: disable skipping only on the Dive Records menu loop. Requires OptimizeVideoPlayer and a restart; playback may slow down.").Value;

        _videoRtCapToScreen = Config.Bind(
            "VideoAndVfx",
            "VideoRtCapToScreen",
            true,
            "将 2K 过场动画画布封顶到当前屏幕分辨率。Cap oversized 2560x1440 video RenderTextures to current screen resolution.");

        _videoRtMaxHeight = Config.Bind(
            "VideoAndVfx",
            "VideoRtMaxHeight",
            0,
            new ConfigDescription(
                "[可选项 Optional, 默认 0 = 关闭] 魔王曲 2K 背景视频最大高度限制（0=仅限屏幕分辨率；核显/低配/CrossOver 可填 720 或 540，绝不跳过视频）。Hard max height for VideoPlayer RenderTextures (e.g. 720 or 540).",
                new AcceptableValueRange<int>(0, 2160)));

        _reducePostProcessBlur = Config.Bind(
            "VideoAndVfx",
            "ReducePostProcessBlur",
            false,
            "[可选项 Optional, 默认 false] 强制模糊特效改用低分辨率降采样路径以减轻核显负担。Force BlurRendererFeature to use its built-in downsampled blur path instead of full-res HQ blur.");

        _fixBossVfxKeywordThrash = Config.Bind(
            "VideoAndVfx",
            "FixBossVfxKeywordThrash",
            true,
            "[默认开启] 消除魔王曲特效控制器每帧重复关/开材质关键词。Eliminate per-frame Material LocalKeyword OFF->ON thrashing across all 12 Boss controllers.");

        _bossVfxRtScale = Config.Bind(
            "VideoAndVfx",
            "BossVfxRtScalePercent",
            100,
            new ConfigDescription(
                "[可选项 Optional, 默认 100 = 原画] 魔王曲全屏后处理特效分辨率比例（%）。核显/笔记本/CrossOver 魔王曲特效掉帧可调至 75 或 50。Resolution scale (%) for Boss SpecialScene full-screen post-effect RTs.",
                new AcceptableValueRange<int>(50, 100)));

        _judgementVfxRtScale = Config.Bind(
            "VideoAndVfx",
            "JudgementVfxRtScalePercent",
            100,
            new ConfigDescription(
                "[可选项 Optional, 默认 100 = 原画] 判定线/背景棱镜多层模糊特效分辨率比例（%）。低配可调至 75 或 50。Resolution scale (%) for JudgementLineMeshEffect & BackgroundDiamond multi-pass blur RTs.",
                new AcceptableValueRange<int>(50, 100)));

        _fixRtLeak = Config.Bind(
            "Memory",
            "FixRenderTextureLeak",
            true,
            "[默认开启] 修复视频与判定线 RenderTexture 显存泄漏。Destroy leaked native RenderTexture objects released without Object.Destroy().");

        _fmodDspBufferLength = Config.Bind(
            "Audio",
            "FmodDspBufferLength",
            0,
            new ConfigDescription(
                "[可选项 Optional, 默认 0 = 原版 256] FMOD 音频缓冲长度。Mac CrossOver / Wine 出现爆音或音画错位可设为 512。Override FMOD DSP buffer length (e.g. 512 for Wine/CrossOver stability).",
                new AcceptableValueRange<int>(0, 2048)));

        _fmodDspNumBuffers = Config.Bind(
            "Audio",
            "FmodDspNumBuffers",
            0,
            new ConfigDescription(
                "[可选项 Optional, 默认 0 = 原版 3] FMOD 音频缓冲区数量。Mac CrossOver / Wine 出现爆音或错位可设为 4（配合缓冲长度 512）。Override FMOD DSP buffer count (e.g. 4 for Wine/CrossOver stability).",
                new AcceptableValueRange<int>(0, 8)));

        _fixFmodAudioDeviceSync = Config.Bind(
            "Audio",
            "FixFmodAudioDeviceSync",
            true,
            "[默认开启] 修复音频设置显示与实际播放设备不同步（消除“显示耳机却从扬声器出声、必须先切回扬声器再切耳机”），并在断连重连后自动恢复（仅 WASAPI，不影响 ASIO）。Fix WASAPI Settings UI / actual output desync & reconnect recovery.");

        _fmodAutoFollowDefaultDevice = Config.Bind(
            "Audio",
            "FmodAutoFollowDefaultDevice",
            false,
            "[可选项 Optional, 默认 false] 开启后，系统切换耳机/扬声器时游戏自动跟随切换默认播放设备（仅 WASAPI，不影响 ASIO，手动选非默认设备时自动让步）。Auto-follow Windows default WASAPI playback device.");

        _fixFmodSpinThread = Config.Bind(
            "Audio",
            "FixFmodSpinThread",
            true,
            "[默认开启] 修复 FMOD-UpdateThread 120 Hz 无休眠死循环单核 100% 空转（零音频延迟影响）。Eliminate FMOD-UpdateThread 120 Hz busy-spin pinning 1 CPU core at 100%.");

        _vfxBlurMode = Config.Bind(
            "VideoAndVfx",
            "VfxBlurMode",
            0,
            new ConfigDescription(
                "[可选项 Optional, 默认 0 = 原画] 背景菱形/判定线 16-Pass 模糊链减负模式：0=原画，1=折叠模糊(16->3 Pass)，2=折叠+隔帧更新(音符轨道仍满帧)。0=Native, 1=Collapse 16->3 passes, 2=Collapse+Half-Rate.",
                new AcceptableValueRange<int>(0, 2)));

        _skipIdlePostProcess = Config.Bind(
            "VideoAndVfx",
            "SkipIdlePostProcess",
            true,
            "[默认开启] 跳过强度为 0 的空闲 URP 后处理 Feature 入队（暂停模糊/魔王曲激活时立刻放行）。Skip enqueuing inactive URP post-process features losslessly.");

        _bepInExInitTimeoutSec = Config.Bind(
            "BepInEx",
            "InitTimeoutSec",
            180,
            new ConfigDescription(
                "Maximum seconds to wait for GameAssembly.dll and IL2CPP runtime readiness (covers first-run Cpp2IL/Il2CppInterop generation).",
                new AcceptableValueRange<int>(30, 600)));

        _bepInExPostWindowGraceMs = Config.Bind(
            "BepInEx",
            "PostWindowGraceMs",
            1500,
            new ConfigDescription(
                "Extra delay (ms) after UnityWndClass appears so sibling BepInEx plugins & HarmonyX patches finish before native hooks attach.",
                new AcceptableValueRange<int>(0, 15000)));

        _logEnabled = Config.Bind(
            "Diagnostics",
            "LogEnabled",
            true,
            "Enable native core startup/error logging (high-frequency logs also require NoisyLogging).");

        _logStatsIntervalSec = Config.Bind(
            "Diagnostics",
            "LogStatsIntervalSec",
            10,
            new ConfigDescription(
                "Interval (seconds) for periodic interception stats logs (0 = startup logs only).",
                new AcceptableValueRange<int>(0, 3600)));

        _logHitchMs = Config.Bind(
            "Diagnostics",
            "LogHitchMs",
            0,
            new ConfigDescription(
                "Optional single-frame hitch profiler threshold in ms (0 = disabled, zero overhead; e.g. 20 = log frames >= 20ms). Requires NoisyLogging.",
                new AcceptableValueRange<int>(0, 1000)));

        _excludeLoggingFromTiming = Config.Bind(
            "Diagnostics",
            "ExcludeLoggingFromTiming",
            false,
            "Experimental timing-accounting switch: exclude the profiler's log enqueue time from reported frame/outside timing. Log I/O runs on the async worker in both modes.");

        _noisyLogging = Config.Bind(
            "Diagnostics",
            "NoisyLogging",
            false,
            "Opt in to high-frequency diagnostic logs (frame HITCH/FOCUS/LOCK and periodic STATS). Off by default; startup/error logs still follow LogEnabled. Log output is written through a bounded async queue.");

        _writeStandaloneLogFile = Config.Bind(
            "Diagnostics",
            "WriteStandaloneLogFile",
            false,
            "Also write a separate infalsus_perf_fix.log file in the BepInEx profile directory (by default logs route solely to BepInEx LogOutput.log).");
    }

    private PerfFixExternalConfig BuildNativeConfig(IntPtr logDirPtr, IntPtr logCallbackPtr)
    {
        return new PerfFixExternalConfig
        {
            StructSize = (uint)Marshal.SizeOf<PerfFixExternalConfig>(),
            ApiVersion = NativeApiVersion,
            Enabled = _enabled.Value ? 1 : 0,
            FixPhysicsRaycast = _fixPhysicsRaycast.Value ? 1 : 0,
            FixCursorSpam = _fixCursorSpam.Value ? 1 : 0,
            CacheDisplayMetrics = _cacheDisplayMetrics.Value ? 1 : 0,
            DisplayCacheRefreshMs = _displayCacheRefreshMs.Value,
            CoalesceMenuMouse = _coalesceMenuMouse.Value ? 1 : 0,
            BatchGameplayVisuals = _batchGameplayVisuals.Value ? 1 : 0,
            FixAudioThreadLeak = _fixAudioThreadLeak.Value ? 1 : 0,
            BepInExInitTimeoutSec = _bepInExInitTimeoutSec.Value,
            BepInExPostWindowGraceMs = _bepInExPostWindowGraceMs.Value,
            LogEnabled = _logEnabled.Value ? 1 : 0,
            LogStatsIntervalSec = _logStatsIntervalSec.Value,
            LogHitchMs = _logHitchMs.Value,
            WriteFileLog = _writeStandaloneLogFile.Value ? 1 : 0,
            LogDirUtf16 = logDirPtr,
            LogCallback = logCallbackPtr,
            OptimizeVideoPlayer = _optimizeVideoPlayer.Value ? 1 : 0,
            VideoRtCapToScreen = _videoRtCapToScreen.Value ? 1 : 0,
            VideoRtMaxHeight = _videoRtMaxHeight.Value,
            ReducePostProcessBlur = _reducePostProcessBlur.Value ? 1 : 0,
            FixRtLeak = _fixRtLeak.Value ? 1 : 0,
            FmodDspBufferLength = _fmodDspBufferLength.Value,
            FmodDspNumBuffers = _fmodDspNumBuffers.Value,
            ReservedV2Pad = 0,
            FixBossVfxKeywordThrash = _fixBossVfxKeywordThrash.Value ? 1 : 0,
            BossVfxRtScale = _bossVfxRtScale.Value,
            JudgementVfxRtScale = _judgementVfxRtScale.Value,
            ReservedV3Pad = 0,
            FixFmodAudioDeviceSync = _fixFmodAudioDeviceSync.Value ? 1 : 0,
            FmodAutoFollowDefaultDevice = _fmodAutoFollowDefaultDevice.Value ? 1 : 0,
            ReservedV4Pad0 = 0,
            ReservedV4Pad1 = 0,
            FixFmodSpinThread = _fixFmodSpinThread.Value ? 1 : 0,
            VfxBlurMode = _vfxBlurMode.Value,
            SkipIdlePostProcess = _skipIdlePostProcess.Value ? 1 : 0,
            ReservedV5Pad = 0,
            DisableTitleFrameSkipping = _disableTitleFrameSkippingAtStartup ? 1 : 0,
            DisableRevealFrameSkipping = _disableRevealFrameSkippingAtStartup ? 1 : 0,
            DisableBgaIntroFrameSkipping = _disableBgaIntroFrameSkippingAtStartup ? 1 : 0,
            DisableDiveRecordsFrameSkipping = _disableDiveRecordsFrameSkippingAtStartup ? 1 : 0,
            ExcludeLoggingFromTiming = _excludeLoggingFromTiming.Value ? 1 : 0,
            NoisyLogging = _noisyLogging.Value ? 1 : 0,
            ReservedV6Pad0 = 0,
            ReservedV6Pad1 = 0
        };
    }

    private void OnConfigSettingChanged(object? sender, SettingChangedEventArgs e)
    {
        if (!s_coreActive || s_updateConfig == null) return;
        PerfFixExternalConfig cfg = BuildNativeConfig(IntPtr.Zero, IntPtr.Zero);
        s_updateConfig(ref cfg);
    }

    private static bool TryResolveExport<T>(IntPtr libHandle, string exportName, out T? fn) where T : Delegate
    {
        if (NativeLibrary.TryGetExport(libHandle, exportName, out IntPtr addr))
        {
            fn = Marshal.GetDelegateForFunctionPointer<T>(addr);
            return true;
        }
        fn = null;
        return false;
    }

    private static void OnNativeLog(int level, IntPtr utf8Message)
    {
        ManualLogSource? log = s_log;
        if (log == null || utf8Message == IntPtr.Zero) return;

        string? text = Marshal.PtrToStringUTF8(utf8Message);
        if (string.IsNullOrEmpty(text)) return;

        switch (level)
        {
            case LogLevelError:
                log.LogError(text);
                break;
            case LogLevelWarn:
                log.LogWarning(text);
                break;
            default:
                log.LogInfo(text);
                break;
        }
    }
}
