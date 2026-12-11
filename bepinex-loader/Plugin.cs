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
    public const string PluginVersion = "1.4.2";

    private const uint NativeApiVersion = 3;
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
    }

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate void NativeLogCallback(int level, IntPtr utf8Message);

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate int NativeInitExFn(ref PerfFixExternalConfig cfg);

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate int NativeUpdateRuntimeConfigFn(ref PerfFixExternalConfig cfg);

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate void NativeShutdownFn();

    // Pinned in static fields so CoreCLR GC never collects the native callback thunk
    private static ManualLogSource? s_log;
    private static NativeLogCallback? s_logCallback;
    private static IntPtr s_nativeLib = IntPtr.Zero;
    private static NativeUpdateRuntimeConfigFn? s_updateConfig;
    private static NativeShutdownFn? s_shutdown;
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
    private ConfigEntry<bool> _videoRtCapToScreen = null!;
    private ConfigEntry<int> _videoRtMaxHeight = null!;
    private ConfigEntry<bool> _reducePostProcessBlur = null!;
    private ConfigEntry<bool> _fixRtLeak = null!;
    private ConfigEntry<int> _fmodDspBufferLength = null!;
    private ConfigEntry<int> _fmodDspNumBuffers = null!;
    private ConfigEntry<bool> _fixBossVfxKeywordThrash = null!;
    private ConfigEntry<int> _bossVfxRtScale = null!;
    private ConfigEntry<int> _judgementVfxRtScale = null!;
    private ConfigEntry<int> _bepInExInitTimeoutSec = null!;
    private ConfigEntry<int> _bepInExPostWindowGraceMs = null!;
    private ConfigEntry<bool> _logEnabled = null!;
    private ConfigEntry<int> _logStatsIntervalSec = null!;
    private ConfigEntry<int> _logHitchMs = null!;
    private ConfigEntry<bool> _writeStandaloneLogFile = null!;

    public override void Load()
    {
        s_log = Log;
        BindConfiguration();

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
            !TryResolveExport<NativeShutdownFn>(s_nativeLib, "PerfFix_Shutdown", out s_shutdown))
        {
            Log.LogError("InFalsusPerfPatch.dll is missing required C-ABI exports (version mismatch?).");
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
            s_coreActive = false;
            try
            {
                s_shutdown?.Invoke();
            }
            catch (Exception ex)
            {
                Log.LogWarning($"Exception during native core shutdown: {ex.Message}");
            }
        }
        s_logCallback = null;
        s_log = null;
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
            "Layer 1: Skip unused Physics.SyncTransforms, RaycastNonAlloc & Camera.ScreenPointToRay during locked-cursor gameplay; cap menu SyncTransforms to 1/frame.");

        _fixCursorSpam = Config.Bind(
            "General",
            "FixCursorSpam",
            true,
            "Layer 2: Fix inverted boolean bug in InputManager.Update() spamming Cursor.set_visible / Cursor.set_lockState every frame.");

        _cacheDisplayMetrics = Config.Bind(
            "General",
            "CacheDisplayMetrics",
            true,
            "Layer 3: Cache Display.systemWidth/Height, Screen.width/height, and Application.platform during high-frequency input callbacks.");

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
            "Layer 4: Coalesce redundant MousePosition events within a frame in unlocked menus only. Gameplay mouse events are NEVER coalesced.");

        _batchGameplayVisuals = Config.Bind(
            "General",
            "BatchGameplayVisuals",
            true,
            "Layer 5: Deduplicate per-packet cursor Transform & Material writes within a frame during gameplay, flushing final values before render.");

        _fixAudioThreadLeak = Config.Bind(
            "General",
            "FixAudioThreadLeak",
            true,
            "Layer 6: Fix official GameScene.OnDestroy() leak of 1000 Hz audio clock background threads and FMOD handles.");

        _optimizeVideoPlayer = Config.Bind(
            "VideoAndVfx",
            "OptimizeVideoPlayer",
            true,
            "Layer 7A: Enable VideoPlayer.skipOnDrop=true for identified scenes/clips outside StartUpScene, TitleScene, and Main-Title-Bg-V3-Loop, and enable video RenderTexture capping below (never skips videos).");

        _videoRtCapToScreen = Config.Bind(
            "VideoAndVfx",
            "VideoRtCapToScreen",
            true,
            "Layer 7A (lossless): Cap oversized 2560x1440 Boss CG/BGA RenderTextures to current screen resolution.");

        _videoRtMaxHeight = Config.Bind(
            "VideoAndVfx",
            "VideoRtMaxHeight",
            0,
            new ConfigDescription(
                "Layer 7B (optional, default 0 = off): Hard max height for VideoPlayer RenderTextures (e.g. 720 or 540 for low-spec / CrossOver; never skips videos).",
                new AcceptableValueRange<int>(0, 2160)));

        _reducePostProcessBlur = Config.Bind(
            "VideoAndVfx",
            "ReducePostProcessBlur",
            false,
            "Layer 7B (optional, default false): Force BlurRendererFeature to use its built-in downsampled blur path instead of full-res HQ blur.");

        _fixBossVfxKeywordThrash = Config.Bind(
            "VideoAndVfx",
            "FixBossVfxKeywordThrash",
            true,
            "Layer 10 (lossless, default true): Eliminate per-frame Material LocalKeyword OFF->ON thrashing across all 12 Boss SpecialScene_*.Update() controllers (up to 22 redundant native calls/frame -> 0).");

        _bossVfxRtScale = Config.Bind(
            "VideoAndVfx",
            "BossVfxRtScalePercent",
            100,
            new ConfigDescription(
                "Layer 11 (optional, default 100 = vanilla): Resolution scale (%) for Boss SpecialScene full-screen post-effect RTs (_SpecialScene_*_TempRT & HQ Blur). Try 75 or 50 on integrated GPUs / CrossOver.",
                new AcceptableValueRange<int>(50, 100)));

        _judgementVfxRtScale = Config.Bind(
            "VideoAndVfx",
            "JudgementVfxRtScalePercent",
            100,
            new ConfigDescription(
                "Layer 11 (optional, default 100 = vanilla): Resolution scale (%) for JudgementLineMeshEffect & BackgroundDiamond multi-pass blur RTs.",
                new AcceptableValueRange<int>(50, 100)));

        _fixRtLeak = Config.Bind(
            "Memory",
            "FixRenderTextureLeak",
            true,
            "Layer 8 (lossless): Destroy leaked native RenderTexture objects released without Object.Destroy() in C2DVideoPlayer, GenericMeshVideoPlayer, and JudgementLineMeshEffect.");

        _fmodDspBufferLength = Config.Bind(
            "Audio",
            "FmodDspBufferLength",
            0,
            new ConfigDescription(
                "Layer 9 (optional, default 0 = vanilla 256): Override FMOD DSP buffer length (e.g. 512 for Wine/CrossOver CoreAudio stability).",
                new AcceptableValueRange<int>(0, 2048)));

        _fmodDspNumBuffers = Config.Bind(
            "Audio",
            "FmodDspNumBuffers",
            0,
            new ConfigDescription(
                "Layer 9 (optional, default 0 = vanilla 3): Override FMOD DSP buffer count (e.g. 4 for Wine/CrossOver CoreAudio stability).",
                new AcceptableValueRange<int>(0, 8)));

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
            "Enable native core diagnostic and periodic stats logging.");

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
                "Optional single-frame hitch profiler threshold in ms (0 = disabled, zero overhead; e.g. 20 = log frames >= 20ms).",
                new AcceptableValueRange<int>(0, 1000)));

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
            ReservedV3Pad = 0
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
