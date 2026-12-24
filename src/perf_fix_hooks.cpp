#include "perf_fix_hooks.h"
#include "audio_leak_fix.h"
#include "bepinex_compat.h"
#include "boss_vfx_opt.h"
#include "config.h"
#include "cursor_guard.h"
#include "fmod_device_sync.h"
#include "fmod_spin_fix.h"
#include "il2cpp_reflect.h"
#include "material_keyword_guard.h"
#include "render_vfx_opt.h"
#include "ring_coalesce.h"
#include "rt_leak_fix.h"
#include "video_opt.h"
#include "visual_batch.h"

#include <MinHook.h>
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <mutex>
#include <string>
#include <vector>

namespace {

// Centralized public/unobfuscated reflection anchors (no scattered literals or magic offsets)
struct ReflectionAnchors {
    const wchar_t* gameAssemblyDll = L"GameAssembly.dll";
    const wchar_t* hookInitMutexName = L"Local\\InFalsusModHookInitMutex";

    const char* imgGame = "Game.dll";
    const char* imgGameInput = "Game.Input.dll";
    const char* imgGameCommonRendering = "Game.Common.Rendering.dll";
    const char* imgFmodUnity = "FMODUnity.dll";
    const char* imgCore = "UnityEngine.CoreModule.dll";
    const char* imgVideo = "UnityEngine.VideoModule.dll";
    const char* imgPhysics = "UnityEngine.PhysicsModule.dll";
    const char* imgInputSystem = "Unity.InputSystem.dll";
    const char* imgUrpRuntime = "Unity.RenderPipelines.Universal.Runtime.dll";

    const char* nsGameInput = "ifapp.Game.Input";
    const char* clsInputManager = "InputManager";
    const char* clsInputEvent = "InputEvent";
    const char* fldRingBuffer = "inputEventRingBuffer";
    const char* fldTargetDevice = "TargetDevice";
    const char* fldStopwatchTime = "StopwatchTime";
    const char* fldEventType = "EventType";
    const char* fldVector2Value = "Vector2Value";
    const char* fldDeltaVector2Value = "DeltaVector2Value";
    const char* fldIsReplayed = "IsReplayed";
    const char* fldVec2X = "x";
    const char* fldVec2Y = "y";
    const char* enumLocked = "Locked";
    const char* enumMousePosition = "MousePosition";

    const char* mtdUpdate = "Update";
    const char* mtdOnInputSystemEvent = "OnInputSystemEvent";
    const char* mtdGetCursorLockMode = "get_CursorLockMode";

    const char* nsGameScenes = "ifapp.Game.Scenes";
    const char* clsGameScene = "GameScene";
    const char* nsGameUi = "ifapp.Game.UI";
    const char* clsC2DVideoPlayer = "C2DVideoPlayer";
    const char* clsGenericMeshVideoPlayer = "GenericMeshVideoPlayer";
    const char* clsJudgementLineMeshEffect = "JudgementLineMeshEffect";
    const char* clsBackgroundDiamond = "BackgroundDiamond";
    const char* nsGameCommonRendering = "ifapp.Game.Common.Rendering";
    const char* clsRuntimeRendererFeaturesAccess = "RuntimeRendererFeaturesAccess";
    const char* mtdSetBlur = "SetBlur";
    const char* clsBlurFeature = "BlurRendererFeature";
    const char* fldBlurAmount = "BlurAmount";
    const char* clsCrtFeature = "CrtRendererFeature";
    const char* fldCrtAmount = "CrtAmount";
    const char* clsCaFeature = "ChromaticAberrationRendererFeature";
    const char* fldCaStrength = "StrengthAmount";
    const char* clsGlitchFeature = "AnalogGlitchRendererFeature";
    const char* clsGlassFeature = "GlassEffectRendererFeature";
    const char* mtdGetSettings = "get_Settings";
    const char* mtdAddRenderPasses = "AddRenderPasses";
    const char* mtdShouldRender = "ShouldRender";
    const char* mtdOnDestroy = "OnDestroy";
    const char* mtdOnDisable = "OnDisable";

    const char* nsFmod = "FMOD";
    const char* clsFmodSystem = "System";
    const char* mtdGetNumDrivers = "getNumDrivers";
    const char* mtdGetDriverInfo = "getDriverInfo";
    const char* mtdSetOutput = "setOutput";
    const char* mtdSetDriver = "setDriver";
    const char* mtdSetSoftwareFormat = "setSoftwareFormat";
    const char* mtdGetDspBufferSize = "getDSPBufferSize";
    const char* mtdInit = "init";
    const char* mtdSetDspBufferSize = "setDSPBufferSize";
    const char* mtdRelease = "release";
    const char* mtdSetCallbackRaw = "setCallbackRaw";
    const char* mtdFmodUpdate = "update";

    const char* clsPlayerPrefs = "PlayerPrefs";
    const char* mtdGetString = "GetString";
    const char* mtdSetString = "SetString";
    const char* mtdGetInt = "GetInt";

    const char* nsThreading = "System.Threading";
    const char* clsThread = "Thread";
    const char* clsMreSlim = "ManualResetEventSlim";
    const char* mtdSet = "Set";
    const char* mtdJoin = "Join";
    const char* typeInt32 = "System.Int32";

    const char* nsUnity = "UnityEngine";
    const char* nsInputSystem = "UnityEngine.InputSystem";
    const char* clsInputSystem = "InputSystem";
    const char* clsPhysics = "Physics";
    const char* mtdSyncTransforms = "SyncTransforms";
    const char* mtdRaycastNonAlloc = "RaycastNonAlloc";
    const char* typeRay = "UnityEngine.Ray";

    const char* clsCursor = "Cursor";
    const char* mtdGetVisible = "get_visible";
    const char* mtdSetVisible = "set_visible";
    const char* mtdGetLockState = "get_lockState";
    const char* mtdSetLockState = "set_lockState";

    const char* clsDisplay = "Display";
    const char* mtdGetMain = "get_main";
    const char* mtdGetSystemWidth = "get_systemWidth";
    const char* mtdGetSystemHeight = "get_systemHeight";

    const char* clsScreen = "Screen";
    const char* mtdGetWidth = "get_width";
    const char* mtdGetHeight = "get_height";

    const char* clsApplication = "Application";
    const char* mtdGetPlatform = "get_platform";
    const char* mtdGetIsFocused = "get_isFocused";

    const char* clsCamera = "Camera";
    const char* mtdScreenPointToRay = "ScreenPointToRay";

    const char* clsUnityObject = "Object";
    const char* fldCachedPtr = "m_CachedPtr";
    const char* mtdDestroy = "Destroy";

    const char* clsComponent = "Component";
    const char* mtdGetTransform = "get_transform";
    const char* mtdGetGameObject = "get_gameObject";
    const char* clsGameObject = "GameObject";
    const char* mtdGetScene = "get_scene";
    const char* nsSceneManagement = "UnityEngine.SceneManagement";
    const char* clsScene = "Scene";
    const char* mtdGetName = "get_name";

    const char* clsRenderTexture = "RenderTexture";
    const char* mtdRtGetWidth = "get_width";
    const char* mtdRtSetWidth = "set_width";
    const char* mtdRtGetHeight = "get_height";
    const char* mtdRtSetHeight = "set_height";
    const char* mtdRtRelease = "Release";

    const char* nsUnityVideo = "UnityEngine.Video";
    const char* clsVideoPlayer = "VideoPlayer";
    const char* mtdVpSetTargetTexture = "set_targetTexture";
    const char* mtdVpPrepare = "Prepare";
    const char* mtdVpPlay = "Play";
    const char* mtdVpGetClip = "get_clip";
    const char* mtdVpGetSource = "get_source";
    const char* mtdVpGetLooping = "get_isLooping";
    const char* mtdVpGetSkipOnDrop = "get_skipOnDrop";
    const char* mtdVpCanSetSkipOnDrop = "get_canSetSkipOnDrop";
    const char* mtdVpSetSkipOnDrop = "set_skipOnDrop";

    const char* clsTransform = "Transform";
    const char* mtdGetPosition = "get_position";
    const char* mtdGetLocalPosition = "get_localPosition";
    const char* mtdSetLocalPosition = "set_localPosition";

    const char* clsMaterial = "Material";
    const char* mtdSetFloat = "SetFloat";
    const char* mtdSetTextureOffset = "SetTextureOffset";
    const char* mtdSetColor = "set_color";
    const char* mtdDisableKeyword = "DisableKeyword";
    const char* mtdEnableKeyword = "EnableKeyword";
    const char* mtdSetKeyword = "SetKeyword";
    const char* mtdIsKeywordEnabled = "IsKeywordEnabled";
    const char* mtdSetShader = "set_shader";
    const char* typeSubLocalKeyword = "LocalKeyword";

    const char* clsRenderTextureDescriptor = "RenderTextureDescriptor";
    const char* fldRtDescWidth = "<width>k__BackingField";
    const char* fldRtDescHeight = "<height>k__BackingField";
    const char* nsUrp = "UnityEngine.Rendering.Universal";
    const char* clsUniversalRenderer = "UniversalRenderer";
    const char* mtdCreateRenderGraphTexture = "CreateRenderGraphTexture";
    const char* typeSubRtDesc = "RenderTextureDescriptor";
};

constexpr ReflectionAnchors kAnchors{};
constexpr DWORD kPollIntervalMs = 50;
constexpr DWORD kHookMutexTimeoutMs = 15000;
constexpr DWORD kOptionalGameImgGraceMs = 2000;
constexpr DWORD kBepInExWindowWaitTimeoutMs = 15000;
constexpr uint32_t kMaxReasonableRingCapacity = 1u << 20;
constexpr int32_t kAudioThreadJoinTimeoutMs = 500;

// Exact 24-byte layout of UnityEngine.Ray (origin Vector3 + direction Vector3)
struct Il2CppRay {
    float ox, oy, oz;
    float dx, dy, dz;
};
static_assert(sizeof(Il2CppRay) == 24, "UnityEngine.Ray must be 24 bytes");

// Unity 6000.3 x64: Scene wraps a 32-bit SceneHandle (4 bytes).
// Unity 6000.6 x64 (game v1.5.0+): Scene wraps a 64-bit SceneHandle (8 bytes).
// On Windows x64 ABI both 4- and 8-byte POD structs are returned in EAX/RAX and
// passed by pointer to instance methods such as Scene.get_name.
struct Il2CppScene32 {
    int32_t handle;
};
struct Il2CppScene64 {
    uint64_t handle;
};
static_assert(sizeof(Il2CppScene32) == 4, "Il2CppScene32 must be 4 bytes");
static_assert(sizeof(Il2CppScene64) == 8, "Il2CppScene64 must be 8 bytes");

// Exact IL2CPP x64 calling signatures
using FnInputManagerUpdate = void (*)(void* self, void* method);
using FnOnInputSystemEvent = void (*)(void* self, void* eventPtr, void* device, void* method);
using FnGetCursorLockMode = int32_t (*)(void* method);
using FnInputSystemUpdate = void (*)(void* method);
using FnSyncTransforms = void (*)(void* method);
using FnRaycastNonAlloc4 = int32_t (*)(const void* rayPtr, void* resultsArr, float maxDistance, int32_t layerMask, void* method);
using FnCameraScreenPointToRay1 = Il2CppRay* (*)(Il2CppRay* retBuf, void* self, const void* posVec3, void* method);
using FnCursorGetVisible = uint8_t (*)(void* method);
using FnCursorSetVisible = void (*)(uint8_t value, void* method);
using FnCursorGetLockState = int32_t (*)(void* method);
using FnCursorSetLockState = void (*)(int32_t value, void* method);
using FnDisplayGetMain = void* (*)(void* method);
using FnDisplayGetDim = int32_t (*)(void* self, void* method);
using FnScreenGetDim = int32_t (*)(void* method);
using FnApplicationGetPlatform = int32_t (*)(void* method);
using FnApplicationGetIsFocused = uint8_t (*)(void* method);
using FnTransformGetPos = mousefix::Vec3* (*)(mousefix::Vec3* retBuf, void* self, void* method);
using FnTransformGetLocalPos = mousefix::Vec3* (*)(mousefix::Vec3* retBuf, void* self, void* method);
using FnTransformSetLocalPos = void (*)(void* self, const mousefix::Vec3* value, void* method);
using FnMaterialSetFloat = void (*)(void* self, int32_t nameId, float value, void* method);
using FnMaterialSetTexOffset = void (*)(void* self, int32_t nameId, uint64_t vec2Packed, void* method);
using FnMaterialSetColor = void (*)(void* self, const mousefix::Color4* value, void* method);
using FnGameSceneOnDestroy = void (*)(void* self, void* method);
using FnVoidSelf = void (*)(void* self, void* method);
using FnUnityObjectDestroy1 = void (*)(void* obj, void* method);
using FnComponentGetTransform = void* (*)(void* self, void* method);
using FnRtGetDim = int32_t (*)(void* self, void* method);
using FnRtSetDim = void (*)(void* self, int32_t value, void* method);
using FnRtRelease = void (*)(void* self, void* method);
using FnVpSetTargetTexture = void (*)(void* self, void* rt, void* method);
using FnComponentGetGameObject = void* (*)(void* self, const MethodInfo* method);
using FnGameObjectGetScene32 = Il2CppScene32 (*)(void* self, const MethodInfo* method);
using FnGameObjectGetScene64 = Il2CppScene64 (*)(void* self, const MethodInfo* method);
using FnSceneGetName = Il2CppString* (*)(const void* self, const MethodInfo* method);
using FnVpGetBool = uint8_t (*)(void* self, void* method);
using FnVpGetSource = int32_t (*)(void* self, const MethodInfo* method);
using FnVpSetSkipOnDrop = void (*)(void* self, uint8_t value, void* method);
using FnSetBlur3 = void (*)(void* self, int32_t layerIndex, float blurAmount, uint8_t isHigherResolution, void* method);
using FnFmodSetDspBufferSize = int32_t (*)(void* selfPtr, uint32_t bufferLength, int32_t numBuffers, void* method);
using FnMaterialLocalKeyword = void (*)(void* self, const mousefix::LocalKeywordABI* keyword, void* method);
using FnMaterialSetLocalKeyword = void (*)(void* self, const mousefix::LocalKeywordABI* keyword, uint8_t value, void* method);
using FnMaterialIsLocalKeywordEnabled = uint8_t (*)(void* self, const mousefix::LocalKeywordABI* keyword, void* method);
using FnMaterialSetShader = void (*)(void* self, void* shader, void* method);
using FnCreateRenderGraphTexture6 = void* (*)(void* outTextureHandle,
                                              void* renderGraph,
                                              const void* rtDescPtr,
                                              void* nameStr,
                                              uint8_t clear,
                                              int32_t filterMode,
                                              int32_t wrapMode,
                                              void* method);
using FnMreSlimSet = void (*)(void* self, void* method);
using FnThreadJoinMs = uint8_t (*)(void* self, int32_t msTimeout, void* method);
using FnDispose0 = void (*)(void* self, void* method);

Il2CppReflect g_il2cpp;

FnInputManagerUpdate g_orig_im_update = nullptr;
FnOnInputSystemEvent g_orig_on_input_event = nullptr;
FnGetCursorLockMode g_orig_get_cursor_lock_mode = nullptr;
FnInputSystemUpdate g_orig_input_system_update = nullptr;
FnSyncTransforms g_orig_sync_transforms = nullptr;
FnRaycastNonAlloc4 g_orig_raycast_non_alloc = nullptr;
FnCameraScreenPointToRay1 g_orig_camera_screen_to_ray = nullptr;
FnCursorGetVisible g_orig_cursor_get_visible = nullptr;
FnCursorSetVisible g_orig_cursor_set_visible = nullptr;
FnCursorGetLockState g_orig_cursor_get_lock_state = nullptr;
FnCursorSetLockState g_orig_cursor_set_lock_state = nullptr;
FnDisplayGetMain g_orig_display_get_main = nullptr;
FnDisplayGetDim g_orig_display_get_sys_width = nullptr;
FnDisplayGetDim g_orig_display_get_sys_height = nullptr;
FnScreenGetDim g_orig_screen_get_width = nullptr;
FnScreenGetDim g_orig_screen_get_height = nullptr;
FnApplicationGetPlatform g_orig_app_get_platform = nullptr;
FnApplicationGetIsFocused g_fn_app_get_is_focused = nullptr;
FnTransformGetPos g_orig_transform_get_pos = nullptr;
FnTransformGetLocalPos g_orig_transform_get_local_pos = nullptr;
FnTransformSetLocalPos g_orig_transform_set_local_pos = nullptr;
FnMaterialSetFloat g_orig_material_set_float = nullptr;
FnMaterialSetTexOffset g_orig_material_set_tex_offset = nullptr;
FnMaterialSetColor g_orig_material_set_color = nullptr;
FnComponentGetTransform g_orig_component_get_transform = nullptr;
FnGameSceneOnDestroy g_orig_gamescene_ondestroy = nullptr;
FnVoidSelf g_orig_gamescene_update = nullptr;
FnVoidSelf g_orig_c2d_vp_ondestroy = nullptr;
FnVoidSelf g_orig_mesh_vp_ondestroy = nullptr;
FnVoidSelf g_orig_judgeline_ondisable = nullptr;
FnVpSetTargetTexture g_orig_vp_set_target_texture = nullptr;
FnVoidSelf g_orig_vp_prepare = nullptr;
FnVoidSelf g_orig_vp_play = nullptr;
FnSetBlur3 g_orig_set_blur = nullptr;
FnFmodSetDspBufferSize g_orig_fmod_set_dsp_buffer = nullptr;
FnMaterialLocalKeyword g_orig_mat_disable_local_kw = nullptr;
FnMaterialLocalKeyword g_orig_mat_enable_local_kw = nullptr;
FnMaterialSetLocalKeyword g_orig_mat_set_local_kw = nullptr;
FnMaterialIsLocalKeywordEnabled g_orig_mat_is_local_kw_enabled = nullptr;
FnMaterialSetShader g_orig_mat_set_shader = nullptr;
FnCreateRenderGraphTexture6 g_orig_create_rg_texture = nullptr;

FnUnityObjectDestroy1 g_fn_unity_obj_destroy = nullptr;
FnRtGetDim g_fn_rt_get_width = nullptr;
FnRtSetDim g_fn_rt_set_width = nullptr;
FnRtGetDim g_fn_rt_get_height = nullptr;
FnRtSetDim g_fn_rt_set_height = nullptr;
FnRtRelease g_fn_rt_release = nullptr;
FnComponentGetGameObject g_fn_component_get_game_object = nullptr;
void* g_fn_game_object_get_scene = nullptr;
int32_t g_scene_struct_size = 0;
FnSceneGetName g_fn_scene_get_name = nullptr;
using FnVpGetClip = void* (*)(void* self, const MethodInfo* method);
using FnObjectGetName = Il2CppString* (*)(void* self, const MethodInfo* method);
FnVpGetClip g_fn_vp_get_clip = nullptr;
FnObjectGetName g_fn_object_get_name = nullptr;
FnVpGetBool g_fn_vp_get_skip_on_drop = nullptr;
FnVpGetBool g_fn_vp_can_set_skip_on_drop = nullptr;
FnVpGetBool g_fn_vp_get_looping = nullptr;
FnVpGetSource g_fn_vp_get_source = nullptr;
int32_t g_vp_clip_source = -1; // only used when the enum and getter were both resolved
FnVpSetSkipOnDrop g_fn_vp_set_skip_on_drop = nullptr;
FnMreSlimSet g_fn_mre_set = nullptr;
FnThreadJoinMs g_fn_thread_join_ms = nullptr;

// Dynamically reflected runtime ABI & layout state (zero hardcoded offsets or enum integers)
int32_t g_cursor_mode_locked = -1;
bool g_cursor_mode_locked_valid = false;
int32_t g_object_header_size = -1;
int32_t g_array_header_size = -1;
int32_t g_unity_obj_cached_ptr_offset = -1;
int32_t g_rt_desc_size = -1;
int32_t g_rt_desc_off_width = -1;
int32_t g_rt_desc_off_height = -1;
int32_t g_ring_buffer_field_offset = -1;
RingBufferFields g_ring_fields{};
mousefix::InputEventLayout g_event_layout{};
bool g_ring_layout_ready = false;
std::atomic<bool> g_ring_cursors_confirmed{false};

mousefix::AudioClockTrackerLayout g_audio_tracker_layout{};
bool g_audio_tracker_ready = false;

mousefix::RenderTextureFieldList g_c2d_vp_rt_fields{};
mousefix::RenderTextureFieldList g_mesh_vp_rt_fields{};
mousefix::RenderTextureFieldList g_judgeline_rt_fields{};

// Thread-local per-frame / per-callback state (Unity main thread)
thread_local void* g_current_input_manager = nullptr;
thread_local int g_in_input_update = 0;
thread_local int g_in_input_event = 0;
thread_local bool g_physics_synced_this_frame = false;
thread_local mousefix::VisualBatch g_visual_batch{};
thread_local mousefix::CursorDedupGuard g_cursor_guard{};
// Display/Screen caching is only beneficial on the locked gameplay input path.
// Unlocked title/menu high-rate mouse input executes these getters far more often.
thread_local int g_display_cache_locked = -1;
thread_local mousefix::MaterialKeywordGuard g_mat_kw_guard{};

// Cached Display / Screen / RuntimePlatform metrics
std::atomic<void*> g_cached_main_display{nullptr};
std::atomic<int32_t> g_cached_screen_w{0};
std::atomic<int32_t> g_cached_screen_h{0};
std::atomic<int32_t> g_cached_sys_w{0};
std::atomic<int32_t> g_cached_sys_h{0};
std::atomic<int32_t> g_cached_platform{-1};
ULONGLONG g_last_display_refresh_ms = 0;

// Optional lightweight frame-hitch profiler (active only when log_hitch_ms > 0)
constexpr uint32_t kMaxHitchLogsPerWindow = 60;
double g_qpc_ticks_to_ms = 0.0;

struct FrameProfileSnapshot {
    bool valid = false;
    int64_t startQpc = 0;
    int64_t endQpc = 0;
    int64_t refreshQpc = 0;
    int64_t imUpdateQpc = 0;
    int64_t flushQpc = 0;
    int64_t inputSysQpc = 0;
    int64_t cursorQpc = 0;
    int64_t postLogQpc = 0;
    uint32_t cursorRealCalls = 0;
    uint32_t mouseEvents = 0;
    bool locked = false;
    int focused = -1;
};

struct PendingDiagnosticLogs {
    bool hitch = false;
    bool focus = false;
    bool lock = false;
    double frameMs = 0.0;
    double imUpdateMs = 0.0;
    double inputSysMs = 0.0;
    double refreshMs = 0.0;
    double flushMs = 0.0;
    double cursorMs = 0.0;
    double outsideMs = 0.0;
    uint32_t cursorCalls = 0;
    uint32_t mouseEvents = 0;
    int locked = 0;
    int focused = 0;
    int oldFocus = 0;
    int newFocus = 0;
    int focusLocked = 0;
    int oldLock = 0;
    int newLock = 0;
    int lockFocused = 0;
};

thread_local FrameProfileSnapshot g_prev_frame{};
thread_local int64_t g_frame_input_sys_qpc = 0;
thread_local int64_t g_frame_cursor_qpc = 0;
thread_local uint32_t g_frame_cursor_real_calls = 0;
thread_local uint32_t g_frame_mouse_events = 0;
thread_local int g_last_is_focused = -1;
thread_local int g_last_cursor_locked = -1;
thread_local double g_window_max_frame_ms = 0.0;
thread_local uint32_t g_window_frame_count = 0;
thread_local uint32_t g_window_hitch_count = 0;
thread_local uint32_t g_window_hitch_logged = 0;

inline int64_t QueryQpcNow() {
    LARGE_INTEGER li{};
    QueryPerformanceCounter(&li);
    return li.QuadPart;
}

inline double QpcTicksToMs(int64_t ticks) {
    if (ticks <= 0 || g_qpc_ticks_to_ms <= 0.0) return 0.0;
    return static_cast<double>(ticks) * g_qpc_ticks_to_ms;
}

// Lightweight diagnostics counters
std::atomic<uint64_t> g_stat_sync_skipped{0};
std::atomic<uint64_t> g_stat_raycast_skipped{0};
std::atomic<uint64_t> g_stat_screen_to_ray_skipped{0};
std::atomic<uint64_t> g_stat_cursor_vis_skipped{0};
std::atomic<uint64_t> g_stat_cursor_lock_skipped{0};
std::atomic<uint64_t> g_stat_display_cached{0};
std::atomic<uint64_t> g_stat_platform_cached{0};
std::atomic<uint64_t> g_stat_visual_batched{0};
std::atomic<uint64_t> g_stat_events_coalesced_menu{0};
std::atomic<uint64_t> g_stat_audio_threads_reaped{0};
std::atomic<uint64_t> g_stat_audio_threads_reaped_total{0};
std::atomic<uint64_t> g_stat_audio_handles_disposed{0};
std::atomic<uint64_t> g_stat_video_rts_capped{0};
std::atomic<uint64_t> g_stat_blur_hq_downgraded{0};
std::atomic<uint64_t> g_stat_rts_destroyed{0};
std::atomic<uint64_t> g_stat_rts_destroyed_total{0};
std::atomic<uint64_t> g_stat_mat_kw_disables_skipped{0};
std::atomic<uint64_t> g_stat_mat_kw_enables_skipped{0};
std::atomic<uint64_t> g_stat_boss_vfx_rts_scaled{0};
std::atomic<uint64_t> g_stat_fmod_device_switches{0};
std::atomic<uint64_t> g_stat_fmod_prefs_synced{0};
std::atomic<uint64_t> g_stat_vfx_blur_skipped{0};
std::atomic<uint64_t> g_stat_vfx_rts_skipped{0};
std::atomic<uint64_t> g_stat_idle_pp_skipped{0};
ULONGLONG g_last_stats_log_ms = 0;

// Layer 13: FMOD-UpdateThread 120 Hz busy-spin pacer
using FnIfappNowTicks = int64_t (*)();
using FnNtDelayExecution = LONG (NTAPI*)(BOOLEAN alertable, LARGE_INTEGER* delayInterval);
FnIfappNowTicks g_orig_ifapp_now_ticks = nullptr;
FnNtDelayExecution g_fn_nt_delay_execution = nullptr;
std::atomic<int64_t> g_qpc_freq_hz{0};
std::atomic<int> g_fmod_spin_hook_state{0}; // 0=uninitialized, 1=installing, 2=installed, -1=unavailable
mousefix::FmodSpinPacer g_fmod_spin_pacer;

// Layer 14: Gameplay VFX blur-pass collapse & optional half-rate cadence
using FnRecordRenderGraph2 = void (*)(void* self, void* rg, void* frameData, void* method);
using FnVfxBlurStep5 = void (*)(void* self, void* rg, void* passName, const void* srcTex, const void* dstTex, int32_t passIdx, void* method);
FnRecordRenderGraph2 g_orig_diamond_rg = nullptr;
FnRecordRenderGraph2 g_orig_jline_rg = nullptr;
FnVfxBlurStep5 g_orig_diamond_blur = nullptr;
FnVfxBlurStep5 g_orig_jline_blur = nullptr;
struct alignas(16) TextureHandle16 { uint8_t bytes[16]; };
thread_local int g_diamond_blur_idx = -1;
thread_local int g_jline_blur_idx = -1;
thread_local TextureHandle16 g_jline_saved_raw{};
mousefix::VfxHalfRateCadence g_diamond_cadence;
mousefix::VfxHalfRateCadence g_jline_cadence;

// Layer 15: Lossless idle URP post-process pruning
using FnAddRenderPasses2 = void (*)(void* self, void* renderer, const void* renderingData, void* method);
using FnGetSettings0 = void* (*)(void* self, void* method);
using FnShouldRender0 = uint8_t (*)(void* self, void* method);

FnAddRenderPasses2 g_orig_blur_add_passes = nullptr;
FnGetSettings0 g_fn_blur_get_settings = nullptr;
int32_t g_off_blur_amount = -1;

FnAddRenderPasses2 g_orig_crt_add_passes = nullptr;
FnGetSettings0 g_fn_crt_get_settings = nullptr;
int32_t g_off_crt_amount = -1;

FnAddRenderPasses2 g_orig_ca_add_passes = nullptr;
FnGetSettings0 g_fn_ca_get_settings = nullptr;
int32_t g_off_ca_strength = -1;

FnAddRenderPasses2 g_orig_glitch_add_passes = nullptr;
FnGetSettings0 g_fn_glitch_get_settings = nullptr;
int32_t g_off_glitch_floats[8]{};
int g_glitch_float_count = 0;

FnAddRenderPasses2 g_orig_glass_add_passes = nullptr;
FnShouldRender0 g_fn_glass_should_render = nullptr;
int32_t g_off_glass_pass = -1;

std::atomic<bool> g_minhook_initialized{false};
std::atomic<bool> g_init_started{false};
std::atomic<bool> g_stop_init{false};
HANDLE g_init_thread = nullptr;
HANDLE g_instance_event = nullptr;

template <typename Fn>
class ScopeExit {
public:
    explicit ScopeExit(Fn&& fn) : fn_(static_cast<Fn&&>(fn)) {}
    ~ScopeExit() { fn_(); }
    ScopeExit(const ScopeExit&) = delete;
    ScopeExit& operator=(const ScopeExit&) = delete;

private:
    Fn fn_;
};

template <typename Fn>
ScopeExit<Fn> MakeScopeExit(Fn&& fn) {
    return ScopeExit<Fn>(static_cast<Fn&&>(fn));
}

inline uintptr_t GetUnityNativePtr(void* obj) {
    if (!obj || g_unity_obj_cached_ptr_offset < 0) return 0;
    void* nativePtr = nullptr;
    std::memcpy(&nativePtr, reinterpret_cast<const uint8_t*>(obj) + g_unity_obj_cached_ptr_offset, sizeof(nativePtr));
    return reinterpret_cast<uintptr_t>(nativePtr);
}

inline bool IsUnityObjectAlive(void* obj) {
    if (!obj) return false;
    if (g_unity_obj_cached_ptr_offset < 0) return true;
    return GetUnityNativePtr(obj) != 0;
}

class ScopedIl2CppThread {
public:
    explicit ScopedIl2CppThread(const Il2CppReflect& reflect)
        : reflect_(reflect), thread_(reflect.AttachCurrentThread()) {}
    ~ScopedIl2CppThread() {
        if (thread_) {
            reflect_.DetachThread(thread_);
        }
    }
    ScopedIl2CppThread(const ScopedIl2CppThread&) = delete;
    ScopedIl2CppThread& operator=(const ScopedIl2CppThread&) = delete;

private:
    const Il2CppReflect& reflect_;
    void* thread_ = nullptr;
};

bool SleepInterruptible(DWORD totalMs) {
    DWORD elapsed = 0;
    while (elapsed < totalMs) {
        if (g_stop_init.load(std::memory_order_acquire)) {
            return false;
        }
        DWORD step = totalMs - elapsed;
        if (step > kPollIntervalMs) step = kPollIntervalMs;
        Sleep(step);
        elapsed += step;
    }
    return !g_stop_init.load(std::memory_order_acquire);
}

bool EqualsIgnoreCaseW(const std::wstring& a, const std::wstring& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::towlower(a[i]) != std::towlower(b[i])) return false;
    }
    return true;
}

bool FileExistsW(const std::wstring& path) {
    DWORD attrs = GetFileAttributesW(path.c_str());
    return (attrs != INVALID_FILE_ATTRIBUTES) && ((attrs & FILE_ATTRIBUTE_DIRECTORY) == 0);
}

bool IsDoorstopConfigEnabled(const std::wstring& exeDir) {
    std::wstring cfgPath = exeDir + L"\\doorstop_config.ini";
    FILE* fp = _wfopen(cfgPath.c_str(), L"rb");
    if (!fp) return false;

    std::string content;
    char buf[4096];
    constexpr size_t kMaxDoorstopIniBytes = 65536;
    while (content.size() < kMaxDoorstopIniBytes) {
        size_t n = std::fread(buf, 1, sizeof(buf), fp);
        if (n == 0) break;
        content.append(buf, n);
    }
    std::fclose(fp);
    return mousefix::ParseDoorstopEnabled(content);
}

bool IsCoreClrLoaded() {
    return GetModuleHandleW(L"coreclr.dll") != nullptr ||
           GetModuleHandleW(L"hostfxr.dll") != nullptr;
}

bool HasCurrentProcessUnityWindow() {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (!user32) return false;

    using FnEnumWindows = BOOL(WINAPI*)(WNDENUMPROC, LPARAM);
    using FnGetWindowThreadProcessId = DWORD(WINAPI*)(HWND, LPDWORD);
    using FnGetClassNameW = int(WINAPI*)(HWND, LPWSTR, int);

    auto fnEnumWindows = reinterpret_cast<FnEnumWindows>(GetProcAddress(user32, "EnumWindows"));
    auto fnGetWndPid = reinterpret_cast<FnGetWindowThreadProcessId>(
        GetProcAddress(user32, "GetWindowThreadProcessId"));
    auto fnGetClassNameW = reinterpret_cast<FnGetClassNameW>(GetProcAddress(user32, "GetClassNameW"));
    if (!fnEnumWindows || !fnGetWndPid || !fnGetClassNameW) return false;

    struct SearchCtx {
        DWORD pid;
        FnGetWindowThreadProcessId getWndPid;
        FnGetClassNameW getClassNameW;
        bool found;
    } ctx{GetCurrentProcessId(), fnGetWndPid, fnGetClassNameW, false};

    auto enumProc = [](HWND hwnd, LPARAM lParam) -> BOOL {
        auto* c = reinterpret_cast<SearchCtx*>(lParam);
        DWORD wndPid = 0;
        c->getWndPid(hwnd, &wndPid);
        if (wndPid != c->pid) return TRUE;

        wchar_t cls[64]{};
        int len = c->getClassNameW(hwnd, cls, static_cast<int>(std::size(cls)));
        if (len > 0 && std::wcscmp(cls, L"UnityWndClass") == 0) {
            c->found = true;
            return FALSE;
        }
        return TRUE;
    };

    fnEnumWindows(enumProc, reinterpret_cast<LPARAM>(&ctx));
    return ctx.found;
}

bool AcquireProcessSingletonGuard() {
    wchar_t eventName[96]{};
    std::swprintf(eventName, std::size(eventName),
                  L"Local\\InFalsusPerfPatch_Active_%lu",
                  static_cast<unsigned long>(GetCurrentProcessId()));
    HANDLE ev = CreateEventW(nullptr, TRUE, TRUE, eventName);
    if (!ev) return true; // fail open if OS handle creation unexpectedly fails
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(ev);
        return false;
    }
    g_instance_event = ev;
    return true;
}

bool IsGameplayCursorLocked() {
    if (!g_cursor_mode_locked_valid || !g_orig_get_cursor_lock_mode) {
        return false;
    }
    return g_orig_get_cursor_lock_mode(nullptr) == g_cursor_mode_locked;
}

void RefreshDisplayAndScreenCache() {
    if (!g_cfg.cache_display_metrics) return;

    const ULONGLONG now = GetTickCount64();
    const ULONGLONG refreshIntervalMs = static_cast<ULONGLONG>(g_cfg.display_cache_refresh_ms);
    const bool screenMissing = g_cached_screen_w.load(std::memory_order_relaxed) <= 0 ||
                               g_cached_screen_h.load(std::memory_order_relaxed) <= 0;
    const bool due = g_last_display_refresh_ms == 0 ||
                     (now - g_last_display_refresh_ms) >= refreshIntervalMs;
    if (!screenMissing && !due) return;
    // Poll native Screen/Display metrics at display_cache_refresh_ms, not every frame.
    g_display_cache_locked = IsGameplayCursorLocked() ? 1 : 0;

    bool resized = false;
    if (screenMissing || due) {
        const int32_t sw = g_orig_screen_get_width ? g_orig_screen_get_width(nullptr) : 0;
        const int32_t sh = g_orig_screen_get_height ? g_orig_screen_get_height(nullptr) : 0;
        const int32_t prevSw = g_cached_screen_w.load(std::memory_order_relaxed);
        const int32_t prevSh = g_cached_screen_h.load(std::memory_order_relaxed);
        resized = (sw > 0 && sh > 0 && (sw != prevSw || sh != prevSh));
        if (sw > 0 && sh > 0) {
            g_cached_screen_w.store(sw, std::memory_order_relaxed);
            g_cached_screen_h.store(sh, std::memory_order_relaxed);
        }
    }

    if (resized || due ||
        g_cached_sys_w.load(std::memory_order_relaxed) <= 0 ||
        g_cached_sys_h.load(std::memory_order_relaxed) <= 0) {
        if (g_orig_display_get_main && g_orig_display_get_sys_width && g_orig_display_get_sys_height) {
            void* mainDisp = g_orig_display_get_main(nullptr);
            if (mainDisp) {
                g_cached_main_display.store(mainDisp, std::memory_order_relaxed);
                const int32_t dw = g_orig_display_get_sys_width(mainDisp, nullptr);
                const int32_t dh = g_orig_display_get_sys_height(mainDisp, nullptr);
                if (dw > 0 && dh > 0) {
                    g_cached_sys_w.store(dw, std::memory_order_relaxed);
                    g_cached_sys_h.store(dh, std::memory_order_relaxed);
                    g_last_display_refresh_ms = now;
                }
            }
        }
    }
    if (due && g_last_display_refresh_ms == 0) {
        // Display hooks are not resolved yet; throttle the Screen refresh as well.
        g_last_display_refresh_ms = now;
    }
}

void MaybeLogPeriodicStats() {
    if (!g_cfg.log_enabled || !g_cfg.noisy_logging || g_cfg.log_stats_interval_sec <= 0) return;
    const ULONGLONG now = GetTickCount64();
    const ULONGLONG intervalMs = static_cast<ULONGLONG>(g_cfg.log_stats_interval_sec) * 1000ULL;
    if (g_last_stats_log_ms == 0) {
        g_last_stats_log_ms = now;
        return;
    }
    if (now - g_last_stats_log_ms < intervalMs) return;
    g_last_stats_log_ms = now;

    uint64_t syncS = g_stat_sync_skipped.exchange(0, std::memory_order_relaxed);
    uint64_t rayS = g_stat_raycast_skipped.exchange(0, std::memory_order_relaxed);
    uint64_t s2rS = g_stat_screen_to_ray_skipped.exchange(0, std::memory_order_relaxed);
    uint64_t curV = g_stat_cursor_vis_skipped.exchange(0, std::memory_order_relaxed);
    uint64_t curL = g_stat_cursor_lock_skipped.exchange(0, std::memory_order_relaxed);
    uint64_t dispC = g_stat_display_cached.exchange(0, std::memory_order_relaxed);
    uint64_t platC = g_stat_platform_cached.exchange(0, std::memory_order_relaxed);
    uint64_t visB = g_stat_visual_batched.exchange(0, std::memory_order_relaxed);
    uint64_t coalM = g_stat_events_coalesced_menu.exchange(0, std::memory_order_relaxed);
    uint64_t reaped = g_stat_audio_threads_reaped.exchange(0, std::memory_order_relaxed);
    uint64_t dispH = g_stat_audio_handles_disposed.exchange(0, std::memory_order_relaxed);
    uint64_t vidCap = g_stat_video_rts_capped.exchange(0, std::memory_order_relaxed);
    uint64_t blurLow = g_stat_blur_hq_downgraded.exchange(0, std::memory_order_relaxed);
    uint64_t rtDest = g_stat_rts_destroyed.exchange(0, std::memory_order_relaxed);
    uint64_t kwDis = g_stat_mat_kw_disables_skipped.exchange(0, std::memory_order_relaxed);
    uint64_t kwEn = g_stat_mat_kw_enables_skipped.exchange(0, std::memory_order_relaxed);
    uint64_t bossRtScaled = g_stat_boss_vfx_rts_scaled.exchange(0, std::memory_order_relaxed);
    uint64_t audioSw = g_stat_fmod_device_switches.exchange(0, std::memory_order_relaxed);
    uint64_t audioPrefs = g_stat_fmod_prefs_synced.exchange(0, std::memory_order_relaxed);
    uint64_t fmodSleeps = g_fmod_spin_pacer.DrainSleepCount();
    uint64_t vfxBlurSkip = g_stat_vfx_blur_skipped.exchange(0, std::memory_order_relaxed);
    uint64_t vfxRtSkip = g_stat_vfx_rts_skipped.exchange(0, std::memory_order_relaxed);
    uint64_t idlePpSkip = g_stat_idle_pp_skipped.exchange(0, std::memory_order_relaxed);

    const uint32_t winFrames = g_window_frame_count;
    const double winMaxFrameMs = g_window_max_frame_ms;
    const uint32_t winHitches = g_window_hitch_count;
    g_window_frame_count = 0;
    g_window_max_frame_ms = 0.0;
    g_window_hitch_count = 0;
    g_window_hitch_logged = 0;

    if (syncS || rayS || s2rS || curV || curL || dispC || platC || visB || coalM || reaped || dispH ||
        vidCap || blurLow || rtDest || kwDis || kwEn || bossRtScaled || audioSw || audioPrefs ||
        fmodSleeps || vfxBlurSkip || vfxRtSkip || idlePpSkip ||
        (g_cfg.log_hitch_ms > 0 && winFrames > 0)) {
        if (g_cfg.log_hitch_ms > 0) {
            PerfFixLog("[STATS %ds] skipped: SyncTransforms=%llu, Raycast=%llu, ScreenToRay=%llu, "
                       "CursorVis=%llu, CursorLock=%llu | cached: Display/Screen=%llu, Platform=%llu | "
                       "batched Visual=%llu | coalesced menu=%llu | reaped AudioThreads=%llu (handles=%llu) | "
                       "VideoRTsCapped=%llu, BlurHQDowngraded=%llu, LeakedRTsDestroyed=%llu | "
                       "MatKwSkipped=%llu/%llu, BossVfxRTsScaled=%llu | AudioDevSwitch=%llu (prefsSync=%llu) | "
                       "FmodSpinSleeps=%llu, VfxBlurSkip=%llu (RTs=%llu), IdlePpSkip=%llu | "
                       "frames=%u, maxFrame=%.1fms (hitches>=%dms: %u)",
                       g_cfg.log_stats_interval_sec,
                       static_cast<unsigned long long>(syncS),
                       static_cast<unsigned long long>(rayS),
                       static_cast<unsigned long long>(s2rS),
                       static_cast<unsigned long long>(curV),
                       static_cast<unsigned long long>(curL),
                       static_cast<unsigned long long>(dispC),
                       static_cast<unsigned long long>(platC),
                       static_cast<unsigned long long>(visB),
                       static_cast<unsigned long long>(coalM),
                       static_cast<unsigned long long>(reaped),
                       static_cast<unsigned long long>(dispH),
                       static_cast<unsigned long long>(vidCap),
                       static_cast<unsigned long long>(blurLow),
                       static_cast<unsigned long long>(rtDest),
                       static_cast<unsigned long long>(kwDis),
                       static_cast<unsigned long long>(kwEn),
                       static_cast<unsigned long long>(bossRtScaled),
                       static_cast<unsigned long long>(audioSw),
                       static_cast<unsigned long long>(audioPrefs),
                       static_cast<unsigned long long>(fmodSleeps),
                       static_cast<unsigned long long>(vfxBlurSkip),
                       static_cast<unsigned long long>(vfxRtSkip),
                       static_cast<unsigned long long>(idlePpSkip),
                       winFrames,
                       winMaxFrameMs,
                       g_cfg.log_hitch_ms,
                       winHitches);
        } else {
            PerfFixLog("[STATS %ds] skipped: SyncTransforms=%llu, Raycast=%llu, ScreenToRay=%llu, "
                       "CursorVis=%llu, CursorLock=%llu | cached: Display/Screen=%llu, Platform=%llu | "
                       "batched Visual=%llu | coalesced menu=%llu | reaped AudioThreads=%llu (handles=%llu) | "
                       "VideoRTsCapped=%llu, BlurHQDowngraded=%llu, LeakedRTsDestroyed=%llu | "
                       "MatKwSkipped=%llu/%llu, BossVfxRTsScaled=%llu | AudioDevSwitch=%llu (prefsSync=%llu) | "
                       "FmodSpinSleeps=%llu, VfxBlurSkip=%llu (RTs=%llu), IdlePpSkip=%llu",
                       g_cfg.log_stats_interval_sec,
                       static_cast<unsigned long long>(syncS),
                       static_cast<unsigned long long>(rayS),
                       static_cast<unsigned long long>(s2rS),
                       static_cast<unsigned long long>(curV),
                       static_cast<unsigned long long>(curL),
                       static_cast<unsigned long long>(dispC),
                       static_cast<unsigned long long>(platC),
                       static_cast<unsigned long long>(visB),
                       static_cast<unsigned long long>(coalM),
                       static_cast<unsigned long long>(reaped),
                       static_cast<unsigned long long>(dispH),
                       static_cast<unsigned long long>(vidCap),
                       static_cast<unsigned long long>(blurLow),
                       static_cast<unsigned long long>(rtDest),
                       static_cast<unsigned long long>(kwDis),
                       static_cast<unsigned long long>(kwEn),
                       static_cast<unsigned long long>(bossRtScaled),
                       static_cast<unsigned long long>(audioSw),
                       static_cast<unsigned long long>(audioPrefs),
                       static_cast<unsigned long long>(fmodSleeps),
                       static_cast<unsigned long long>(vfxBlurSkip),
                       static_cast<unsigned long long>(vfxRtSkip),
                       static_cast<unsigned long long>(idlePpSkip));
        }
    }
}

void FlushGameplayVisualBatch() {
    if (g_visual_batch.Empty()) return;
    g_visual_batch.Flush(
        [](void* tr, const mousefix::Vec3& pos, void* method) {
            if (g_orig_transform_set_local_pos && IsUnityObjectAlive(tr)) {
                g_orig_transform_set_local_pos(tr, &pos, method);
            }
        },
        [](void* mat, int32_t nameId, float val, void* method) {
            if (g_orig_material_set_float && IsUnityObjectAlive(mat)) {
                g_orig_material_set_float(mat, nameId, val, method);
            }
        },
        [](void* mat, int32_t nameId, uint64_t vec2Packed, void* method) {
            if (g_orig_material_set_tex_offset && IsUnityObjectAlive(mat)) {
                g_orig_material_set_tex_offset(mat, nameId, vec2Packed, method);
            }
        },
        [](void* mat, const mousefix::Color4& color, void* method) {
            if (g_orig_material_set_color && IsUnityObjectAlive(mat)) {
                g_orig_material_set_color(mat, &color, method);
            }
        });
}

void CoalescePendingRingBufferEvents() {
    if (!g_cfg.coalesce_menu_mouse ||
        !g_ring_layout_ready ||
        !g_ring_cursors_confirmed.load(std::memory_order_acquire) ||
        !g_current_input_manager ||
        g_ring_buffer_field_offset < 0 ||
        g_array_header_size < 0) {
        return;
    }

    // Strict judgment-preservation invariant: NEVER touch or coalesce gameplay mouse events.
    if (IsGameplayCursorLocked()) {
        return;
    }

    auto* imBytes = reinterpret_cast<uint8_t*>(g_current_input_manager);
    uint8_t* rbBytes = nullptr;
    std::memcpy(&rbBytes, imBytes + g_ring_buffer_field_offset, sizeof(rbBytes));
    if (!rbBytes) return;

    Il2CppArray* arrObj = nullptr;
    std::memcpy(&arrObj, rbBytes + g_ring_fields.offArray, sizeof(arrObj));
    if (!arrObj) return;

    const uint32_t capacity = g_il2cpp.GetArrayLength(arrObj);
    if (capacity < 2 || (capacity & (capacity - 1)) != 0 || capacity > kMaxReasonableRingCapacity) {
        return;
    }

    int32_t readIndex = 0;
    int32_t writeIndex = 0;
    std::memcpy(&readIndex, rbBytes + g_ring_fields.offReadIndex, sizeof(readIndex));
    std::memcpy(&writeIndex, rbBytes + g_ring_fields.offWriteIndex, sizeof(writeIndex));

    auto* itemsBytes = reinterpret_cast<uint8_t*>(arrObj) + g_array_header_size;
    // Full coalescing of adjacent MousePosition runs in unlocked menus only
    uint32_t merged = mousefix::CoalesceRingBufferMouseMoves(
        itemsBytes, capacity, readIndex, writeIndex, g_event_layout, -1.0);
    if (merged > 0) {
        std::memcpy(rbBytes + g_ring_fields.offWriteIndex, &writeIndex, sizeof(writeIndex));
        g_stat_events_coalesced_menu.fetch_add(merged, std::memory_order_relaxed);
    }
}

void Hook_InputManager_Update(void* self, void* method) {
    if (!g_cfg.enabled) {
        g_orig_im_update(self, method);
        return;
    }

    const bool profileFrame = (g_cfg.log_enabled && g_cfg.noisy_logging &&
                               g_cfg.log_hitch_ms > 0 && g_in_input_update == 0);
    const bool deferredLogging = g_cfg.exclude_logging_from_timing;
    int64_t t0 = 0;
    int curFocused = -1;
    bool curLocked = false;
    PendingDiagnosticLogs pending;
    if (g_in_input_update == 0 && g_fn_app_get_is_focused) {
        curFocused = g_fn_app_get_is_focused(nullptr) ? 1 : 0;
        g_cursor_guard.OnFocusSample(curFocused);
    }
    if (profileFrame) {
        t0 = QueryQpcNow();
        curLocked = IsGameplayCursorLocked();

        if (g_prev_frame.valid) {
            const int64_t excludedLogQpc = deferredLogging ? g_prev_frame.postLogQpc : 0;
            const int64_t frameTicks = t0 - g_prev_frame.startQpc - excludedLogQpc;
            const double frameMs = QpcTicksToMs(frameTicks > 0 ? frameTicks : 0);
            ++g_window_frame_count;
            if (frameMs > g_window_max_frame_ms) {
                g_window_max_frame_ms = frameMs;
            }
            if (frameMs >= static_cast<double>(g_cfg.log_hitch_ms)) {
                ++g_window_hitch_count;
                if (g_cfg.log_enabled && g_window_hitch_logged < kMaxHitchLogsPerWindow) {
                    ++g_window_hitch_logged;
                    const double imUpdateMs = QpcTicksToMs(g_prev_frame.imUpdateQpc);
                    const double inputSysMs = QpcTicksToMs(g_prev_frame.inputSysQpc);
                    const double refreshMs = QpcTicksToMs(g_prev_frame.refreshQpc);
                    const double flushMs = QpcTicksToMs(g_prev_frame.flushQpc);
                    const double cursorMs = QpcTicksToMs(g_prev_frame.cursorQpc);
                    const int64_t outsideTicks = t0 - g_prev_frame.endQpc - excludedLogQpc;
                    const double outsideMs = QpcTicksToMs(outsideTicks > 0 ? outsideTicks : 0);
                    if (deferredLogging) {
                        pending.hitch = true;
                        pending.frameMs = frameMs;
                        pending.imUpdateMs = imUpdateMs;
                        pending.inputSysMs = inputSysMs;
                        pending.refreshMs = refreshMs;
                        pending.flushMs = flushMs;
                        pending.cursorMs = cursorMs;
                        pending.outsideMs = outsideMs;
                        pending.cursorCalls = g_prev_frame.cursorRealCalls;
                        pending.mouseEvents = g_prev_frame.mouseEvents;
                        pending.locked = g_prev_frame.locked ? 1 : 0;
                        pending.focused = g_prev_frame.focused;
                    } else {
                        PerfFixLog("[HITCH] frame=%.1fms (imUpdate=%.2fms [inputSys=%.2fms], refresh=%.2fms, "
                                   "flush=%.2fms, outside=%.1fms, cursor=%.2fms/%u) | pkts=%u, locked=%d, focused=%d",
                                   frameMs, imUpdateMs, inputSysMs, refreshMs, flushMs, outsideMs,
                                   cursorMs, g_prev_frame.cursorRealCalls, g_prev_frame.mouseEvents,
                                   g_prev_frame.locked ? 1 : 0, g_prev_frame.focused);
                    }
                }
            }
        }

        if (curFocused >= 0 && curFocused != g_last_is_focused) {
            if (g_last_is_focused >= 0) {
                if (deferredLogging) {
                    pending.focus = true;
                    pending.oldFocus = g_last_is_focused;
                    pending.newFocus = curFocused;
                    pending.focusLocked = curLocked ? 1 : 0;
                } else {
                    PerfFixLog("[FOCUS] Application.isFocused: %d -> %d (locked=%d)",
                               g_last_is_focused, curFocused, curLocked ? 1 : 0);
                }
            }
            g_last_is_focused = curFocused;
        }
        const int curLockedInt = curLocked ? 1 : 0;
        if (curLockedInt != g_last_cursor_locked) {
            if (g_last_cursor_locked >= 0) {
                if (deferredLogging) {
                    pending.lock = true;
                    pending.oldLock = g_last_cursor_locked;
                    pending.newLock = curLockedInt;
                    pending.lockFocused = curFocused;
                } else {
                    PerfFixLog("[LOCK] CursorLockMode.Locked: %d -> %d (focused=%d)",
                               g_last_cursor_locked, curLockedInt, curFocused);
                }
            }
            g_last_cursor_locked = curLockedInt;
        }
    }

    const int64_t refreshStart = (profileFrame && deferredLogging) ? QueryQpcNow() : 0;
    RefreshDisplayAndScreenCache();
    const int64_t t1 = profileFrame ? QueryQpcNow() : 0;

    void* prevInputManager = g_current_input_manager;
    g_current_input_manager = self;
    if (g_in_input_update == 0) {
        g_physics_synced_this_frame = false;
    }

    ++g_in_input_update;
    bool completedNormally = false;
    {
        auto updateGuard = MakeScopeExit([&]() {
            --g_in_input_update;
            if (!completedNormally && g_in_input_update == 0) {
                // Drop buffered visual writes on abnormal unwind to avoid stale cross-frame state.
                g_visual_batch.Clear();
            }
            if (g_in_input_update == 0) {
                g_current_input_manager = prevInputManager;
            }
        });

        g_orig_im_update(self, method);
        completedNormally = true;
    }

    const int64_t t2 = profileFrame ? QueryQpcNow() : 0;

    if (g_in_input_update == 0) {
        if (!g_visual_batch.Empty()) {
            FlushGameplayVisualBatch();
        }
        // Always clear read-only per-frame Component->Transform cache at frame exit.
        g_visual_batch.Clear();
    }

    const int64_t t3 = profileFrame ? QueryQpcNow() : 0;
    if (profileFrame) {
        g_prev_frame.valid = true;
        g_prev_frame.startQpc = t0;
        g_prev_frame.endQpc = t3;
        g_prev_frame.refreshQpc = deferredLogging ? (t1 - refreshStart) : (t1 - t0);
        g_prev_frame.imUpdateQpc = t2 - t1;
        g_prev_frame.flushQpc = t3 - t2;
        g_prev_frame.inputSysQpc = g_frame_input_sys_qpc;
        g_prev_frame.cursorQpc = g_frame_cursor_qpc;
        g_prev_frame.cursorRealCalls = g_frame_cursor_real_calls;
        g_prev_frame.mouseEvents = g_frame_mouse_events;
        g_prev_frame.locked = curLocked;
        g_prev_frame.focused = curFocused;
        g_prev_frame.postLogQpc = 0;

        g_frame_input_sys_qpc = 0;
        g_frame_cursor_qpc = 0;
        g_frame_cursor_real_calls = 0;
        g_frame_mouse_events = 0;

        if (deferredLogging) {
            const int64_t logStart = QueryQpcNow();
            if (pending.hitch) {
                PerfFixLog("[HITCH] frame=%.1fms (imUpdate=%.2fms [inputSys=%.2fms], refresh=%.2fms, "
                           "flush=%.2fms, outside=%.1fms, cursor=%.2fms/%u) | pkts=%u, locked=%d, focused=%d",
                           pending.frameMs, pending.imUpdateMs, pending.inputSysMs, pending.refreshMs,
                           pending.flushMs, pending.outsideMs, pending.cursorMs, pending.cursorCalls,
                           pending.mouseEvents, pending.locked, pending.focused);
            }
            if (pending.focus) {
                PerfFixLog("[FOCUS] Application.isFocused: %d -> %d (locked=%d)",
                           pending.oldFocus, pending.newFocus, pending.focusLocked);
            }
            if (pending.lock) {
                PerfFixLog("[LOCK] CursorLockMode.Locked: %d -> %d (focused=%d)",
                           pending.oldLock, pending.newLock, pending.lockFocused);
            }
            MaybeLogPeriodicStats();
            g_prev_frame.postLogQpc = QueryQpcNow() - logStart;
        }
    }

    if (!profileFrame || !deferredLogging) {
        MaybeLogPeriodicStats();
    }
}

void Hook_InputSystem_Update(void* method) {
    if (g_cfg.log_hitch_ms > 0) {
        const int64_t t0 = QueryQpcNow();
        g_orig_input_system_update(method);
        g_frame_input_sys_qpc += (QueryQpcNow() - t0);
    } else {
        g_orig_input_system_update(method);
    }
    if (g_cfg.enabled && g_cfg.coalesce_menu_mouse && g_in_input_update > 0) {
        CoalescePendingRingBufferEvents();
    }
}

void Hook_OnInputSystemEvent(void* self, void* eventPtr, void* device, void* method) {
    if (!g_cfg.enabled) {
        g_orig_on_input_event(self, eventPtr, device, method);
        return;
    }
    if (g_cfg.log_hitch_ms > 0) {
        ++g_frame_mouse_events;
    }

    // If RingBuffer cursor field names were obfuscated, dynamically confirm which int32
    // increments during the very first event enqueue (zero hardcoded cursor order).
    uint8_t* probeRb = nullptr;
    int32_t beforeA = 0;
    int32_t beforeB = 0;
    const bool shouldProbeCursors = g_ring_layout_ready &&
                                    !g_ring_cursors_confirmed.load(std::memory_order_acquire) &&
                                    self != nullptr &&
                                    g_ring_buffer_field_offset >= 0;
    if (shouldProbeCursors) {
        std::memcpy(&probeRb, reinterpret_cast<uint8_t*>(self) + g_ring_buffer_field_offset, sizeof(probeRb));
        if (probeRb) {
            std::memcpy(&beforeA, probeRb + g_ring_fields.offIntA, sizeof(beforeA));
            std::memcpy(&beforeB, probeRb + g_ring_fields.offIntB, sizeof(beforeB));
        }
    }

    ++g_in_input_event;
    {
        auto eventGuard = MakeScopeExit([]() { --g_in_input_event; });
        g_orig_on_input_event(self, eventPtr, device, method);
    }

    if (shouldProbeCursors && probeRb) {
        int32_t afterA = 0;
        int32_t afterB = 0;
        std::memcpy(&afterA, probeRb + g_ring_fields.offIntA, sizeof(afterA));
        std::memcpy(&afterB, probeRb + g_ring_fields.offIntB, sizeof(afterB));

        const bool changedA = (afterA != beforeA);
        const bool changedB = (afterB != beforeB);
        if (changedA != changedB) {
            g_ring_fields.offWriteIndex = changedA ? g_ring_fields.offIntA : g_ring_fields.offIntB;
            g_ring_fields.offReadIndex = changedA ? g_ring_fields.offIntB : g_ring_fields.offIntA;
            g_ring_cursors_confirmed.store(true, std::memory_order_release);
            PerfFixLog("[OK] RingBuffer cursors dynamically confirmed on enqueue: array=+0x%X, write=+0x%X, read=+0x%X -> Layer 4 active",
                       g_ring_fields.offArray, g_ring_fields.offWriteIndex, g_ring_fields.offReadIndex);
        }
    }
}

void Hook_Physics_SyncTransforms(void* method) {
    if (g_cfg.enabled && g_cfg.fix_physics_raycast && g_in_input_update > 0) {
        if (IsGameplayCursorLocked()) {
            g_stat_sync_skipped.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        if (g_physics_synced_this_frame) {
            g_stat_sync_skipped.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        g_physics_synced_this_frame = true;
    }
    g_orig_sync_transforms(method);
}

int32_t Hook_Physics_RaycastNonAlloc4(const void* rayPtr,
                                      void* resultsArr,
                                      float maxDistance,
                                      int32_t layerMask,
                                      void* method) {
    if (g_cfg.enabled && g_cfg.fix_physics_raycast && g_in_input_update > 0) {
        if (IsGameplayCursorLocked()) {
            g_stat_raycast_skipped.fetch_add(1, std::memory_order_relaxed);
            return 0;
        }
    }
    return g_orig_raycast_non_alloc(rayPtr, resultsArr, maxDistance, layerMask, method);
}

Il2CppRay* Hook_Camera_ScreenPointToRay1(Il2CppRay* retBuf,
                                         void* self,
                                         const void* posVec3,
                                         void* method) {
    if (g_cfg.enabled && g_cfg.fix_physics_raycast && g_in_input_update > 0 && retBuf) {
        if (IsGameplayCursorLocked()) {
            std::memset(retBuf, 0, sizeof(Il2CppRay));
            g_stat_screen_to_ray_skipped.fetch_add(1, std::memory_order_relaxed);
            return retBuf;
        }
    }
    return g_orig_camera_screen_to_ray(retBuf, self, posVec3, method);
}

void Hook_Cursor_set_visible(uint8_t value, void* method) {
    if (g_cfg.enabled && g_cfg.fix_cursor_spam && g_orig_cursor_get_visible) {
        if (g_in_input_update == 0 && g_fn_app_get_is_focused) {
            g_cursor_guard.OnFocusSample(g_fn_app_get_is_focused(nullptr) ? 1 : 0);
        }
        const bool curVis = (g_orig_cursor_get_visible(nullptr) != 0);
        if (g_cursor_guard.ShouldSkipSetVisible(curVis, value != 0)) {
            g_stat_cursor_vis_skipped.fetch_add(1, std::memory_order_relaxed);
            return;
        }
    }
    if (g_cfg.log_hitch_ms > 0) {
        const int64_t t0 = QueryQpcNow();
        g_orig_cursor_set_visible(value, method);
        g_frame_cursor_qpc += (QueryQpcNow() - t0);
        ++g_frame_cursor_real_calls;
        return;
    }
    g_orig_cursor_set_visible(value, method);
}

void Hook_Cursor_set_lockState(int32_t value, void* method) {
    if (g_cursor_mode_locked_valid) {
        g_display_cache_locked = (value == g_cursor_mode_locked) ? 1 : 0;
    }
    if (g_cfg.enabled && g_cfg.fix_cursor_spam && g_orig_cursor_get_lock_state) {
        if (g_in_input_update == 0 && g_fn_app_get_is_focused) {
            g_cursor_guard.OnFocusSample(g_fn_app_get_is_focused(nullptr) ? 1 : 0);
        }
        const int32_t curLock = g_orig_cursor_get_lock_state(nullptr);
        if (g_cursor_guard.ShouldSkipSetLockState(curLock, value)) {
            g_stat_cursor_lock_skipped.fetch_add(1, std::memory_order_relaxed);
            return;
        }
    }
    if (g_cfg.log_hitch_ms > 0) {
        const int64_t t0 = QueryQpcNow();
        g_orig_cursor_set_lock_state(value, method);
        g_frame_cursor_qpc += (QueryQpcNow() - t0);
        ++g_frame_cursor_real_calls;
        return;
    }
    g_orig_cursor_set_lock_state(value, method);
}

void* Hook_Display_get_main(void* method) {
    if (g_cfg.enabled && g_cfg.cache_display_metrics &&
        g_display_cache_locked > 0 &&
        (g_in_input_event > 0 || g_in_input_update > 0)) {
        void* cached = g_cached_main_display.load(std::memory_order_relaxed);
        if (cached != nullptr) {
            g_stat_display_cached.fetch_add(1, std::memory_order_relaxed);
            return cached;
        }
    }
    void* val = g_orig_display_get_main(method);
    if (val != nullptr) {
        g_cached_main_display.store(val, std::memory_order_relaxed);
    }
    return val;
}

int32_t Hook_Display_get_systemWidth(void* self, void* method) {
    void* mainDisp = g_cached_main_display.load(std::memory_order_relaxed);
    const bool isMainDisplay = (mainDisp != nullptr && self == mainDisp);
    if (g_cfg.enabled && g_cfg.cache_display_metrics && isMainDisplay &&
        g_display_cache_locked > 0 &&
        (g_in_input_event > 0 || g_in_input_update > 0)) {
        const int32_t cached = g_cached_sys_w.load(std::memory_order_relaxed);
        if (cached > 0) {
            g_stat_display_cached.fetch_add(1, std::memory_order_relaxed);
            return cached;
        }
    }
    const int32_t val = g_orig_display_get_sys_width(self, method);
    if (val > 0 && (isMainDisplay || mainDisp == nullptr)) {
        if (mainDisp == nullptr && self != nullptr) {
            g_cached_main_display.store(self, std::memory_order_relaxed);
        }
        g_cached_sys_w.store(val, std::memory_order_relaxed);
    }
    return val;
}

int32_t Hook_Display_get_systemHeight(void* self, void* method) {
    void* mainDisp = g_cached_main_display.load(std::memory_order_relaxed);
    const bool isMainDisplay = (mainDisp != nullptr && self == mainDisp);
    if (g_cfg.enabled && g_cfg.cache_display_metrics && isMainDisplay &&
        g_display_cache_locked > 0 &&
        (g_in_input_event > 0 || g_in_input_update > 0)) {
        const int32_t cached = g_cached_sys_h.load(std::memory_order_relaxed);
        if (cached > 0) {
            g_stat_display_cached.fetch_add(1, std::memory_order_relaxed);
            return cached;
        }
    }
    const int32_t val = g_orig_display_get_sys_height(self, method);
    if (val > 0 && (isMainDisplay || mainDisp == nullptr)) {
        if (mainDisp == nullptr && self != nullptr) {
            g_cached_main_display.store(self, std::memory_order_relaxed);
        }
        g_cached_sys_h.store(val, std::memory_order_relaxed);
    }
    return val;
}

int32_t Hook_Screen_get_width(void* method) {
    if (g_cfg.enabled && g_cfg.cache_display_metrics &&
        g_display_cache_locked > 0 &&
        (g_in_input_event > 0 || g_in_input_update > 0)) {
        const int32_t cached = g_cached_screen_w.load(std::memory_order_relaxed);
        if (cached > 0) {
            g_stat_display_cached.fetch_add(1, std::memory_order_relaxed);
            return cached;
        }
    }
    const int32_t val = g_orig_screen_get_width(method);
    if (val > 0) g_cached_screen_w.store(val, std::memory_order_relaxed);
    return val;
}

int32_t Hook_Screen_get_height(void* method) {
    if (g_cfg.enabled && g_cfg.cache_display_metrics &&
        g_display_cache_locked > 0 &&
        (g_in_input_event > 0 || g_in_input_update > 0)) {
        const int32_t cached = g_cached_screen_h.load(std::memory_order_relaxed);
        if (cached > 0) {
            g_stat_display_cached.fetch_add(1, std::memory_order_relaxed);
            return cached;
        }
    }
    const int32_t val = g_orig_screen_get_height(method);
    if (val > 0) g_cached_screen_h.store(val, std::memory_order_relaxed);
    return val;
}

int32_t Hook_Application_get_platform(void* method) {
    if (g_cfg.enabled && g_cfg.cache_display_metrics &&
        g_display_cache_locked > 0 &&
        (g_in_input_event > 0 || g_in_input_update > 0)) {
        const int32_t cached = g_cached_platform.load(std::memory_order_relaxed);
        if (cached >= 0) {
            g_stat_platform_cached.fetch_add(1, std::memory_order_relaxed);
            return cached;
        }
    }
    const int32_t val = g_orig_app_get_platform(method);
    if (val >= 0) g_cached_platform.store(val, std::memory_order_relaxed);
    return val;
}

mousefix::Vec3* Hook_Transform_get_position(mousefix::Vec3* retBuf, void* self, void* method) {
    if (g_cfg.enabled && g_cfg.batch_gameplay_visuals && g_in_input_update > 0 && self && retBuf) {
        if (IsGameplayCursorLocked()) {
            mousefix::Vec3 cached{};
            if (g_visual_batch.TryGetWorldPos(self, cached)) {
                *retBuf = cached;
                g_stat_visual_batched.fetch_add(1, std::memory_order_relaxed);
                return retBuf;
            }
            // Ensure read-after-write coherence (e.g. SetGhostCursorPos calling get_position
            // immediately after set_localPosition on the same transform) without flushing
            // unrelated transforms/materials in the batch.
            g_visual_batch.FlushSingleLocalPos(
                self,
                [](void* tr, const mousefix::Vec3& pos, void* mtd) {
                    if (g_orig_transform_set_local_pos && IsUnityObjectAlive(tr)) {
                        g_orig_transform_set_local_pos(tr, &pos, mtd);
                    }
                });
            mousefix::Vec3* res = g_orig_transform_get_pos(retBuf, self, method);
            g_visual_batch.CacheCleanWorldPos(self, *retBuf);
            return res;
        }
        if (!g_visual_batch.Empty()) {
            FlushGameplayVisualBatch();
        }
    }
    return g_orig_transform_get_pos(retBuf, self, method);
}

mousefix::Vec3* Hook_Transform_get_localPosition(mousefix::Vec3* retBuf, void* self, void* method) {
    if (g_cfg.enabled && g_cfg.batch_gameplay_visuals && g_in_input_update > 0 && self && retBuf) {
        if (IsGameplayCursorLocked()) {
            mousefix::Vec3 cached{};
            if (g_visual_batch.TryGetLocalPos(self, cached)) {
                *retBuf = cached;
                g_stat_visual_batched.fetch_add(1, std::memory_order_relaxed);
                return retBuf;
            }
            mousefix::Vec3* res = g_orig_transform_get_local_pos(retBuf, self, method);
            g_visual_batch.CacheCleanLocalPos(self, *retBuf);
            return res;
        }
        if (!g_visual_batch.Empty()) {
            FlushGameplayVisualBatch();
        }
    }
    return g_orig_transform_get_local_pos(retBuf, self, method);
}

void Hook_Transform_set_localPosition(void* self, const mousefix::Vec3* value, void* method) {
    if (g_cfg.enabled && g_cfg.batch_gameplay_visuals && g_in_input_update > 0 && self && value) {
        if (IsGameplayCursorLocked()) {
            bool eliminated = false;
            if (g_visual_batch.DeferSetLocalPos(self, *value, eliminated, method)) {
                if (eliminated) {
                    g_stat_visual_batched.fetch_add(1, std::memory_order_relaxed);
                }
                return;
            }
        } else if (!g_visual_batch.Empty()) {
            FlushGameplayVisualBatch();
        }
    }
    g_orig_transform_set_local_pos(self, value, method);
}

void Hook_Material_SetFloat(void* self, int32_t nameId, float value, void* method) {
    if (g_cfg.enabled && g_cfg.batch_gameplay_visuals && g_in_input_update > 0 && self) {
        if (IsGameplayCursorLocked()) {
            bool eliminated = false;
            if (g_visual_batch.DeferSetMatFloat(self, nameId, value, eliminated, method)) {
                if (eliminated) {
                    g_stat_visual_batched.fetch_add(1, std::memory_order_relaxed);
                }
                return;
            }
        } else if (!g_visual_batch.Empty()) {
            FlushGameplayVisualBatch();
        }
    }
    g_orig_material_set_float(self, nameId, value, method);
}

void Hook_Material_SetTextureOffset(void* self, int32_t nameId, uint64_t vec2Packed, void* method) {
    if (g_cfg.enabled && g_cfg.batch_gameplay_visuals && g_in_input_update > 0 && self) {
        if (IsGameplayCursorLocked()) {
            bool eliminated = false;
            if (g_visual_batch.DeferSetMatTexOffset(self, nameId, vec2Packed, eliminated, method)) {
                if (eliminated) {
                    g_stat_visual_batched.fetch_add(1, std::memory_order_relaxed);
                }
                return;
            }
        } else if (!g_visual_batch.Empty()) {
            FlushGameplayVisualBatch();
        }
    }
    g_orig_material_set_tex_offset(self, nameId, vec2Packed, method);
}

void Hook_Material_set_color(void* self, const mousefix::Color4* value, void* method) {
    if (g_cfg.enabled && g_cfg.batch_gameplay_visuals && g_in_input_update > 0 && self && value) {
        if (IsGameplayCursorLocked()) {
            bool eliminated = false;
            if (g_visual_batch.DeferSetMatColor(self, *value, eliminated, method)) {
                if (eliminated) {
                    g_stat_visual_batched.fetch_add(1, std::memory_order_relaxed);
                }
                return;
            }
        } else if (!g_visual_batch.Empty()) {
            FlushGameplayVisualBatch();
        }
    }
    g_orig_material_set_color(self, value, method);
}

void* Hook_Component_get_transform(void* self, void* method) {
    if (g_cfg.enabled && g_cfg.batch_gameplay_visuals && g_in_input_update > 0 && self) {
        if (IsGameplayCursorLocked()) {
            void* cached = nullptr;
            if (g_visual_batch.TryGetComponentTransform(self, cached) && IsUnityObjectAlive(cached)) {
                g_stat_visual_batched.fetch_add(1, std::memory_order_relaxed);
                return cached;
            }
            void* res = g_orig_component_get_transform(self, method);
            if (res && IsUnityObjectAlive(res)) {
                g_visual_batch.CacheComponentTransform(self, res);
            }
            return res;
        }
    }
    return g_orig_component_get_transform(self, method);
}

mousefix::BgaOptions GetBgaOptions() {
    return {g_cfg.disable_reveal_frame_skipping, g_cfg.disable_bga_intro_frame_skipping,
            g_cfg.disable_dive_records_frame_skipping};
}

void EnsureVideoSkipOnDrop(void* videoPlayer) {
    if (!g_cfg.enabled || !g_cfg.optimize_video_player || !g_fn_vp_set_skip_on_drop ||
        !g_fn_component_get_game_object || !g_fn_game_object_get_scene || !g_fn_scene_get_name ||
        (g_scene_struct_size != 4 && g_scene_struct_size != 8) ||
        !g_fn_vp_get_clip || !g_fn_object_get_name || g_unity_obj_cached_ptr_offset < 0 || !IsUnityObjectAlive(videoPlayer)) {
        return;
    }

    // Use the player's owning scene, not the active scene (the game loads scenes additively).
    void* gameObject = g_fn_component_get_game_object(videoPlayer, nullptr);
    if (!IsUnityObjectAlive(gameObject)) return;
    const Il2CppString* sceneNameString = nullptr;
    if (g_scene_struct_size == 4) {
        Il2CppScene32 scene = reinterpret_cast<FnGameObjectGetScene32>(g_fn_game_object_get_scene)(gameObject, nullptr);
        sceneNameString = g_fn_scene_get_name(&scene, nullptr);
    } else {
        Il2CppScene64 scene = reinterpret_cast<FnGameObjectGetScene64>(g_fn_game_object_get_scene)(gameObject, nullptr);
        sceneNameString = g_fn_scene_get_name(&scene, nullptr);
    }
    void* clip = g_fn_vp_get_clip(videoPlayer, nullptr);
    const auto* clipNameString = IsUnityObjectAlive(clip) ? g_fn_object_get_name(clip, nullptr) : nullptr;
    const auto sceneName = g_il2cpp.ReadString(sceneNameString);
    const auto clipName = g_il2cpp.ReadString(clipNameString);
    const bool title = mousefix::ShouldDisableTitleFrameSkipping(g_cfg.disable_title_frame_skipping, sceneName, clipName);
    const auto bga = mousefix::SelectBgaExperiment(GetBgaOptions(), sceneName, clipName);
    if (bga != mousefix::BgaExperiment::None) {
        // A URL player can retain a clip reference. Do not write either value if
        // the actual source or looping mode cannot confirm the expected role.
        const bool expectLoop = bga == mousefix::BgaExperiment::RevealLoop || bga == mousefix::BgaExperiment::DiveRecordsLoop;
        if (!g_fn_vp_get_source || !g_fn_vp_get_looping ||
            g_fn_vp_get_source(videoPlayer, nullptr) != g_vp_clip_source ||
            g_fn_vp_get_looping(videoPlayer, nullptr) != static_cast<uint8_t>(expectLoop)) {
            return;
        }
    }
    if (title || bga != mousefix::BgaExperiment::None) {
        // Capability can differ before Prepare and Play. Never guess or force
        // a repair seek; a later Play can retry a previously unsupported write.
        if (!g_fn_vp_get_skip_on_drop || !g_fn_vp_can_set_skip_on_drop ||
            !g_fn_vp_get_skip_on_drop(videoPlayer, nullptr) || !g_fn_vp_can_set_skip_on_drop(videoPlayer, nullptr)) {
            return;
        }
        g_fn_vp_set_skip_on_drop(videoPlayer, 0, nullptr);
        const bool stillSkipping = g_fn_vp_get_skip_on_drop(videoPlayer, nullptr) != 0;
        const char* role = title ? "title" :
                           bga == mousefix::BgaExperiment::DiveRecordsLoop ? "Dive Records loop" :
                           bga == mousefix::BgaExperiment::Intro ? "BGA intro" : "reveal loop";
        PerfFixLog(stillSkipping ? "[WARN] Layer 7A: %s skipOnDrop still true after request."
                                 : "[OK] Layer 7A: %s skipOnDrop true -> false (immediate readback).", role);
        return;
    }
    if (!mousefix::CanForceVideoSkipOnDrop(sceneName, clipName)) {
        return;
    }
    if (!g_fn_vp_get_skip_on_drop || g_fn_vp_get_skip_on_drop(videoPlayer, nullptr) == 0) {
        g_fn_vp_set_skip_on_drop(videoPlayer, 1, nullptr);
    }
}

void Hook_VideoPlayer_set_targetTexture(void* self, void* rt, void* method) {
    if (g_cfg.enabled && g_cfg.optimize_video_player && rt && IsUnityObjectAlive(rt) &&
        (g_cfg.video_rt_cap_to_screen || g_cfg.video_rt_max_height > 0) &&
        g_fn_rt_get_width && g_fn_rt_get_height &&
        g_fn_rt_set_width && g_fn_rt_set_height && g_fn_rt_release) {
        const int32_t srcW = g_fn_rt_get_width(rt, nullptr);
        const int32_t srcH = g_fn_rt_get_height(rt, nullptr);
        int32_t screenW = g_orig_screen_get_width ? g_orig_screen_get_width(nullptr) : g_cached_screen_w.load(std::memory_order_relaxed);
        int32_t screenH = g_orig_screen_get_height ? g_orig_screen_get_height(nullptr) : g_cached_screen_h.load(std::memory_order_relaxed);
        int32_t newW = srcW;
        int32_t newH = srcH;
        if (mousefix::ComputeCappedVideoDimensions(srcW, srcH, screenW, screenH,
                                                   g_cfg.video_rt_cap_to_screen,
                                                   g_cfg.video_rt_max_height,
                                                   newW, newH)) {
            g_fn_rt_release(rt, nullptr);
            g_fn_rt_set_width(rt, newW, nullptr);
            g_fn_rt_set_height(rt, newH, nullptr);
            g_stat_video_rts_capped.fetch_add(1, std::memory_order_relaxed);
            PerfFixLog("[INFO] Layer 7A: capped VideoPlayer RenderTexture %dx%d -> %dx%d (screen=%dx%d, maxH=%d)",
                       srcW, srcH, newW, newH, screenW, screenH, g_cfg.video_rt_max_height);
        }
    }
    g_orig_vp_set_target_texture(self, rt, method);
}

void Hook_VideoPlayer_Prepare(void* self, void* method) {
    EnsureVideoSkipOnDrop(self);
    g_orig_vp_prepare(self, method);
}

void Hook_VideoPlayer_Play(void* self, void* method) {
    EnsureVideoSkipOnDrop(self);
    g_orig_vp_play(self, method);
}

void Hook_RuntimeRendererFeaturesAccess_SetBlur(void* self,
                                                int32_t layerIndex,
                                                float blurAmount,
                                                uint8_t isHigherResolution,
                                                void* method) {
    if (g_cfg.enabled && g_cfg.reduce_post_process_blur && isHigherResolution != 0) {
        isHigherResolution = 0;
        g_stat_blur_hq_downgraded.fetch_add(1, std::memory_order_relaxed);
    }
    g_orig_set_blur(self, layerIndex, blurAmount, isHigherResolution, method);
}

void RunRtLeakCleanupHook(void* self,
                          const mousefix::RenderTextureFieldList& fields,
                          FnVoidSelf origFn,
                          void* method,
                          const char* label) {
    if (!g_cfg.enabled || !g_cfg.fix_rt_leak || !self || !fields.IsValid() || !g_fn_unity_obj_destroy) {
        origFn(self, method);
        return;
    }

    const mousefix::RenderTextureSnapshot snap = mousefix::CaptureRenderTextureFields(self, fields);
    origFn(self, method);

    const size_t destroyed = mousefix::DestroyLeakedRenderTextures(
        self,
        snap,
        [](void* rt) { return IsUnityObjectAlive(rt); },
        [](void* rt) { g_fn_unity_obj_destroy(rt, nullptr); });

    if (destroyed > 0) {
        g_stat_rts_destroyed.fetch_add(destroyed, std::memory_order_relaxed);
        const uint64_t prevTotal = g_stat_rts_destroyed_total.fetch_add(destroyed, std::memory_order_relaxed);
        if (prevTotal == 0) {
            PerfFixLog("[OK] Layer 8 active: destroyed %zu leaked native RenderTexture(s) in %s",
                       destroyed, label);
        }
    }
}

void Hook_C2DVideoPlayer_OnDestroy(void* self, void* method) {
    RunRtLeakCleanupHook(self, g_c2d_vp_rt_fields, g_orig_c2d_vp_ondestroy, method, "C2DVideoPlayer.OnDestroy");
}

void Hook_GenericMeshVideoPlayer_OnDestroy(void* self, void* method) {
    RunRtLeakCleanupHook(self, g_mesh_vp_rt_fields, g_orig_mesh_vp_ondestroy, method, "GenericMeshVideoPlayer.OnDestroy");
}

void Hook_JudgementLineMeshEffect_OnDisable(void* self, void* method) {
    RunRtLeakCleanupHook(self, g_judgeline_rt_fields, g_orig_judgeline_ondisable, method, "JudgementLineMeshEffect.OnDisable");
}

int32_t Hook_FmodSystem_setDSPBufferSize(void* selfPtr,
                                         uint32_t bufferLength,
                                         int32_t numBuffers,
                                         void* method) {
    uint32_t effLen = bufferLength;
    int32_t effNum = numBuffers;
    if (g_cfg.enabled) {
        if (g_cfg.fmod_dsp_buffer_length > 0) {
            effLen = static_cast<uint32_t>(mousefix::ClampFmodDspBufferLength(g_cfg.fmod_dsp_buffer_length));
        }
        if (g_cfg.fmod_dsp_num_buffers > 0) {
            effNum = mousefix::ClampFmodDspNumBuffers(g_cfg.fmod_dsp_num_buffers);
        }
    }
    if (effLen != bufferLength || effNum != numBuffers) {
        PerfFixLog("[OK] Layer 9: FMOD.System.setDSPBufferSize overridden: %ux%d -> %ux%d",
                   bufferLength, numBuffers, effLen, effNum);
    } else {
        PerfFixLog("[INFO] Layer 9: FMOD.System.setDSPBufferSize called (%ux%d, vanilla preserved)",
                   bufferLength, numBuffers);
    }
    return g_orig_fmod_set_dsp_buffer(selfPtr, effLen, effNum, method);
}

bool FmodInitTraceRequested() {
    wchar_t value[2] = {};
    return GetEnvironmentVariableW(L"INFALSUS_PERFPATCH_FMOD_TRACE", value, 2) == 1 && value[0] == L'1';
}

// These hooks observe the game's FMOD.System wrappers, not the driver or mixer thread.
// Do not make extra FMOD calls: even a driver query can change enumeration state.
struct FmodInitTrace {
    const char* api;
    const DWORD thread = GetCurrentThreadId();
    const ULONGLONG start = GetTickCount64();

    unsigned long long ElapsedMs() const {
        return static_cast<unsigned long long>(GetTickCount64() - start);
    }
};

using FnFmodGetNumDrivers = int32_t (*)(void*, int32_t*, void*);
using FnFmodGetDriverInfo = int32_t (*)(void*, int32_t, void*, int32_t, void*, int32_t*, int32_t*, int32_t*, void*);
using FnFmodSetOutput = int32_t (*)(void*, int32_t, void*);
using FnFmodSetDriver = int32_t (*)(void*, int32_t, void*);
using FnFmodSetSoftwareFormat = int32_t (*)(void*, int32_t, int32_t, int32_t, void*);
using FnFmodGetDspBufferSize = int32_t (*)(void*, uint32_t*, int32_t*, void*);
using FnFmodInit = int32_t (*)(void*, int32_t, uint32_t, void*, void*);
using FnFmodRelease = int32_t (*)(void*, void*);
using FnFmodSetCallbackRaw = int32_t (*)(void*, void*, uint32_t, void*);
using FnFmodUpdate = int32_t (*)(void*, void*);

using FnPlayerPrefsGetString = Il2CppString* (*)(Il2CppString*, Il2CppString*, const MethodInfo*);
using FnPlayerPrefsSetString = void (*)(Il2CppString*, Il2CppString*, const MethodInfo*);
using FnPlayerPrefsGetInt = int32_t (*)(Il2CppString*, int32_t, const MethodInfo*);

using FnNativeFmodSystemCallback = int32_t (*)(void* system, uint32_t type, void* cmd1, void* cmd2, void* userData);
using FnNativeFmodGetOutput = int32_t (*)(void* system, int32_t* output);
using FnNativeFmodGetDriver = int32_t (*)(void* system, int32_t* driver);
using FnNativeFmodGetNumDrivers = int32_t (*)(void* system, int32_t* numDrivers);
using FnNativeFmodGetDriverInfo = int32_t (*)(void* system,
                                              int32_t id,
                                              char* name,
                                              int32_t nameLen,
                                              mousefix::FmodGuid* guid,
                                              int32_t* systemRate,
                                              int32_t* speakerMode,
                                              int32_t* speakerModeChannels);
using FnNativeFmodSetDriver = int32_t (*)(void* system, int32_t driver);

FnFmodGetNumDrivers g_orig_fmod_get_num_drivers = nullptr;
FnFmodGetDriverInfo g_orig_fmod_get_driver_info = nullptr;
FnFmodSetOutput g_orig_fmod_set_output = nullptr;
FnFmodSetDriver g_orig_fmod_set_driver = nullptr;
FnFmodSetSoftwareFormat g_orig_fmod_set_software_format = nullptr;
FnFmodGetDspBufferSize g_orig_fmod_get_dsp_buffer = nullptr;
FnFmodInit g_orig_fmod_init = nullptr;
FnFmodRelease g_orig_fmod_release = nullptr;
FnFmodSetCallbackRaw g_orig_fmod_set_callback_raw = nullptr;
FnFmodUpdate g_orig_fmod_update = nullptr;

FnPlayerPrefsGetString g_orig_playerprefs_get_string = nullptr;
FnPlayerPrefsSetString g_orig_playerprefs_set_string = nullptr;
FnPlayerPrefsGetInt g_fn_playerprefs_get_int = nullptr;

bool g_fmod_init_trace_enabled = false;

// Layer 12: FMOD WASAPI audio device sync & optional auto-follow state
std::mutex g_fmod_sync_mutex;
mousefix::FmodDeviceSyncState g_fmod_device_sync;
std::atomic<bool> g_fmod_sync_initialized_atomic{false};
std::atomic<uint32_t> g_fmod_cb_event_mask{0};
std::atomic<uint64_t> g_fmod_cb_event_tick_ms{0};
std::atomic<bool> g_fmod_sync_has_pending_atomic{false};
std::atomic<FnNativeFmodSystemCallback> g_wrapped_fmod_sys_cb{nullptr};
FnNativeFmodSystemCallback g_orig_native_fmod_sys_cb = nullptr;
void* g_hooked_native_fmod_cb_target = nullptr;

struct NativeFmodApi {
    FnNativeFmodGetOutput getOutput = nullptr;
    FnNativeFmodGetDriver getDriver = nullptr;
    FnNativeFmodGetNumDrivers getNumDrivers = nullptr;
    FnNativeFmodGetDriverInfo getDriverInfo = nullptr;
    FnNativeFmodSetDriver setDriver = nullptr;

    bool IsReady() const {
        return getOutput && getDriver && getNumDrivers && getDriverInfo && setDriver;
    }
};

NativeFmodApi g_native_fmod_api{};

bool EnsureNativeFmodApiLoaded() {
    if (g_native_fmod_api.IsReady()) return true;
    HMODULE fmodMod = GetModuleHandleW(L"fmodstudio.dll");
    if (!fmodMod) fmodMod = GetModuleHandleW(L"fmodstudioL.dll");
    if (!fmodMod) return false;

    g_native_fmod_api.getOutput = reinterpret_cast<FnNativeFmodGetOutput>(
        GetProcAddress(fmodMod, "FMOD_System_GetOutput"));
    g_native_fmod_api.getDriver = reinterpret_cast<FnNativeFmodGetDriver>(
        GetProcAddress(fmodMod, "FMOD_System_GetDriver"));
    g_native_fmod_api.getNumDrivers = reinterpret_cast<FnNativeFmodGetNumDrivers>(
        GetProcAddress(fmodMod, "FMOD_System_GetNumDrivers"));
    g_native_fmod_api.getDriverInfo = reinterpret_cast<FnNativeFmodGetDriverInfo>(
        GetProcAddress(fmodMod, "FMOD_System_GetDriverInfo"));
    g_native_fmod_api.setDriver = reinterpret_cast<FnNativeFmodSetDriver>(
        GetProcAddress(fmodMod, "FMOD_System_SetDriver"));
    return g_native_fmod_api.IsReady();
}

void* ExtractFmodSystemHandle(void* selfPtr) {
    if (!selfPtr) return nullptr;
    return *reinterpret_cast<void* const*>(selfPtr);
}

bool QueryFmodDriverSnapshot(void* rawSys,
                             int32_t& outOutputType,
                             int32_t& outCurDriver,
                             mousefix::FmodGuid& outCurGuid,
                             std::string& outCurName,
                             std::vector<mousefix::FmodDriverEntry>& outDrivers) {
    outOutputType = 0;
    outCurDriver = -1;
    outCurGuid = {};
    outCurName.clear();
    outDrivers.clear();

    if (!rawSys || !EnsureNativeFmodApiLoaded()) return false;
    if (g_native_fmod_api.getOutput(rawSys, &outOutputType) != 0) return false;
    if (outOutputType != mousefix::kFmodOutputTypeWasapi) return true;

    int32_t numDrivers = 0;
    if (g_native_fmod_api.getNumDrivers(rawSys, &numDrivers) != 0 || numDrivers <= 0) {
        return true;
    }
    if (numDrivers > 64) numDrivers = 64;

    if (g_native_fmod_api.getDriver(rawSys, &outCurDriver) != 0) {
        outCurDriver = -1;
    }

    outDrivers.reserve(static_cast<size_t>(numDrivers));
    for (int32_t i = 0; i < numDrivers; ++i) {
        char nameBuf[256]{};
        mousefix::FmodGuid guid{};
        int32_t rate = 0;
        int32_t mode = 0;
        int32_t ch = 0;
        if (g_native_fmod_api.getDriverInfo(rawSys, i, nameBuf, sizeof(nameBuf), &guid, &rate, &mode, &ch) == 0) {
            nameBuf[sizeof(nameBuf) - 1] = '\0';
            mousefix::FmodDriverEntry entry{};
            entry.index = i;
            entry.guid = guid;
            entry.name = nameBuf;
            if (i == outCurDriver) {
                outCurGuid = guid;
                outCurName = nameBuf;
            }
            outDrivers.push_back(std::move(entry));
        }
    }
    return true;
}

const char* SwitchReasonLabel(mousefix::FmodSwitchReason r) {
    switch (r) {
        case mousefix::FmodSwitchReason::AutoFollowDefault: return "auto-follow Windows default";
        case mousefix::FmodSwitchReason::LateAttachDefault: return "late-attach Windows default sync";
        case mousefix::FmodSwitchReason::ReconnectRecovery: return "preferred device reconnected";
        default: return "device sync";
    }
}

void LatchFmodDeviceCallbackEvent(uint32_t type) {
    const uint32_t devBits = type & mousefix::kFmodCallbackDeviceEventsMask;
    if (devBits != 0) {
        g_fmod_cb_event_mask.fetch_or(devBits, std::memory_order_release);
        g_fmod_cb_event_tick_ms.store(GetTickCount64(), std::memory_order_release);
    }
}

int32_t Hook_NativeFmodSystemCallback(void* system, uint32_t type, void* cmd1, void* cmd2, void* userData) {
    int32_t res = g_orig_native_fmod_sys_cb ? g_orig_native_fmod_sys_cb(system, type, cmd1, cmd2, userData) : 0;
    LatchFmodDeviceCallbackEvent(type);
    return res;
}

int32_t FmodSystemCallbackWrapper(void* system, uint32_t type, void* cmd1, void* cmd2, void* userData) {
    FnNativeFmodSystemCallback orig = g_wrapped_fmod_sys_cb.load(std::memory_order_acquire);
    int32_t res = orig ? orig(system, type, cmd1, cmd2, userData) : 0;
    LatchFmodDeviceCallbackEvent(type);
    return res;
}

int32_t Hook_FmodGetNumDrivers(void* self, int32_t* count, void* method) {
    const FmodInitTrace trace{"getNumDrivers"};
    PerfFixLog("[FMOD trace] tid=%lu %s enter", trace.thread, trace.api);
    const int32_t result = g_orig_fmod_get_num_drivers(self, count, method);
    if (result == 0 && count) {
        PerfFixLog("[FMOD trace] tid=%lu %s exit result=%d count=%d elapsed_ms=%llu",
                   trace.thread, trace.api, result, *count, trace.ElapsedMs());
    } else {
        PerfFixLog("[FMOD trace] tid=%lu %s exit result=%d elapsed_ms=%llu",
                   trace.thread, trace.api, result, trace.ElapsedMs());
    }
    return result;
}

int32_t Hook_FmodGetDriverInfo(void* self, int32_t id, void* name, int32_t nameLen,
                               void* guid, int32_t* rate, int32_t* mode, int32_t* channels, void* method) {
    const bool traceEnabled = g_fmod_init_trace_enabled;
    const FmodInitTrace trace{"getDriverInfo"};
    if (traceEnabled) {
        PerfFixLog("[FMOD trace] tid=%lu %s enter id=%d", trace.thread, trace.api, id);
    }
    const int32_t result = g_orig_fmod_get_driver_info(self, id, name, nameLen, guid, rate, mode, channels, method);
    const int32_t reportedRate = (result == 0 && rate) ? *rate : 0;
    if (g_cfg.enabled && rate && mousefix::ClampFmodReportedSampleRate(result, *rate)) {
        PerfFixLog("[FMOD compatibility] driver_index=%d reported_rate_hz=%d game_rate_hz=%d (capped at FMOD 192 kHz limit)",
                   id, reportedRate, *rate);
    }
    if (traceEnabled) {
        if (result == 0 && rate && mode && channels) {
            PerfFixLog("[FMOD trace] tid=%lu %s exit id=%d result=%d reported_rate_hz=%d game_rate_hz=%d speaker_mode=%d channels=%d elapsed_ms=%llu",
                       trace.thread, trace.api, id, result, reportedRate, *rate, *mode, *channels, trace.ElapsedMs());
        } else {
            PerfFixLog("[FMOD trace] tid=%lu %s exit id=%d result=%d elapsed_ms=%llu",
                       trace.thread, trace.api, id, result, trace.ElapsedMs());
        }
    }
    return result;
}

int32_t Hook_FmodSetOutput(void* self, int32_t output, void* method) {
    const bool traceEnabled = g_fmod_init_trace_enabled;
    const FmodInitTrace trace{"setOutput"};
    if (traceEnabled) {
        PerfFixLog("[FMOD trace] tid=%lu %s enter output_type=%d", trace.thread, trace.api, output);
    }
    const int32_t result = g_orig_fmod_set_output(self, output, method);
    if (result == 0) {
        std::lock_guard<std::mutex> lk(g_fmod_sync_mutex);
        g_fmod_device_sync.OnSetOutput(output);
    }
    if (traceEnabled) {
        PerfFixLog("[FMOD trace] tid=%lu %s exit output_type=%d result=%d elapsed_ms=%llu",
                   trace.thread, trace.api, output, result, trace.ElapsedMs());
    }
    return result;
}

int32_t Hook_FmodSetDriver(void* self, int32_t driver, void* method) {
    const bool traceEnabled = g_fmod_init_trace_enabled;
    const FmodInitTrace trace{"setDriver"};
    if (traceEnabled) {
        PerfFixLog("[FMOD trace] tid=%lu %s enter driver_index=%d", trace.thread, trace.api, driver);
    }
    const int32_t result = g_orig_fmod_set_driver(self, driver, method);
    if (traceEnabled) {
        PerfFixLog("[FMOD trace] tid=%lu %s exit driver_index=%d result=%d elapsed_ms=%llu",
                   trace.thread, trace.api, driver, result, trace.ElapsedMs());
    }
    return result;
}

int32_t Hook_FmodSetSoftwareFormat(void* self, int32_t rate, int32_t mode, int32_t rawSpeakers, void* method) {
    const FmodInitTrace trace{"setSoftwareFormat"};
    PerfFixLog("[FMOD trace] tid=%lu %s enter requested_rate_hz=%d speaker_mode=%d raw_speakers=%d",
               trace.thread, trace.api, rate, mode, rawSpeakers);
    const int32_t result = g_orig_fmod_set_software_format(self, rate, mode, rawSpeakers, method);
    PerfFixLog("[FMOD trace] tid=%lu %s exit requested_rate_hz=%d result=%d elapsed_ms=%llu",
               trace.thread, trace.api, rate, result, trace.ElapsedMs());
    return result;
}

int32_t Hook_FmodGetDspBufferSize(void* self, uint32_t* length, int32_t* count, void* method) {
    const FmodInitTrace trace{"getDSPBufferSize"};
    PerfFixLog("[FMOD trace] tid=%lu %s enter", trace.thread, trace.api);
    const int32_t result = g_orig_fmod_get_dsp_buffer(self, length, count, method);
    if (result == 0 && length && count) {
        PerfFixLog("[FMOD trace] tid=%lu %s exit result=%d buffer=%ux%d elapsed_ms=%llu",
                   trace.thread, trace.api, result, *length, *count, trace.ElapsedMs());
    } else {
        PerfFixLog("[FMOD trace] tid=%lu %s exit result=%d elapsed_ms=%llu",
                   trace.thread, trace.api, result, trace.ElapsedMs());
    }
    return result;
}

int32_t Hook_FmodInit(void* self, int32_t maxChannels, uint32_t flags, void* extraDriverData, void* method) {
    const bool traceEnabled = g_fmod_init_trace_enabled;
    const FmodInitTrace trace{"init"};
    if (traceEnabled) {
        PerfFixLog("[FMOD trace] tid=%lu %s enter max_channels=%d flags=0x%x",
                   trace.thread, trace.api, maxChannels, flags);
    }
    const int32_t result = g_orig_fmod_init(self, maxChannels, flags, extraDriverData, method);
    if (result == 0) {
        void* rawSys = ExtractFmodSystemHandle(self);
        int32_t outType = 0;
        int32_t curDriver = -1;
        mousefix::FmodGuid curGuid{};
        std::string curName;
        std::vector<mousefix::FmodDriverEntry> drivers;
        if (QueryFmodDriverSnapshot(rawSys, outType, curDriver, curGuid, curName, drivers)) {
            std::lock_guard<std::mutex> lk(g_fmod_sync_mutex);
            g_fmod_device_sync.OnSystemInitialized(outType, curDriver, curGuid);
            g_fmod_sync_initialized_atomic.store(true, std::memory_order_release);
            g_fmod_sync_has_pending_atomic.store(false, std::memory_order_release);
            if (outType == mousefix::kFmodOutputTypeWasapi) {
                PerfFixLog("[INFO] Layer 12: FMOD WASAPI initialized on driver[%d] '%s' (%s), pinned_non_default=%d",
                           curDriver,
                           curName.c_str(),
                           mousefix::FormatFmodGuid(curGuid).c_str(),
                           g_fmod_device_sync.IsUserPinnedNonDefault() ? 1 : 0);
            } else {
                PerfFixLog("[INFO] Layer 12: FMOD initialized with output_type=%d (non-WASAPI, Layer 12 passive)",
                           outType);
            }
        }
    }
    if (traceEnabled) {
        PerfFixLog("[FMOD trace] tid=%lu %s exit result=%d elapsed_ms=%llu",
                   trace.thread, trace.api, result, trace.ElapsedMs());
    }
    return result;
}

int32_t Hook_FmodRelease(void* self, void* method) {
    {
        std::lock_guard<std::mutex> lk(g_fmod_sync_mutex);
        g_fmod_device_sync.OnSystemReleased();
        g_fmod_sync_initialized_atomic.store(false, std::memory_order_release);
        g_fmod_sync_has_pending_atomic.store(false, std::memory_order_release);
        g_fmod_cb_event_mask.store(0, std::memory_order_release);
    }
    return g_orig_fmod_release(self, method);
}

int32_t Hook_FmodSetCallbackRaw(void* self, void* callback, uint32_t callbackMask, void* method) {
    if (!callback || callbackMask == 0) {
        g_wrapped_fmod_sys_cb.store(nullptr, std::memory_order_release);
        return g_orig_fmod_set_callback_raw(self, callback, callbackMask, method);
    }

    if ((callbackMask & mousefix::kFmodCallbackDeviceEventsMask) != 0 &&
        callback != g_hooked_native_fmod_cb_target) {
        g_wrapped_fmod_sys_cb.store(reinterpret_cast<FnNativeFmodSystemCallback>(callback),
                                    std::memory_order_release);
        return g_orig_fmod_set_callback_raw(self,
                                            reinterpret_cast<void*>(&FmodSystemCallbackWrapper),
                                            callbackMask,
                                            method);
    }

    return g_orig_fmod_set_callback_raw(self, callback, callbackMask, method);
}

void ExecuteFmodDeviceSwitchAction(void* rawSys,
                                   const mousefix::FmodDeviceAction& action,
                                   const std::vector<mousefix::FmodDriverEntry>& drivers,
                                   uint64_t nowMs) {
    if (action.kind == mousefix::FmodDeviceActionKind::SyncPrefsOnly) {
        g_stat_fmod_prefs_synced.fetch_add(1, std::memory_order_relaxed);
        PerfFixLog("[OK] Layer 12A: FMOD WASAPI fallback detected -> synced active GUID %s for Settings UI",
                   mousefix::FormatFmodGuid(action.target_guid).c_str());
        return;
    }
    if (action.kind != mousefix::FmodDeviceActionKind::SwitchToDriver) {
        return;
    }

    const int32_t setRes = g_native_fmod_api.setDriver(rawSys, action.target_driver_index);
    if (setRes == 0) {
        std::string targetName;
        for (const auto& d : drivers) {
            if (d.index == action.target_driver_index) {
                targetName = d.name;
                break;
            }
        }
        {
            std::lock_guard<std::mutex> lk(g_fmod_sync_mutex);
            g_fmod_device_sync.OnHotSwitchSucceeded(action.target_driver_index, action.target_guid, action.reason);
            g_fmod_sync_has_pending_atomic.store(false, std::memory_order_release);
        }
        g_stat_fmod_device_switches.fetch_add(1, std::memory_order_relaxed);
        PerfFixLog("[OK] Layer 12: Hot-switched FMOD WASAPI -> driver[%d] '%s' (%s) [%s]",
                   action.target_driver_index,
                   targetName.c_str(),
                   mousefix::FormatFmodGuid(action.target_guid).c_str(),
                   SwitchReasonLabel(action.reason));
    } else {
        bool retryScheduled = false;
        {
            std::lock_guard<std::mutex> lk(g_fmod_sync_mutex);
            retryScheduled = g_fmod_device_sync.OnHotSwitchFailed(nowMs);
            g_fmod_sync_has_pending_atomic.store(retryScheduled, std::memory_order_release);
        }
        PerfFixLog("[WARN] Layer 12: FMOD_System_SetDriver(%d) returned %d [%s]%s",
                   action.target_driver_index,
                   setRes,
                   SwitchReasonLabel(action.reason),
                   retryScheduled ? " (will retry after backoff)" : " (retry cap reached)");
    }
}

int64_t Hook_IfappTimeNativeNowTicks() {
    if (g_cfg.enabled && g_cfg.fix_fmod_spin_thread) {
        const int64_t freq = g_qpc_freq_hz.load(std::memory_order_relaxed);
        const uint32_t tid = GetCurrentThreadId();
        if (tid == g_fmod_spin_pacer.TrackedTid() && freq > 0) {
            LARGE_INTEGER now{};
            QueryPerformanceCounter(&now);
            const uint32_t sleepMs = g_fmod_spin_pacer.ComputeSleepMs(tid, now.QuadPart, freq);
            if (sleepMs > 0) {
                if (g_fn_nt_delay_execution) {
                    LARGE_INTEGER rel{};
                    rel.QuadPart = -10000LL * static_cast<int64_t>(sleepMs);
                    g_fn_nt_delay_execution(FALSE, &rel);
                } else {
                    Sleep(sleepMs);
                }
            }
        }
    }
    return g_orig_ifapp_now_ticks();
}

void EnsureIfappTimeNativeHooked(bool enableImmediately) {
    int expected = 0;
    if (!g_fmod_spin_hook_state.compare_exchange_strong(expected, 1, std::memory_order_acq_rel)) {
        return;
    }
    if (!g_fn_nt_delay_execution) {
        if (HMODULE ntdll = GetModuleHandleW(L"ntdll.dll")) {
            g_fn_nt_delay_execution = reinterpret_cast<FnNtDelayExecution>(
                GetProcAddress(ntdll, "NtDelayExecution"));
        }
    }
    HMODULE timeMod = GetModuleHandleW(L"ifapp_time_native.dll");
    if (!timeMod) {
        // DLL not loaded yet; allow lazy retry once FMOD-UpdateThread runs.
        g_fmod_spin_hook_state.store(0, std::memory_order_release);
        return;
    }
    void* target = reinterpret_cast<void*>(GetProcAddress(timeMod, "ifapp_time_native_now_ticks"));
    if (!target) {
        g_fmod_spin_hook_state.store(-1, std::memory_order_release);
        PerfFixLog("[WARN] Layer 13: ifapp_time_native_now_ticks export not found.");
        return;
    }
    MH_STATUS cr = MH_CreateHook(target,
                                 reinterpret_cast<void*>(&Hook_IfappTimeNativeNowTicks),
                                 reinterpret_cast<void**>(&g_orig_ifapp_now_ticks));
    if (cr != MH_OK) {
        g_fmod_spin_hook_state.store(-1, std::memory_order_release);
        PerfFixLog("[WARN] Layer 13: MH_CreateHook(ifapp_time_native_now_ticks) failed: %d", static_cast<int>(cr));
        return;
    }
    if (enableImmediately) {
        MH_STATUS en = MH_EnableHook(target);
        if (en != MH_OK) {
            g_fmod_spin_hook_state.store(-1, std::memory_order_release);
            PerfFixLog("[WARN] Layer 13: MH_EnableHook(ifapp_time_native_now_ticks) failed: %d", static_cast<int>(en));
            return;
        }
    }
    g_fmod_spin_hook_state.store(2, std::memory_order_release);
    PerfFixLog("[OK] Layer 13 active: hooked ifapp_time_native.dll!ifapp_time_native_now_ticks (FMOD 120 Hz spin pacer, ntDelay=%d)",
               g_fn_nt_delay_execution ? 1 : 0);
}

int32_t Hook_FmodUpdate(void* self, void* method) {
    const int32_t result = g_orig_fmod_update(self, method);
    if (g_cfg.enabled && g_cfg.fix_fmod_spin_thread) {
        if (g_fmod_spin_hook_state.load(std::memory_order_acquire) == 0) {
            EnsureIfappTimeNativeHooked(true);
        }
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        g_fmod_spin_pacer.OnFmodUpdateComplete(GetCurrentThreadId(), now.QuadPart);
    }
    if (!g_cfg.enabled ||
        (!g_cfg.fix_fmod_audio_device_sync && !g_cfg.fmod_auto_follow_default_device)) {
        return result;
    }

    // Lock-free hot path: 0 overhead on 99.9999% of audio servicing ticks.
    const bool alreadyInit = g_fmod_sync_initialized_atomic.load(std::memory_order_acquire);
    const uint32_t latchedEvents = g_fmod_cb_event_mask.load(std::memory_order_acquire);
    const bool hasPending = g_fmod_sync_has_pending_atomic.load(std::memory_order_acquire);
    if (alreadyInit && latchedEvents == 0 && !hasPending) {
        return result;
    }

    void* rawSys = ExtractFmodSystemHandle(self);
    if (!rawSys || !EnsureNativeFmodApiLoaded()) {
        return result;
    }

    const uint64_t nowMs = GetTickCount64();

    // Handle BepInEx 6 / late-attach where FMOD.System.init ran before our hooks were installed.
    if (!alreadyInit) {
        int32_t outType = 0;
        int32_t curDriver = -1;
        mousefix::FmodGuid curGuid{};
        std::string curName;
        std::vector<mousefix::FmodDriverEntry> drivers;
        if (QueryFmodDriverSnapshot(rawSys, outType, curDriver, curGuid, curName, drivers)) {
            mousefix::FmodDeviceAction lateAction{};
            {
                std::lock_guard<std::mutex> lk(g_fmod_sync_mutex);
                if (!g_fmod_device_sync.IsInitialized()) {
                    lateAction = g_fmod_device_sync.OnLateAttachObserved(
                        outType,
                        curDriver,
                        curGuid,
                        g_cfg.fmod_auto_follow_default_device,
                        drivers);
                    g_fmod_sync_initialized_atomic.store(true, std::memory_order_release);
                    if (outType == mousefix::kFmodOutputTypeWasapi) {
                        PerfFixLog("[INFO] Layer 12: Late-attached to live FMOD WASAPI driver[%d] '%s' (%s)",
                                   curDriver,
                                   curName.c_str(),
                                   mousefix::FormatFmodGuid(curGuid).c_str());
                    }
                }
            }
            if (lateAction.kind != mousefix::FmodDeviceActionKind::None) {
                ExecuteFmodDeviceSwitchAction(rawSys, lateAction, drivers, nowMs);
            }
        }
        return result;
    }

    // Drain any new callback events into the state machine.
    if (latchedEvents != 0) {
        const uint32_t drained = g_fmod_cb_event_mask.exchange(0, std::memory_order_acq_rel);
        const uint64_t evtTick = g_fmod_cb_event_tick_ms.load(std::memory_order_acquire);
        if (drained != 0) {
            std::lock_guard<std::mutex> lk(g_fmod_sync_mutex);
            g_fmod_device_sync.OnDeviceCallbackEvent(drained, evtTick ? evtTick : nowMs);
            g_fmod_sync_has_pending_atomic.store(g_fmod_device_sync.PendingEventFlags() != 0,
                                                 std::memory_order_release);
        }
    }

    bool readyToEval = false;
    {
        std::lock_guard<std::mutex> lk(g_fmod_sync_mutex);
        readyToEval = g_fmod_device_sync.ShouldProcessPendingEvent(nowMs);
    }
    if (!readyToEval) {
        return result;
    }

    int32_t outType = 0;
    int32_t curDriver = -1;
    mousefix::FmodGuid curGuid{};
    std::string curName;
    std::vector<mousefix::FmodDriverEntry> drivers;
    if (!QueryFmodDriverSnapshot(rawSys, outType, curDriver, curGuid, curName, drivers)) {
        return result;
    }

    mousefix::FmodDeviceAction action{};
    {
        std::lock_guard<std::mutex> lk(g_fmod_sync_mutex);
        g_fmod_device_sync.OnSetOutput(outType);
        action = g_fmod_device_sync.EvaluatePendingEvent(nowMs,
                                                         g_cfg.fix_fmod_audio_device_sync,
                                                         g_cfg.fmod_auto_follow_default_device,
                                                         curDriver,
                                                         curGuid,
                                                         drivers);
        g_fmod_sync_has_pending_atomic.store(g_fmod_device_sync.PendingEventFlags() != 0,
                                             std::memory_order_release);
    }

    if (action.kind != mousefix::FmodDeviceActionKind::None) {
        ExecuteFmodDeviceSwitchAction(rawSys, action, drivers, nowMs);
    }
    return result;
}

bool IsAudioDevicePrefKey(const Il2CppString* key) {
    if (!key) return false;
    const std::u16string_view sv = g_il2cpp.ReadString(key);
    return sv == u"audio_device";
}

Il2CppString* Hook_PlayerPrefs_GetString(Il2CppString* key, Il2CppString* defaultValue, const MethodInfo* method) {
    if (!g_cfg.enabled ||
        (!g_cfg.fix_fmod_audio_device_sync && !g_cfg.fmod_auto_follow_default_device) ||
        !IsAudioDevicePrefKey(key)) {
        return g_orig_playerprefs_get_string(key, defaultValue, method);
    }

    bool isWasapiPref = true;
    {
        bool needOutputCheck = false;
        {
            std::lock_guard<std::mutex> lk(g_fmod_sync_mutex);
            needOutputCheck = !g_fmod_device_sync.HasCompletedInitialBoot() && g_cfg.fmod_auto_follow_default_device;
        }
        if (needOutputCheck && g_fn_playerprefs_get_int && g_il2cpp.CanCreateStrings()) {
            Il2CppString* modeKey = g_il2cpp.CreateString("audio_device_output_type");
            if (modeKey) {
                isWasapiPref = (g_fn_playerprefs_get_int(modeKey, 0, nullptr) == 0);
            }
        }
    }

    std::string actualGuidStr;
    mousefix::FmodDeviceSyncState::PrefsGetDecision decision =
        mousefix::FmodDeviceSyncState::PrefsGetDecision::PassThrough;
    {
        std::lock_guard<std::mutex> lk(g_fmod_sync_mutex);
        decision = g_fmod_device_sync.EvaluatePlayerPrefsGetAudioDevice(
            g_cfg.fix_fmod_audio_device_sync,
            g_cfg.fmod_auto_follow_default_device,
            isWasapiPref,
            actualGuidStr);
    }

    if (decision == mousefix::FmodDeviceSyncState::PrefsGetDecision::ReturnEmptyForStartupDefault &&
        g_il2cpp.CanCreateStrings()) {
        if (Il2CppString* emptyStr = g_il2cpp.CreateString("")) {
            PerfFixLog("[OK] Layer 12B: Startup WASAPI device set to follow Windows default playback device");
            return emptyStr;
        }
    } else if (decision == mousefix::FmodDeviceSyncState::PrefsGetDecision::SyncAndReturnActualGuid &&
               g_il2cpp.CanCreateStrings() &&
               !actualGuidStr.empty()) {
        if (Il2CppString* syncedStr = g_il2cpp.CreateString(actualGuidStr.c_str())) {
            if (g_orig_playerprefs_set_string) {
                g_orig_playerprefs_set_string(key, syncedStr, nullptr);
            }
            g_stat_fmod_prefs_synced.fetch_add(1, std::memory_order_relaxed);
            PerfFixLog("[OK] Layer 12A: Synchronized PlayerPrefs('audio_device') -> %s on main thread",
                       actualGuidStr.c_str());
            return syncedStr;
        }
    }

    return g_orig_playerprefs_get_string(key, defaultValue, method);
}

void Hook_PlayerPrefs_SetString(Il2CppString* key, Il2CppString* value, const MethodInfo* method) {
    if (g_cfg.enabled &&
        (g_cfg.fix_fmod_audio_device_sync || g_cfg.fmod_auto_follow_default_device) &&
        IsAudioDevicePrefKey(key)) {
        char asciiBuf[64]{};
        if (value) {
            const std::u16string_view sv = g_il2cpp.ReadString(value);
            const size_t n = sv.size() < (sizeof(asciiBuf) - 1) ? sv.size() : (sizeof(asciiBuf) - 1);
            for (size_t i = 0; i < n; ++i) {
                asciiBuf[i] = (sv[i] < 128) ? static_cast<char>(sv[i]) : '?';
            }
            asciiBuf[n] = '\0';
        }
        std::lock_guard<std::mutex> lk(g_fmod_sync_mutex);
        g_fmod_device_sync.OnPlayerPrefsSetAudioDevice(asciiBuf);
    }
    g_orig_playerprefs_set_string(key, value, method);
}

const char* DetectWineVersion() {
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (!ntdll) return nullptr;
    using FnWineGetVersion = const char* (CDECL*)();
    auto fn = reinterpret_cast<FnWineGetVersion>(GetProcAddress(ntdll, "wine_get_version"));
    return fn ? fn() : nullptr;
}

void FlushMaterialKeywordDisables() {
    if (!g_orig_mat_disable_local_kw) return;
    g_mat_kw_guard.FlushAllPending([](void* matObj, const mousefix::LocalKeywordABI& kw) {
        if (IsUnityObjectAlive(matObj)) {
            g_orig_mat_disable_local_kw(matObj, &kw, nullptr);
        }
    });
}

void Hook_GameScene_Update(void* self, void* method) {
    if (!g_cfg.enabled || !g_cfg.fix_boss_vfx_keyword_thrash) {
        if (g_mat_kw_guard.PendingCount() > 0) {
            FlushMaterialKeywordDisables();
        }
        if (g_mat_kw_guard.CommittedCount() > 0) {
            g_mat_kw_guard.Reset();
        }
        g_orig_gamescene_update(self, method);
        return;
    }

    g_mat_kw_guard.BeginScope();
    auto kwScopeExit = MakeScopeExit([]() {
        g_mat_kw_guard.EndScope([](void* matObj, const mousefix::LocalKeywordABI& kw) {
            if (g_orig_mat_disable_local_kw && IsUnityObjectAlive(matObj)) {
                g_orig_mat_disable_local_kw(matObj, &kw, nullptr);
            }
        });
    });
    g_orig_gamescene_update(self, method);
}

void Hook_Material_DisableLocalKeyword(void* self, const mousefix::LocalKeywordABI* keyword, void* method) {
    if (!g_cfg.enabled || !g_cfg.fix_boss_vfx_keyword_thrash || !self || !keyword) {
        g_orig_mat_disable_local_kw(self, keyword, method);
        return;
    }
    const uintptr_t nativeMat = GetUnityNativePtr(self);
    const mousefix::KeywordAction act = g_mat_kw_guard.OnDisableKeyword(
        self,
        nativeMat,
        *keyword,
        [method](void* matObj, const mousefix::LocalKeywordABI& kw) {
            if (IsUnityObjectAlive(matObj)) {
                g_orig_mat_disable_local_kw(matObj, &kw, method);
            }
        });
    if (act == mousefix::KeywordAction::SkippedRedundant) {
        g_stat_mat_kw_disables_skipped.fetch_add(1, std::memory_order_relaxed);
    }
}

void Hook_Material_EnableLocalKeyword(void* self, const mousefix::LocalKeywordABI* keyword, void* method) {
    if (!g_cfg.enabled || !g_cfg.fix_boss_vfx_keyword_thrash || !self || !keyword) {
        g_orig_mat_enable_local_kw(self, keyword, method);
        return;
    }
    const uintptr_t nativeMat = GetUnityNativePtr(self);
    const mousefix::KeywordAction act = g_mat_kw_guard.OnEnableKeyword(
        self,
        nativeMat,
        *keyword,
        [method](void* matObj, const mousefix::LocalKeywordABI& kw) {
            if (IsUnityObjectAlive(matObj)) {
                g_orig_mat_enable_local_kw(matObj, &kw, method);
            }
        });
    if (act == mousefix::KeywordAction::SkippedCancelled) {
        g_stat_mat_kw_disables_skipped.fetch_add(1, std::memory_order_relaxed);
        g_stat_mat_kw_enables_skipped.fetch_add(1, std::memory_order_relaxed);
    } else if (act == mousefix::KeywordAction::ExecutedCancelledPending) {
        g_stat_mat_kw_disables_skipped.fetch_add(1, std::memory_order_relaxed);
    } else if (act == mousefix::KeywordAction::SkippedRedundant) {
        g_stat_mat_kw_enables_skipped.fetch_add(1, std::memory_order_relaxed);
    }
}

void Hook_Material_SetLocalKeyword(void* self, const mousefix::LocalKeywordABI* keyword, uint8_t value, void* method) {
    if (!g_cfg.enabled || !g_cfg.fix_boss_vfx_keyword_thrash || !self || !keyword ||
        !g_orig_mat_disable_local_kw || !g_orig_mat_enable_local_kw) {
        g_orig_mat_set_local_kw(self, keyword, value, method);
        return;
    }
    if (value != 0) {
        Hook_Material_EnableLocalKeyword(self, keyword, nullptr);
    } else {
        Hook_Material_DisableLocalKeyword(self, keyword, nullptr);
    }
}

uint8_t Hook_Material_IsLocalKeywordEnabled(void* self, const mousefix::LocalKeywordABI* keyword, void* method) {
    if (self && keyword && g_mat_kw_guard.PendingCount() > 0 && g_orig_mat_disable_local_kw) {
        const uintptr_t nativeMat = GetUnityNativePtr(self);
        g_mat_kw_guard.FlushKey(
            nativeMat,
            keyword->space_info,
            keyword->index,
            [](void* matObj, const mousefix::LocalKeywordABI& kw) {
                if (IsUnityObjectAlive(matObj)) {
                    g_orig_mat_disable_local_kw(matObj, &kw, nullptr);
                }
            });
    }
    return g_orig_mat_is_local_kw_enabled(self, keyword, method);
}

void Hook_Material_set_shader(void* self, void* shader, void* method) {
    if (self && (g_mat_kw_guard.PendingCount() > 0 || g_mat_kw_guard.CommittedCount() > 0)) {
        const uintptr_t nativeMat = GetUnityNativePtr(self);
        g_mat_kw_guard.InvalidateMaterial(nativeMat, [](void* matObj, const mousefix::LocalKeywordABI& kw) {
            if (g_orig_mat_disable_local_kw && IsUnityObjectAlive(matObj)) {
                g_orig_mat_disable_local_kw(matObj, &kw, nullptr);
            }
        });
    }
    g_orig_mat_set_shader(self, shader, method);
}

void* Hook_UniversalRenderer_CreateRenderGraphTexture(void* outTextureHandle,
                                                      void* renderGraph,
                                                      const void* rtDescPtr,
                                                      void* nameStr,
                                                      uint8_t clear,
                                                      int32_t filterMode,
                                                      int32_t wrapMode,
                                                      void* method) {
    const int blurMode = g_cfg.vfx_blur_mode;
    if (g_cfg.enabled && blurMode > 0 &&
        (g_diamond_blur_idx >= 0 || g_jline_blur_idx >= 0) &&
        outTextureHandle && nameStr && g_object_header_size > 0) {
        const auto* strBase = reinterpret_cast<const uint8_t*>(nameStr);
        int32_t strLen = 0;
        std::memcpy(&strLen, strBase + g_object_header_size, sizeof(strLen));
        if (strLen > 0 && strLen < 256) {
            const auto* chars = reinterpret_cast<const uint16_t*>(strBase + g_object_header_size + 4);
            if (mousefix::IsCollapsibleVfxTransientTexName(chars, strLen)) {
                std::memset(outTextureHandle, 0, sizeof(TextureHandle16));
                g_stat_vfx_rts_skipped.fetch_add(1, std::memory_order_relaxed);
                return outTextureHandle;
            }
        }
    }

    const int bossScale = g_cfg.boss_vfx_rt_scale;
    const int judgeScale = g_cfg.judgement_vfx_rt_scale;
    if (g_cfg.enabled &&
        (bossScale < 100 || judgeScale < 100) &&
        rtDescPtr && nameStr &&
        g_object_header_size > 0 &&
        g_rt_desc_size > 0 && g_rt_desc_size <= 256 &&
        g_rt_desc_off_width >= 0 && g_rt_desc_off_height >= 0 &&
        g_rt_desc_off_width + 4 <= g_rt_desc_size &&
        g_rt_desc_off_height + 4 <= g_rt_desc_size) {
        const auto* strBase = reinterpret_cast<const uint8_t*>(nameStr);
        int32_t strLen = 0;
        std::memcpy(&strLen, strBase + g_object_header_size, sizeof(strLen));
        if (strLen > 0 && strLen < 256) {
            const auto* chars = reinterpret_cast<const uint16_t*>(strBase + g_object_header_size + 4);
            const mousefix::RenderGraphTexCategory cat = mousefix::ClassifyRenderGraphTextureName(chars, strLen);
            int targetScale = 100;
            if (cat == mousefix::RenderGraphTexCategory::BossPostEffect) {
                targetScale = bossScale;
            } else if (cat == mousefix::RenderGraphTexCategory::JudgementOrDiamond) {
                targetScale = judgeScale;
            }
            if (targetScale < 100) {
                alignas(16) uint8_t localDesc[256]{};
                std::memcpy(localDesc, rtDescPtr, static_cast<size_t>(g_rt_desc_size));
                int32_t srcW = 0;
                int32_t srcH = 0;
                std::memcpy(&srcW, localDesc + g_rt_desc_off_width, sizeof(srcW));
                std::memcpy(&srcH, localDesc + g_rt_desc_off_height, sizeof(srcH));
                int32_t newW = srcW;
                int32_t newH = srcH;
                if (mousefix::ComputeScaledRenderGraphDimensions(srcW, srcH, targetScale, newW, newH)) {
                    std::memcpy(localDesc + g_rt_desc_off_width, &newW, sizeof(newW));
                    std::memcpy(localDesc + g_rt_desc_off_height, &newH, sizeof(newH));
                    g_stat_boss_vfx_rts_scaled.fetch_add(1, std::memory_order_relaxed);
                    return g_orig_create_rg_texture(outTextureHandle, renderGraph, localDesc, nameStr,
                                                    clear, filterMode, wrapMode, method);
                }
            }
        }
    }
    return g_orig_create_rg_texture(outTextureHandle, renderGraph, rtDescPtr, nameStr,
                                    clear, filterMode, wrapMode, method);
}

void Hook_BackgroundDiamond_RecordRG(void* self, void* rg, void* fd, void* method) {
    const int mode = g_cfg.vfx_blur_mode;
    if (g_cfg.enabled && mode > 0) {
        if (!g_diamond_cadence.ShouldRenderFrame(self, mode)) {
            g_stat_vfx_blur_skipped.fetch_add(8, std::memory_order_relaxed);
            g_stat_vfx_rts_skipped.fetch_add(4, std::memory_order_relaxed);
            return;
        }
        g_diamond_blur_idx = 0;
        auto guard = MakeScopeExit([]() { g_diamond_blur_idx = -1; });
        g_orig_diamond_rg(self, rg, fd, method);
        return;
    }
    g_orig_diamond_rg(self, rg, fd, method);
}

void Hook_JudgementLine_RecordRG(void* self, void* rg, void* fd, void* method) {
    const int mode = g_cfg.vfx_blur_mode;
    if (g_cfg.enabled && mode > 0) {
        if (!g_jline_cadence.ShouldRenderFrame(self, mode)) {
            g_stat_vfx_blur_skipped.fetch_add(8, std::memory_order_relaxed);
            g_stat_vfx_rts_skipped.fetch_add(4, std::memory_order_relaxed);
            return;
        }
        g_jline_blur_idx = 0;
        auto guard = MakeScopeExit([]() { g_jline_blur_idx = -1; });
        g_orig_jline_rg(self, rg, fd, method);
        return;
    }
    g_orig_jline_rg(self, rg, fd, method);
}

void Hook_BackgroundDiamond_BlurStep(void* self,
                                     void* rg,
                                     void* passName,
                                     const void* srcTex,
                                     const void* dstTex,
                                     int32_t passIdx,
                                     void* method) {
    if (g_cfg.enabled && g_diamond_blur_idx >= 0) {
        const int idx = ++g_diamond_blur_idx;
        if (mousefix::DecideDiamondBlurStep(g_cfg.vfx_blur_mode, idx) == mousefix::VfxBlurStepAction::Skip) {
            g_stat_vfx_blur_skipped.fetch_add(1, std::memory_order_relaxed);
            return;
        }
    }
    g_orig_diamond_blur(self, rg, passName, srcTex, dstTex, passIdx, method);
}

void Hook_JudgementLine_BlurStep(void* self,
                                 void* rg,
                                 void* passName,
                                 const void* srcTex,
                                 const void* dstTex,
                                 int32_t passIdx,
                                 void* method) {
    if (g_cfg.enabled && g_jline_blur_idx >= 0 && srcTex && dstTex) {
        const int idx = ++g_jline_blur_idx;
        const mousefix::VfxBlurStepAction act = mousefix::DecideJudgementLineBlurStep(g_cfg.vfx_blur_mode, idx);
        if (act == mousefix::VfxBlurStepAction::SaveRawAndSkip) {
            std::memcpy(&g_jline_saved_raw, srcTex, sizeof(TextureHandle16));
            g_stat_vfx_blur_skipped.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        if (act == mousefix::VfxBlurStepAction::Skip) {
            g_stat_vfx_blur_skipped.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        if (act == mousefix::VfxBlurStepAction::RunWithSavedRaw) {
            g_orig_jline_blur(self, rg, passName, &g_jline_saved_raw, dstTex, passIdx, method);
            return;
        }
    }
    g_orig_jline_blur(self, rg, passName, srcTex, dstTex, passIdx, method);
}

inline float ReadFloatFieldSafe(const void* obj, int32_t offset) {
    float v = 0.0f;
    std::memcpy(&v, reinterpret_cast<const uint8_t*>(obj) + offset, sizeof(v));
    return v;
}

void Hook_Blur_AddRenderPasses(void* self, void* renderer, const void* renderingData, void* method) {
    if (g_cfg.enabled && g_cfg.skip_idle_postprocess && self && g_fn_blur_get_settings && g_off_blur_amount >= 0) {
        if (void* settings = g_fn_blur_get_settings(self, nullptr)) {
            if (ReadFloatFieldSafe(settings, g_off_blur_amount) <= 0.001f) {
                g_stat_idle_pp_skipped.fetch_add(1, std::memory_order_relaxed);
                return;
            }
        }
    }
    g_orig_blur_add_passes(self, renderer, renderingData, method);
}

void Hook_Crt_AddRenderPasses(void* self, void* renderer, const void* renderingData, void* method) {
    if (g_cfg.enabled && g_cfg.skip_idle_postprocess && self && g_fn_crt_get_settings && g_off_crt_amount >= 0) {
        if (void* settings = g_fn_crt_get_settings(self, nullptr)) {
            if (ReadFloatFieldSafe(settings, g_off_crt_amount) <= 0.001f) {
                g_stat_idle_pp_skipped.fetch_add(1, std::memory_order_relaxed);
                return;
            }
        }
    }
    g_orig_crt_add_passes(self, renderer, renderingData, method);
}

void Hook_Ca_AddRenderPasses(void* self, void* renderer, const void* renderingData, void* method) {
    if (g_cfg.enabled && g_cfg.skip_idle_postprocess && self && g_fn_ca_get_settings && g_off_ca_strength >= 0) {
        if (void* settings = g_fn_ca_get_settings(self, nullptr)) {
            if (ReadFloatFieldSafe(settings, g_off_ca_strength) <= 0.001f) {
                g_stat_idle_pp_skipped.fetch_add(1, std::memory_order_relaxed);
                return;
            }
        }
    }
    g_orig_ca_add_passes(self, renderer, renderingData, method);
}

void Hook_Glitch_AddRenderPasses(void* self, void* renderer, const void* renderingData, void* method) {
    if (g_cfg.enabled && g_cfg.skip_idle_postprocess && self && g_fn_glitch_get_settings && g_glitch_float_count > 0) {
        if (void* settings = g_fn_glitch_get_settings(self, nullptr)) {
            bool anyActive = false;
            for (int i = 0; i < g_glitch_float_count; ++i) {
                if (ReadFloatFieldSafe(settings, g_off_glitch_floats[i]) > 0.001f) {
                    anyActive = true;
                    break;
                }
            }
            if (!anyActive) {
                g_stat_idle_pp_skipped.fetch_add(1, std::memory_order_relaxed);
                return;
            }
        }
    }
    g_orig_glitch_add_passes(self, renderer, renderingData, method);
}

void Hook_Glass_AddRenderPasses(void* self, void* renderer, const void* renderingData, void* method) {
    if (g_cfg.enabled && g_cfg.skip_idle_postprocess && self && g_fn_glass_should_render && g_off_glass_pass >= 0) {
        void* passObj = nullptr;
        std::memcpy(&passObj, reinterpret_cast<const uint8_t*>(self) + g_off_glass_pass, sizeof(passObj));
        if (passObj && g_fn_glass_should_render(passObj, nullptr) == 0) {
            g_stat_idle_pp_skipped.fetch_add(1, std::memory_order_relaxed);
            return;
        }
    }
    g_orig_glass_add_passes(self, renderer, renderingData, method);
}

void Hook_GameScene_OnDestroy(void* self, void* method) {
    // Clear Layer 10 Material keyword cache and Layer 14 half-rate warmup state on song teardown.
    FlushMaterialKeywordDisables();
    g_mat_kw_guard.Reset();
    g_diamond_cadence.Reset();
    g_jline_cadence.Reset();

    // Run vanilla OnDestroy first: if a future game update fixes this leak itself
    // and clears tracker->thread / tracker->inner, our cleanup becomes a no-op.
    g_orig_gamescene_ondestroy(self, method);

    if (!g_cfg.enabled || !g_cfg.fix_audio_thread_leak || !g_audio_tracker_ready ||
        !self || !g_fn_mre_set || !g_fn_thread_join_ms) {
        return;
    }

    const mousefix::AudioCleanupResult res = mousefix::CleanupLeakedAudioClockTracker(
        self,
        g_audio_tracker_layout,
        kAudioThreadJoinTimeoutMs,
        [](void* mre) { g_fn_mre_set(mre, nullptr); },
        [](void* thread, int32_t timeoutMs) -> bool {
            return g_fn_thread_join_ms(thread, timeoutMs, nullptr) != 0;
        },
        [](void* dispObj, void* fnDispose) {
            auto fn = reinterpret_cast<FnDispose0>(fnDispose);
            if (fn) fn(dispObj, nullptr);
        });

    if (res.threadJoined) {
        g_stat_audio_threads_reaped.fetch_add(1, std::memory_order_relaxed);
        const uint64_t total = g_stat_audio_threads_reaped_total.fetch_add(1, std::memory_order_relaxed) + 1;
        if (total == 1) {
            PerfFixLog("[OK] Layer 6 active: cleanly stopped leaked GameScene audio clock thread (inner_disposed=%d)",
                       res.innerDisposed ? 1 : 0);
        }
    } else if (res.threadTimedOut) {
        PerfFixLog("[WARN] Layer 6: leaked GameScene audio clock thread did not exit within %dms; skipped inner dispose",
                   kAudioThreadJoinTimeoutMs);
    }

    if (res.innerDisposed) {
        g_stat_audio_handles_disposed.fetch_add(1, std::memory_order_relaxed);
    }
}

bool TryCreateHook(const char* label, void* target, void* detour, void** origOut) {
    if (!target) return false;
    uint8_t prologue[16]{};
    std::memcpy(prologue, target, sizeof(prologue));
    const mousefix::PrologueState pState = mousefix::ClassifyHookPrologue(prologue, sizeof(prologue));
    if (pState != mousefix::PrologueState::Clean) {
        PerfFixLog("[INFO] Target %s already hooked externally (%s); chaining via MinHook trampoline",
                   label, mousefix::PrologueStateLabel(pState));
    }
    MH_STATUS st = MH_CreateHook(target, detour, origOut);
    if (st != MH_OK) {
        PerfFixLog("[WARN] MH_CreateHook failed for %s: status=%d", label, static_cast<int>(st));
        return false;
    }
    return true;
}

void DiscoverDynamicLayouts(const Il2CppReflect& il2cpp,
                            const Il2CppImage* coreImg,
                            const Il2CppImage* gameImg,
                            const Il2CppImage* gameInputImg,
                            const MethodInfo* miGetCursorLockMode) {
    const int32_t objHdr = il2cpp.GetObjectHeaderSize();
    const int32_t arrHdr = il2cpp.GetArrayHeaderSize();
    g_object_header_size = objHdr;
    g_array_header_size = arrHdr;

    if (coreImg) {
        Il2CppClass* unityObjClass = il2cpp.FindClass(coreImg, kAnchors.nsUnity, kAnchors.clsUnityObject);
        const int32_t cachedPtrOff = il2cpp.ResolveFieldOffset(unityObjClass, kAnchors.fldCachedPtr);
        if (cachedPtrOff >= objHdr) {
            g_unity_obj_cached_ptr_offset = cachedPtrOff;
        }

        // Reflect UnityEngine.RenderTextureDescriptor layout for Layer 11 (zero hardcoded offsets/sizes)
        Il2CppClass* rtDescClass = il2cpp.FindClass(coreImg, kAnchors.nsUnity, kAnchors.clsRenderTextureDescriptor);
        if (rtDescClass && objHdr > 0) {
            const int32_t descSize = il2cpp.GetArrayElementSize(rtDescClass);
            const int32_t offW = il2cpp.ResolveFieldOffset(rtDescClass, kAnchors.fldRtDescWidth) - objHdr;
            const int32_t offH = il2cpp.ResolveFieldOffset(rtDescClass, kAnchors.fldRtDescHeight) - objHdr;
            if (descSize > 0 && descSize <= 256 && offW >= 0 && offH >= 0 &&
                offW + 4 <= descSize && offH + 4 <= descSize) {
                g_rt_desc_size = descSize;
                g_rt_desc_off_width = offW;
                g_rt_desc_off_height = offH;
                PerfFixLog("[OK] Reflected RenderTextureDescriptor layout: size=%d, width=+0x%X, height=+0x%X",
                           descSize, offW, offH);
            }
        }
    }
    PerfFixLog("[INFO] Reflected IL2CPP ABI: objectHeader=0x%X, arrayHeader=0x%X, unityCachedPtr=0x%X",
               objHdr, arrHdr, g_unity_obj_cached_ptr_offset);

    // 1. Dynamically resolve CursorMode.Locked enum integer from get_CursorLockMode return type
    Il2CppClass* cursorModeClass = il2cpp.GetMethodReturnClass(miGetCursorLockMode);
    if (il2cpp.ResolveEnumInt32(cursorModeClass, kAnchors.enumLocked, g_cursor_mode_locked)) {
        g_cursor_mode_locked_valid = true;
        PerfFixLog("[OK] Reflected enum CursorMode.%s = %d", kAnchors.enumLocked, g_cursor_mode_locked);
    } else {
        PerfFixLog("[WARN] Could not reflect CursorMode.%s; locked-gameplay physics skip disabled", kAnchors.enumLocked);
    }

    // 2. Dynamically reflect GameScene's leaked AudioClockTracker layout (Layer 6)
    const Il2CppImage* corlibImg = il2cpp.GetCorlib();
    if (gameImg && corlibImg) {
        Il2CppClass* gameSceneClass = il2cpp.FindClass(gameImg, kAnchors.nsGameScenes, kAnchors.clsGameScene);
        Il2CppClass* threadClass = il2cpp.FindClass(corlibImg, kAnchors.nsThreading, kAnchors.clsThread);
        Il2CppClass* mreClass = il2cpp.FindClass(corlibImg, kAnchors.nsThreading, kAnchors.clsMreSlim);

        g_fn_mre_set = reinterpret_cast<FnMreSlimSet>(
            il2cpp.ResolveMethodPointer(corlibImg, kAnchors.nsThreading, kAnchors.clsMreSlim, kAnchors.mtdSet, 0));
        g_fn_thread_join_ms = reinterpret_cast<FnThreadJoinMs>(
            il2cpp.ResolveMethodByFirstParamType(corlibImg, kAnchors.nsThreading, kAnchors.clsThread,
                                                 kAnchors.mtdJoin, 1, kAnchors.typeInt32));

        mousefix::AudioClockTrackerLayout trackerLayout{};
        if (g_fn_mre_set && g_fn_thread_join_ms &&
            il2cpp.InspectGameSceneAudioTracker(gameSceneClass, threadClass, mreClass, trackerLayout)) {
            g_audio_tracker_layout = trackerLayout;
            g_audio_tracker_ready = true;
            PerfFixLog("[OK] Reflected GameScene audio clock tracker: field=+0x%X (thread=+0x%X, mre=+0x%X, running=+0x%X, inner=+0x%X/+0x%X) -> Layer 6 active",
                       trackerLayout.offGameSceneTracker,
                       trackerLayout.offThread,
                       trackerLayout.offMre,
                       trackerLayout.offIsRunning,
                       trackerLayout.offInner,
                       trackerLayout.offInnerDisposable);
        } else {
            PerfFixLog("[WARN] Could not reflect GameScene audio clock tracker; Layer 6 safely disabled");
        }
    } else {
        PerfFixLog("[WARN] Game.dll or mscorlib.dll unavailable; Layer 6 safely disabled");
    }

    // 2B. Dynamically reflect leaked RenderTexture fields on C2DVideoPlayer, GenericMeshVideoPlayer,
    //     and JudgementLineMeshEffect (Layer 8: zero hardcoded offsets, zero obfuscated field names)
    if (gameImg && coreImg) {
        Il2CppClass* rtClass = il2cpp.FindClass(coreImg, kAnchors.nsUnity, kAnchors.clsRenderTexture);
        if (rtClass) {
            Il2CppClass* c2dVpClass = il2cpp.FindClass(gameImg, kAnchors.nsGameUi, kAnchors.clsC2DVideoPlayer);
            Il2CppClass* meshVpClass = il2cpp.FindClass(gameImg, kAnchors.nsGameUi, kAnchors.clsGenericMeshVideoPlayer);
            Il2CppClass* judgeLineClass = il2cpp.FindClass(gameImg, "", kAnchors.clsJudgementLineMeshEffect);

            if (il2cpp.CollectInstanceFieldOffsetsByClass(c2dVpClass, rtClass, g_c2d_vp_rt_fields)) {
                PerfFixLog("[OK] Reflected C2DVideoPlayer RenderTexture fields: count=%zu (first=+0x%X)",
                           g_c2d_vp_rt_fields.count, g_c2d_vp_rt_fields.offsets[0]);
            }
            if (il2cpp.CollectInstanceFieldOffsetsByClass(meshVpClass, rtClass, g_mesh_vp_rt_fields)) {
                PerfFixLog("[OK] Reflected GenericMeshVideoPlayer RenderTexture fields: count=%zu (first=+0x%X)",
                           g_mesh_vp_rt_fields.count, g_mesh_vp_rt_fields.offsets[0]);
            }
            if (il2cpp.CollectInstanceFieldOffsetsByClass(judgeLineClass, rtClass, g_judgeline_rt_fields)) {
                PerfFixLog("[OK] Reflected JudgementLineMeshEffect RenderTexture fields: count=%zu (first=+0x%X)",
                           g_judgeline_rt_fields.count, g_judgeline_rt_fields.offsets[0]);
            }
        }
    }

    if (objHdr <= 0 || arrHdr <= 0) {
        PerfFixLog("[WARN] IL2CPP header sizes unavailable; Layer 4 coalescing disabled");
        return;
    }

    // 3. Dynamically reflect InputManager.inputEventRingBuffer and InputEvent struct layout (Layer 4)
    Il2CppClass* imClass = il2cpp.FindClass(gameInputImg, kAnchors.nsGameInput, kAnchors.clsInputManager);
    Il2CppClass* evClass = il2cpp.FindClass(gameInputImg, kAnchors.nsGameInput, kAnchors.clsInputEvent);
    if (!imClass || !evClass) {
        PerfFixLog("[WARN] Could not inspect InputManager/InputEvent classes; Layer 4 disabled");
        return;
    }

    FieldInfo* rbField = il2cpp.FindField(imClass, kAnchors.fldRingBuffer);
    int32_t rbOff = il2cpp.GetFieldOffset(rbField);
    Il2CppClass* rbClass = il2cpp.GetFieldClass(rbField);
    if (rbOff < objHdr || !rbClass) {
        PerfFixLog("[WARN] Could not inspect %s field; Layer 4 disabled", kAnchors.fldRingBuffer);
        return;
    }

    // Inspect InputEvent fields first (triggers Class::Init), then query array element stride
    FieldInfo* fiDev = il2cpp.FindField(evClass, kAnchors.fldTargetDevice);
    FieldInfo* fiTime = il2cpp.FindField(evClass, kAnchors.fldStopwatchTime);
    FieldInfo* fiType = il2cpp.FindField(evClass, kAnchors.fldEventType);
    FieldInfo* fiPos = il2cpp.FindField(evClass, kAnchors.fldVector2Value);
    FieldInfo* fiDelta = il2cpp.FindField(evClass, kAnchors.fldDeltaVector2Value);
    FieldInfo* fiReplayed = il2cpp.FindField(evClass, kAnchors.fldIsReplayed);
    const int32_t stride = il2cpp.GetArrayElementSize(evClass);

    Il2CppClass* vec2Class = il2cpp.GetFieldClass(fiPos);
    const int32_t vec2OffX = vec2Class ? (il2cpp.ResolveFieldOffset(vec2Class, kAnchors.fldVec2X) - objHdr) : -1;
    const int32_t vec2OffY = vec2Class ? (il2cpp.ResolveFieldOffset(vec2Class, kAnchors.fldVec2Y) - objHdr) : -1;

    Il2CppClass* evTypeEnumClass = il2cpp.GetFieldClass(fiType);
    int32_t mousePosEnumVal = -1;
    const bool hasMousePosEnum = il2cpp.ResolveEnumInt32(evTypeEnumClass, kAnchors.enumMousePosition, mousePosEnumVal);
    if (hasMousePosEnum) {
        PerfFixLog("[OK] Reflected enum InputEventType.%s = %d", kAnchors.enumMousePosition, mousePosEnumVal);
    }

    const int32_t posBase = il2cpp.GetFieldOffset(fiPos) - objHdr;
    const int32_t deltaBase = il2cpp.GetFieldOffset(fiDelta) - objHdr;

    mousefix::InputEventLayout layout{};
    layout.stride = stride > 0 ? static_cast<uint32_t>(stride) : 0;
    layout.offTargetDevice = il2cpp.GetFieldOffset(fiDev) - objHdr;
    layout.offStopwatchTime = il2cpp.GetFieldOffset(fiTime) - objHdr;
    layout.offEventType = il2cpp.GetFieldOffset(fiType) - objHdr;
    layout.offPosX = (posBase >= 0 && vec2OffX >= 0) ? (posBase + vec2OffX) : -1;
    layout.offPosY = (posBase >= 0 && vec2OffY >= 0) ? (posBase + vec2OffY) : -1;
    layout.offDeltaX = (deltaBase >= 0 && vec2OffX >= 0) ? (deltaBase + vec2OffX) : -1;
    layout.offDeltaY = (deltaBase >= 0 && vec2OffY >= 0) ? (deltaBase + vec2OffY) : -1;
    layout.offIsReplayed = il2cpp.GetFieldOffset(fiReplayed) - objHdr;
    layout.mousePositionType = hasMousePosEnum ? mousePosEnumVal : -1;

    PerfFixLog("[INFO] Reflected InputEvent layout: stride=%u (dev=0x%X, time=0x%X, type=0x%X, "
               "pos=(0x%X,0x%X), delta=(0x%X,0x%X), replayed=0x%X)",
               layout.stride, layout.offTargetDevice, layout.offStopwatchTime, layout.offEventType,
               layout.offPosX, layout.offPosY, layout.offDeltaX, layout.offDeltaY, layout.offIsReplayed);

    if (!layout.IsValid()) {
        PerfFixLog("[WARN] Dynamic InputEvent layout incomplete; Layer 4 safely disabled (other layers unaffected)");
        return;
    }

    // 4. Dynamically inspect generic RingBuffer<InputEvent> fields by type (works even when obfuscated)
    RingBufferFields rbFields{};
    if (!il2cpp.InspectRingBufferFields(rbClass, evClass, rbFields)) {
        PerfFixLog("[WARN] Could not reflect RingBuffer<InputEvent> fields; Layer 4 safely disabled");
        return;
    }

    g_ring_buffer_field_offset = rbOff;
    g_event_layout = layout;
    g_ring_fields = rbFields;
    g_ring_layout_ready = true;

    if (rbFields.HasConfirmedCursors()) {
        g_ring_cursors_confirmed.store(true, std::memory_order_release);
        PerfFixLog("[OK] Reflected RingBuffer layout: field=+0x%X, array=+0x%X, write=+0x%X, read=+0x%X -> Layer 4 active",
                   rbOff, rbFields.offArray, rbFields.offWriteIndex, rbFields.offReadIndex);
    } else {
        PerfFixLog("[INFO] Reflected RingBuffer structure (field=+0x%X, array=+0x%X, cursors=+0x%X/+0x%X); "
                   "will auto-confirm write/read cursors on first input enqueue",
                   rbOff, rbFields.offArray, rbFields.offIntA, rbFields.offIntB);
    }
}

DWORD WINAPI InitThreadProc(LPVOID) {
    const std::wstring exeDir = GetExecutableDirectory();
    const std::wstring exeName = GetExecutableFileName();
    if (!g_cfg.managed_by_host) {
        LoadPerfFixConfig(exeDir);
    }

    // Process validation: respect optional target_process override; otherwise require Unity IL2CPP host
    if (!g_cfg.managed_by_host) {
        if (!g_cfg.target_process.empty()) {
            if (!EqualsIgnoreCaseW(exeName, g_cfg.target_process)) {
                return 0;
            }
        } else if (!FileExistsW(exeDir + L"\\" + kAnchors.gameAssemblyDll)) {
            return 0;
        }
    }

    // Prevent double-activation (e.g., if a user upgraded to hid.dll without removing legacy winhttp.dll)
    // Checked BEFORE opening the log file so a duplicate copy never truncates the active instance's log.
    // Note: StartPerfFixWithExternalConfig() acquires this guard synchronously before spawning the thread.
    if (!g_instance_event && !AcquireProcessSingletonGuard()) {
        OutputDebugStringA("[InFalsusPerfPatch] Another instance is already active in this process; exiting cleanly.\n");
        return 0;
    }

    InitPerfFixLog(exeDir);

    bool bepinexDetected = false;
    if (g_cfg.bepinex_compat_mode == mousefix::BepInExCompatMode::ForceEnabled) {
        bepinexDetected = true;
    } else if (g_cfg.bepinex_compat_mode == mousefix::BepInExCompatMode::Auto) {
        bepinexDetected = IsDoorstopConfigEnabled(exeDir) || IsCoreClrLoaded();
    }

    int effectiveTimeoutSec = mousefix::EffectiveInitTimeoutSec(
        g_cfg.init_timeout_sec, g_cfg.bepinex_init_timeout_sec, bepinexDetected);

    PerfFixLog("========================================================");
    PerfFixLog("In Falsus Performance Patch v1.6.0 starting (%s)", GetPerfFixLoaderLabel());
    PerfFixLog("Config: enabled=%d, L1_physics=%d, L2_cursor=%d, L3_display=%d (refresh=%dms), "
               "L4_menu_coalesce=%d, L5_visual_batch=%d, L6_audio_leak=%d, "
               "L7_video=%d (cap_screen=%d, max_h=%d, reduce_blur=%d), L8_rt_leak=%d, "
               "L9_fmod_dsp=%dx%d, L10_boss_kw=%d, L11_vfx_rt_scale=%d%%/%d%%, "
               "L12_audio_sync=%d (auto_follow=%d), L13_fmod_spin=%d, L14_vfx_blur_mode=%d, L15_idle_pp=%d | "
               "hitch=%dms, grace=%dms, timeout=%ds, "
               "bepinex_compat=%s (detected=%d, bepinex_timeout=%ds, post_window_grace=%dms)",
               g_cfg.enabled ? 1 : 0,
               g_cfg.fix_physics_raycast ? 1 : 0,
               g_cfg.fix_cursor_spam ? 1 : 0,
               g_cfg.cache_display_metrics ? 1 : 0,
               g_cfg.display_cache_refresh_ms,
               g_cfg.coalesce_menu_mouse ? 1 : 0,
               g_cfg.batch_gameplay_visuals ? 1 : 0,
               g_cfg.fix_audio_thread_leak ? 1 : 0,
               g_cfg.optimize_video_player ? 1 : 0,
               g_cfg.video_rt_cap_to_screen ? 1 : 0,
               g_cfg.video_rt_max_height,
               g_cfg.reduce_post_process_blur ? 1 : 0,
               g_cfg.fix_rt_leak ? 1 : 0,
               g_cfg.fmod_dsp_buffer_length,
               g_cfg.fmod_dsp_num_buffers,
               g_cfg.fix_boss_vfx_keyword_thrash ? 1 : 0,
               g_cfg.boss_vfx_rt_scale,
               g_cfg.judgement_vfx_rt_scale,
               g_cfg.fix_fmod_audio_device_sync ? 1 : 0,
               g_cfg.fmod_auto_follow_default_device ? 1 : 0,
               g_cfg.fix_fmod_spin_thread ? 1 : 0,
               g_cfg.vfx_blur_mode,
               g_cfg.skip_idle_postprocess ? 1 : 0,
               g_cfg.log_hitch_ms,
               g_cfg.il2cpp_init_grace_ms,
               g_cfg.init_timeout_sec,
               mousefix::BepInExCompatModeLabel(g_cfg.bepinex_compat_mode),
               bepinexDetected ? 1 : 0,
               g_cfg.bepinex_init_timeout_sec,
               g_cfg.bepinex_post_window_grace_ms);
    if (const char* wineVer = DetectWineVersion()) {
        PerfFixLog("[INFO] Layer 9: Wine/CrossOver runtime detected (wine=%s). "
                   "Layers 6+7+8 eliminate per-song latency drift, 2K video RT bandwidth, and RT leaks.",
                   wineVer);
    }
    if (bepinexDetected) {
        PerfFixLog("[INFO] BepInEx / CoreCLR environment active: extending init timeout to %ds and deferring hooks until UnityWndClass + %dms grace.",
                   effectiveTimeoutSec, g_cfg.bepinex_post_window_grace_ms);
    }
    {
        LARGE_INTEGER freq{};
        if (QueryPerformanceFrequency(&freq) && freq.QuadPart > 0) {
            g_qpc_freq_hz.store(freq.QuadPart, std::memory_order_relaxed);
            g_qpc_ticks_to_ms = 1000.0 / static_cast<double>(freq.QuadPart);
        }
    }
    if (g_cfg.loaded_legacy_config_file) {
        PerfFixLog("[INFO] Loaded legacy config 'infalsus_mouse_fix.ini' (consider migrating to 'infalsus_perf_fix.ini').");
    }
    if (g_cfg.legacy_gameplay_coalesce_ignored) {
        PerfFixLog("[INFO] Legacy key 'gameplay_coalesce_ms' was ignored: "
                   "gameplay mouse coalescing is permanently removed to guarantee 100%% vanilla judgment.");
    }

    if (!g_cfg.enabled) {
        PerfFixLog("[INFO] Patch disabled via config (enabled=0). Exiting init.");
        return 0;
    }

    auto maybeDetectBepInExLate = [&]() {
        if (!bepinexDetected &&
            g_cfg.bepinex_compat_mode == mousefix::BepInExCompatMode::Auto &&
            IsCoreClrLoaded()) {
            bepinexDetected = true;
            effectiveTimeoutSec = mousefix::EffectiveInitTimeoutSec(
                g_cfg.init_timeout_sec, g_cfg.bepinex_init_timeout_sec, true);
            PerfFixLog("[INFO] CoreCLR detected dynamically during startup; switching to BepInEx-safe timing (timeout=%ds, post_window_grace=%dms).",
                       effectiveTimeoutSec, g_cfg.bepinex_post_window_grace_ms);
        }
    };

    auto getMaxWaitIterations = [&]() {
        return (effectiveTimeoutSec * 1000) / static_cast<int>(kPollIntervalMs);
    };

    // 1. Wait for GameAssembly.dll
    HMODULE gameAsm = nullptr;
    for (int i = 0; i < getMaxWaitIterations(); ++i) {
        if (g_stop_init.load(std::memory_order_acquire)) return 0;
        maybeDetectBepInExLate();
        gameAsm = GetModuleHandleW(kAnchors.gameAssemblyDll);
        if (gameAsm) break;
        if (!SleepInterruptible(kPollIntervalMs)) return 0;
    }
    if (!gameAsm) {
        PerfFixLog("[ERROR] Timed out waiting for GameAssembly.dll (timeout=%ds)", effectiveTimeoutSec);
        return 0;
    }

    if (!g_il2cpp.Init(gameAsm)) {
        PerfFixLog("[ERROR] Failed to resolve il2cpp_* APIs from GameAssembly.dll");
        return 0;
    }
    PerfFixLog("[OK] GameAssembly.dll @ 0x%llx (size=0x%llx)",
               static_cast<unsigned long long>(g_il2cpp.ModuleBase()),
               static_cast<unsigned long long>(g_il2cpp.ModuleSize()));

    // 2. Wait for IL2CPP runtime (il2cpp_init) to complete BEFORE calling il2cpp_domain_get()
    bool runtimeReady = false;
    for (int i = 0; i < getMaxWaitIterations(); ++i) {
        if (g_stop_init.load(std::memory_order_acquire)) return 0;
        maybeDetectBepInExLate();
        if (g_il2cpp.IsRuntimeInitialized()) {
            runtimeReady = true;
            break;
        }
        if (!SleepInterruptible(kPollIntervalMs)) return 0;
    }
    if (!runtimeReady) {
        PerfFixLog("[ERROR] Timed out waiting for IL2CPP runtime initialization (timeout=%ds)", effectiveTimeoutSec);
        return 0;
    }
    maybeDetectBepInExLate();

    // Under BepInEx 6 (IL2CPP), il2cpp_get_corlib() and mono_thread_get_main() become non-null
    // while Doorstop is still executing CoreCLR / Cpp2IL / Il2CppInterop / IL2CPPChainloader.
    // Wait for UnityPlayer.dll to create its main L"UnityWndClass" window (OS-only check,
    // zero Unity icalls) plus post-window grace so Chainloader & HarmonyX patches finish BEFORE
    // MinHook calls SuspendThread or patches method prologues.
    if (bepinexDetected) {
        const int maxWndIters = static_cast<int>(kBepInExWindowWaitTimeoutMs / kPollIntervalMs);
        bool windowFound = false;
        for (int i = 0; i < maxWndIters; ++i) {
            if (g_stop_init.load(std::memory_order_acquire)) return 0;
            if (HasCurrentProcessUnityWindow()) {
                windowFound = true;
                break;
            }
            if (!SleepInterruptible(kPollIntervalMs)) return 0;
        }
        if (windowFound) {
            PerfFixLog("[INFO] BepInEx compat: UnityWndClass detected; waiting %dms for IL2CPPChainloader & HarmonyX plugins.",
                       g_cfg.bepinex_post_window_grace_ms);
        } else {
            PerfFixLog("[INFO] BepInEx compat: UnityWndClass not observed within %lums (batchmode?); proceeding after %dms grace.",
                       static_cast<unsigned long>(kBepInExWindowWaitTimeoutMs),
                       g_cfg.bepinex_post_window_grace_ms);
        }
        if (g_cfg.bepinex_post_window_grace_ms > 0) {
            if (!SleepInterruptible(static_cast<DWORD>(g_cfg.bepinex_post_window_grace_ms))) return 0;
        }
    } else if (g_cfg.il2cpp_init_grace_ms > 0) {
        if (!SleepInterruptible(static_cast<DWORD>(g_cfg.il2cpp_init_grace_ms))) return 0;
    }

    // 3-4. Attach this worker thread to IL2CPP during reflection, then detach cleanly
    //      before acquiring the MinHook mutex / calling SuspendThread.
    void* fnImUpdate = nullptr;
    void* fnOnEvent = nullptr;
    void* fnInputSysUpdate = nullptr;
    void* fnSyncTransforms = nullptr;
    void* fnRaycast4 = nullptr;
    void* fnCameraScreenToRay = nullptr;
    void* fnCursorSetVisible = nullptr;
    void* fnCursorSetLockState = nullptr;
    void* fnDisplayGetMain = nullptr;
    void* fnDisplaySysW = nullptr;
    void* fnDisplaySysH = nullptr;
    void* fnScreenW = nullptr;
    void* fnScreenH = nullptr;
    void* fnAppGetPlatform = nullptr;
    void* fnTransformGetPos = nullptr;
    void* fnTransformGetLocalPos = nullptr;
    void* fnTransformSetLocalPos = nullptr;
    void* fnMatSetFloat = nullptr;
    void* fnMatSetTexOffset = nullptr;
    void* fnMatSetColor = nullptr;
    void* fnComponentGetTransform = nullptr;
    void* fnGameSceneOnDestroy = nullptr;
    void* fnGameSceneUpdate = nullptr;
    void* fnC2dVpOnDestroy = nullptr;
    void* fnMeshVpOnDestroy = nullptr;
    void* fnJudgeLineOnDisable = nullptr;
    void* fnVpSetTargetTexture = nullptr;
    void* fnVpPrepare = nullptr;
    void* fnVpPlay = nullptr;
    void* fnSetBlur = nullptr;
    void* fnFmodSetDspBuffer = nullptr;
    void* fnFmodGetNumDrivers = nullptr;
    void* fnFmodGetDriverInfo = nullptr;
    void* fnFmodSetOutput = nullptr;
    void* fnFmodSetDriver = nullptr;
    void* fnFmodSetSoftwareFormat = nullptr;
    void* fnFmodGetDspBuffer = nullptr;
    void* fnFmodInit = nullptr;
    void* fnFmodRelease = nullptr;
    void* fnFmodSetCallbackRaw = nullptr;
    void* fnFmodUpdate = nullptr;
    void* fnPlayerPrefsGetString = nullptr;
    void* fnPlayerPrefsSetString = nullptr;
    bool traceFmodInit = false;
    void* fnMatDisableLocalKw = nullptr;
    void* fnMatEnableLocalKw = nullptr;
    void* fnMatSetLocalKw = nullptr;
    void* fnMatIsLocalKwEnabled = nullptr;
    void* fnMatSetShader = nullptr;
    void* fnCreateRgTexture6 = nullptr;
    // v1.6.0 Layers 14 & 15 targets
    void* fnDiamondRecordRg = nullptr;
    void* fnDiamondBlurStep = nullptr;
    void* fnJLineRecordRg = nullptr;
    void* fnJLineBlurStep = nullptr;
    void* fnBlurAddPasses = nullptr;
    void* fnCrtAddPasses = nullptr;
    void* fnCaAddPasses = nullptr;
    void* fnGlitchAddPasses = nullptr;
    void* fnGlassAddPasses = nullptr;

    {
        ScopedIl2CppThread il2cppThreadGuard(g_il2cpp);

        // 3. Wait for required unobfuscated assemblies (optional Game.dll gets a short bounded grace)
        const Il2CppImage* gameImg = nullptr;
        const Il2CppImage* gameInputImg = nullptr;
        const Il2CppImage* coreImg = nullptr;
        const Il2CppImage* physicsImg = nullptr;
        const Il2CppImage* inputSysImg = nullptr;
        const int maxOptionalGameWaitIters = static_cast<int>(kOptionalGameImgGraceMs / kPollIntervalMs);
        int requiredReadyIters = 0;
        for (int i = 0; i < getMaxWaitIterations(); ++i) {
            if (g_stop_init.load(std::memory_order_acquire)) return 0;
            gameImg = g_il2cpp.FindImage(kAnchors.imgGame);
            gameInputImg = g_il2cpp.FindImage(kAnchors.imgGameInput);
            coreImg = g_il2cpp.FindImage(kAnchors.imgCore);
            physicsImg = g_il2cpp.FindImage(kAnchors.imgPhysics);
            inputSysImg = g_il2cpp.FindImage(kAnchors.imgInputSystem);
            if (gameInputImg && coreImg && physicsImg && inputSysImg) {
                if (gameImg || requiredReadyIters >= maxOptionalGameWaitIters) {
                    break;
                }
                ++requiredReadyIters;
            }
            if (!SleepInterruptible(kPollIntervalMs)) return 0;
        }
        if (!gameInputImg || !coreImg || !physicsImg || !inputSysImg) {
            PerfFixLog("[ERROR] Timed out waiting for Unity/Game.Input IL2CPP images");
            return 0;
        }

        // 4. Resolve all unobfuscated target methods & dynamically reflect enums / ABI / layouts
        fnImUpdate = g_il2cpp.ResolveMethodPointer(
            gameInputImg, kAnchors.nsGameInput, kAnchors.clsInputManager, kAnchors.mtdUpdate, 0);
        fnOnEvent = g_il2cpp.ResolveMethodPointer(
            gameInputImg, kAnchors.nsGameInput, kAnchors.clsInputManager, kAnchors.mtdOnInputSystemEvent, 2);

        const MethodInfo* miGetCursorLockMode = g_il2cpp.FindMethodInfo(
            gameInputImg, kAnchors.nsGameInput, kAnchors.clsInputManager, kAnchors.mtdGetCursorLockMode, 0);
        g_orig_get_cursor_lock_mode = reinterpret_cast<FnGetCursorLockMode>(
            g_il2cpp.GetValidatedMethodPointer(miGetCursorLockMode, "ifapp.Game.Input.InputManager::get_CursorLockMode(0)"));

        fnInputSysUpdate = g_il2cpp.ResolveMethodPointer(
            inputSysImg, kAnchors.nsInputSystem, kAnchors.clsInputSystem, kAnchors.mtdUpdate, 0);
        fnSyncTransforms = g_il2cpp.ResolveMethodPointer(
            physicsImg, kAnchors.nsUnity, kAnchors.clsPhysics, kAnchors.mtdSyncTransforms, 0);
        fnRaycast4 = g_il2cpp.ResolveMethodByFirstParamType(
            physicsImg, kAnchors.nsUnity, kAnchors.clsPhysics, kAnchors.mtdRaycastNonAlloc, 4, kAnchors.typeRay);

        g_orig_cursor_get_visible = reinterpret_cast<FnCursorGetVisible>(
            g_il2cpp.ResolveMethodPointer(coreImg, kAnchors.nsUnity, kAnchors.clsCursor, kAnchors.mtdGetVisible, 0));
        fnCursorSetVisible = g_il2cpp.ResolveMethodPointer(
            coreImg, kAnchors.nsUnity, kAnchors.clsCursor, kAnchors.mtdSetVisible, 1);
        g_orig_cursor_get_lock_state = reinterpret_cast<FnCursorGetLockState>(
            g_il2cpp.ResolveMethodPointer(coreImg, kAnchors.nsUnity, kAnchors.clsCursor, kAnchors.mtdGetLockState, 0));
        fnCursorSetLockState = g_il2cpp.ResolveMethodPointer(
            coreImg, kAnchors.nsUnity, kAnchors.clsCursor, kAnchors.mtdSetLockState, 1);

        fnDisplayGetMain = g_il2cpp.ResolveMethodPointer(
            coreImg, kAnchors.nsUnity, kAnchors.clsDisplay, kAnchors.mtdGetMain, 0);
        fnDisplaySysW = g_il2cpp.ResolveMethodPointer(
            coreImg, kAnchors.nsUnity, kAnchors.clsDisplay, kAnchors.mtdGetSystemWidth, 0);
        fnDisplaySysH = g_il2cpp.ResolveMethodPointer(
            coreImg, kAnchors.nsUnity, kAnchors.clsDisplay, kAnchors.mtdGetSystemHeight, 0);
        fnScreenW = g_il2cpp.ResolveMethodPointer(
            coreImg, kAnchors.nsUnity, kAnchors.clsScreen, kAnchors.mtdGetWidth, 0);
        fnScreenH = g_il2cpp.ResolveMethodPointer(
            coreImg, kAnchors.nsUnity, kAnchors.clsScreen, kAnchors.mtdGetHeight, 0);
        fnAppGetPlatform = g_il2cpp.ResolveMethodPointer(
            coreImg, kAnchors.nsUnity, kAnchors.clsApplication, kAnchors.mtdGetPlatform, 0);
        g_fn_app_get_is_focused = reinterpret_cast<FnApplicationGetIsFocused>(
            g_il2cpp.ResolveMethodPointer(coreImg, kAnchors.nsUnity, kAnchors.clsApplication, kAnchors.mtdGetIsFocused, 0));
        fnCameraScreenToRay = g_il2cpp.ResolveMethodPointer(
            coreImg, kAnchors.nsUnity, kAnchors.clsCamera, kAnchors.mtdScreenPointToRay, 1);

        fnTransformGetPos = g_il2cpp.ResolveMethodPointer(
            coreImg, kAnchors.nsUnity, kAnchors.clsTransform, kAnchors.mtdGetPosition, 0);
        fnTransformGetLocalPos = g_il2cpp.ResolveMethodPointer(
            coreImg, kAnchors.nsUnity, kAnchors.clsTransform, kAnchors.mtdGetLocalPosition, 0);
        fnTransformSetLocalPos = g_il2cpp.ResolveMethodPointer(
            coreImg, kAnchors.nsUnity, kAnchors.clsTransform, kAnchors.mtdSetLocalPosition, 1);
        fnMatSetFloat = g_il2cpp.ResolveMethodByFirstParamType(
            coreImg, kAnchors.nsUnity, kAnchors.clsMaterial, kAnchors.mtdSetFloat, 2, kAnchors.typeInt32);
        fnMatSetTexOffset = g_il2cpp.ResolveMethodByFirstParamType(
            coreImg, kAnchors.nsUnity, kAnchors.clsMaterial, kAnchors.mtdSetTextureOffset, 2, kAnchors.typeInt32);
        fnMatSetColor = g_il2cpp.ResolveMethodPointer(
            coreImg, kAnchors.nsUnity, kAnchors.clsMaterial, kAnchors.mtdSetColor, 1);
        fnMatDisableLocalKw = g_il2cpp.ResolveMethodByParamTypeSubstring(
            coreImg, kAnchors.nsUnity, kAnchors.clsMaterial, kAnchors.mtdDisableKeyword, 1, 0, kAnchors.typeSubLocalKeyword);
        fnMatEnableLocalKw = g_il2cpp.ResolveMethodByParamTypeSubstring(
            coreImg, kAnchors.nsUnity, kAnchors.clsMaterial, kAnchors.mtdEnableKeyword, 1, 0, kAnchors.typeSubLocalKeyword);
        fnMatSetLocalKw = g_il2cpp.ResolveMethodByParamTypeSubstring(
            coreImg, kAnchors.nsUnity, kAnchors.clsMaterial, kAnchors.mtdSetKeyword, 2, 0, kAnchors.typeSubLocalKeyword);
        fnMatIsLocalKwEnabled = g_il2cpp.ResolveMethodByParamTypeSubstring(
            coreImg, kAnchors.nsUnity, kAnchors.clsMaterial, kAnchors.mtdIsKeywordEnabled, 1, 0, kAnchors.typeSubLocalKeyword);
        fnMatSetShader = g_il2cpp.ResolveMethodPointer(
            coreImg, kAnchors.nsUnity, kAnchors.clsMaterial, kAnchors.mtdSetShader, 1);
        fnComponentGetTransform = g_il2cpp.ResolveMethodPointer(
            coreImg, kAnchors.nsUnity, kAnchors.clsComponent, kAnchors.mtdGetTransform, 0);

        g_fn_unity_obj_destroy = reinterpret_cast<FnUnityObjectDestroy1>(
            g_il2cpp.ResolveMethodPointer(coreImg, kAnchors.nsUnity, kAnchors.clsUnityObject, kAnchors.mtdDestroy, 1));
        g_fn_rt_get_width = reinterpret_cast<FnRtGetDim>(
            g_il2cpp.ResolveMethodPointer(coreImg, kAnchors.nsUnity, kAnchors.clsRenderTexture, kAnchors.mtdRtGetWidth, 0));
        g_fn_rt_set_width = reinterpret_cast<FnRtSetDim>(
            g_il2cpp.ResolveMethodPointer(coreImg, kAnchors.nsUnity, kAnchors.clsRenderTexture, kAnchors.mtdRtSetWidth, 1));
        g_fn_rt_get_height = reinterpret_cast<FnRtGetDim>(
            g_il2cpp.ResolveMethodPointer(coreImg, kAnchors.nsUnity, kAnchors.clsRenderTexture, kAnchors.mtdRtGetHeight, 0));
        g_fn_rt_set_height = reinterpret_cast<FnRtSetDim>(
            g_il2cpp.ResolveMethodPointer(coreImg, kAnchors.nsUnity, kAnchors.clsRenderTexture, kAnchors.mtdRtSetHeight, 1));
        g_fn_rt_release = reinterpret_cast<FnRtRelease>(
            g_il2cpp.ResolveMethodPointer(coreImg, kAnchors.nsUnity, kAnchors.clsRenderTexture, kAnchors.mtdRtRelease, 0));

        if (const Il2CppImage* videoImg = g_il2cpp.FindImage(kAnchors.imgVideo)) {
            fnVpSetTargetTexture = g_il2cpp.ResolveMethodPointer(
                videoImg, kAnchors.nsUnityVideo, kAnchors.clsVideoPlayer, kAnchors.mtdVpSetTargetTexture, 1);
            fnVpPrepare = g_il2cpp.ResolveMethodPointer(
                videoImg, kAnchors.nsUnityVideo, kAnchors.clsVideoPlayer, kAnchors.mtdVpPrepare, 0);
            fnVpPlay = g_il2cpp.ResolveMethodPointer(
                videoImg, kAnchors.nsUnityVideo, kAnchors.clsVideoPlayer, kAnchors.mtdVpPlay, 0);
            g_fn_vp_get_skip_on_drop = reinterpret_cast<FnVpGetBool>(
                g_il2cpp.ResolveMethodPointer(videoImg, kAnchors.nsUnityVideo, kAnchors.clsVideoPlayer, kAnchors.mtdVpGetSkipOnDrop, 0));
            g_fn_vp_set_skip_on_drop = reinterpret_cast<FnVpSetSkipOnDrop>(
                g_il2cpp.ResolveMethodPointer(videoImg, kAnchors.nsUnityVideo, kAnchors.clsVideoPlayer, kAnchors.mtdVpSetSkipOnDrop, 1));

            g_fn_vp_can_set_skip_on_drop = nullptr;
            g_fn_vp_get_looping = nullptr;
            g_fn_vp_get_source = nullptr;
            const bool bgaRequested = GetBgaOptions().Any();
            if (g_cfg.disable_title_frame_skipping || bgaRequested) {
                const MethodInfo* canSet = g_il2cpp.FindMethodInfo(
                    videoImg, kAnchors.nsUnityVideo, kAnchors.clsVideoPlayer, kAnchors.mtdVpCanSetSkipOnDrop, 0);
                const MethodInfo* getSkip = g_il2cpp.FindMethodInfo(
                    videoImg, kAnchors.nsUnityVideo, kAnchors.clsVideoPlayer, kAnchors.mtdVpGetSkipOnDrop, 0);
                Il2CppClass* boolClass = g_il2cpp.FindClass(g_il2cpp.GetCorlib(), "System", "Boolean");
                if (boolClass && canSet && getSkip && g_il2cpp.GetMethodReturnClass(canSet) == boolClass &&
                    g_il2cpp.GetMethodReturnClass(getSkip) == boolClass && g_fn_vp_set_skip_on_drop &&
                    g_il2cpp.ResolveMethodByFirstParamType(videoImg, kAnchors.nsUnityVideo, kAnchors.clsVideoPlayer,
                        kAnchors.mtdVpSetSkipOnDrop, 1, "System.Boolean") == reinterpret_cast<void*>(g_fn_vp_set_skip_on_drop)) {
                    g_fn_vp_can_set_skip_on_drop = reinterpret_cast<FnVpGetBool>(
                        g_il2cpp.GetValidatedMethodPointer(canSet, "VideoPlayer.get_canSetSkipOnDrop"));
                }
                if (!g_fn_vp_can_set_skip_on_drop || !g_fn_vp_get_skip_on_drop || !g_fn_vp_set_skip_on_drop) {
                    PerfFixLog("[WARN] Layer 7A: incomplete skipOnDrop accessors; video experiments inactive.");
                }
                if (bgaRequested) {
                    const MethodInfo* looping = g_il2cpp.FindMethodInfo(
                        videoImg, kAnchors.nsUnityVideo, kAnchors.clsVideoPlayer, kAnchors.mtdVpGetLooping, 0);
                    const MethodInfo* source = g_il2cpp.FindMethodInfo(
                        videoImg, kAnchors.nsUnityVideo, kAnchors.clsVideoPlayer, kAnchors.mtdVpGetSource, 0);
                    Il2CppClass* sourceClass = g_il2cpp.FindClass(videoImg, kAnchors.nsUnityVideo, "VideoSource");
                    if (boolClass && looping && g_il2cpp.GetMethodReturnClass(looping) == boolClass &&
                        sourceClass && source && g_il2cpp.GetMethodReturnClass(source) == sourceClass &&
                        g_il2cpp.GetArrayElementSize(sourceClass) == sizeof(int32_t) &&
                        g_il2cpp.ResolveEnumInt32(sourceClass, "VideoClip", g_vp_clip_source)) {
                        g_fn_vp_get_looping = reinterpret_cast<FnVpGetBool>(
                            g_il2cpp.GetValidatedMethodPointer(looping, "VideoPlayer.get_isLooping"));
                        g_fn_vp_get_source = reinterpret_cast<FnVpGetSource>(
                            g_il2cpp.GetValidatedMethodPointer(source, "VideoPlayer.get_source"));
                    }
                    if (!g_fn_vp_get_looping || !g_fn_vp_get_source) {
                        PerfFixLog("[WARN] Layer 7A: cannot verify clip source/looping; BGA experiments inactive.");
                    }
                }
            }

            g_fn_vp_get_clip = reinterpret_cast<FnVpGetClip>(
                g_il2cpp.ResolveMethodPointer(videoImg, kAnchors.nsUnityVideo, kAnchors.clsVideoPlayer, kAnchors.mtdVpGetClip, 0));
            g_fn_object_get_name = reinterpret_cast<FnObjectGetName>(
                g_il2cpp.ResolveMethodPointer(coreImg, kAnchors.nsUnity, kAnchors.clsUnityObject, kAnchors.mtdGetName, 0));

            const MethodInfo* getScene = g_il2cpp.FindMethodInfo(
                coreImg, kAnchors.nsUnity, kAnchors.clsGameObject, kAnchors.mtdGetScene, 0);
            Il2CppClass* sceneClass = g_il2cpp.FindClass(coreImg, kAnchors.nsSceneManagement, kAnchors.clsScene);
            const int32_t sceneSize = sceneClass ? g_il2cpp.GetArrayElementSize(sceneClass) : 0;
            if (getScene && sceneClass && g_il2cpp.GetMethodReturnClass(getScene) == sceneClass &&
                (sceneSize == static_cast<int32_t>(sizeof(Il2CppScene32)) ||
                 sceneSize == static_cast<int32_t>(sizeof(Il2CppScene64))) &&
                g_il2cpp.CanReadStrings()) {
                g_fn_component_get_game_object = reinterpret_cast<FnComponentGetGameObject>(
                    g_il2cpp.ResolveMethodPointer(coreImg, kAnchors.nsUnity, kAnchors.clsComponent, kAnchors.mtdGetGameObject, 0));
                g_fn_game_object_get_scene =
                    g_il2cpp.GetValidatedMethodPointer(getScene, "GameObject.get_scene");
                g_fn_scene_get_name = reinterpret_cast<FnSceneGetName>(
                    g_il2cpp.ResolveMethodPointer(coreImg, kAnchors.nsSceneManagement, kAnchors.clsScene, kAnchors.mtdGetName, 0));
                if (g_fn_component_get_game_object && g_fn_game_object_get_scene && g_fn_scene_get_name) {
                    g_scene_struct_size = sceneSize;
                    PerfFixLog("[OK] Layer 7: reflected Scene handle layout (size=%d bytes)", sceneSize);
                }
            }
        }

        if (const Il2CppImage* renderImg = g_il2cpp.FindImage(kAnchors.imgGameCommonRendering)) {
            fnSetBlur = g_il2cpp.ResolveMethodPointer(
                renderImg, kAnchors.nsGameCommonRendering, kAnchors.clsRuntimeRendererFeaturesAccess, kAnchors.mtdSetBlur, 3);

            // Layer 15: Idle URP post-process feature pruning (unobfuscated Game.Common.Rendering.dll).
            // Settings & Pass types are nested classes, so reflect them via get_Settings return type
            // and field-method inspection rather than top-level FindClass.
            if (g_cfg.managed_by_host || g_cfg.skip_idle_postprocess) {
                if (const MethodInfo* mi = g_il2cpp.FindMethodInfo(
                        renderImg, "", kAnchors.clsBlurFeature, kAnchors.mtdGetSettings, 0)) {
                    g_fn_blur_get_settings = reinterpret_cast<FnGetSettings0>(
                        g_il2cpp.GetValidatedMethodPointer(mi, "BlurRendererFeature::get_Settings(0)"));
                    Il2CppClass* settingsCls = g_il2cpp.GetMethodReturnClass(mi);
                    g_off_blur_amount = g_il2cpp.ResolveFieldOffset(settingsCls, kAnchors.fldBlurAmount);
                    if (g_fn_blur_get_settings && g_off_blur_amount >= 0) {
                        fnBlurAddPasses = g_il2cpp.ResolveMethodPointer(
                            renderImg, "", kAnchors.clsBlurFeature, kAnchors.mtdAddRenderPasses, 2);
                    }
                }

                if (const MethodInfo* mi = g_il2cpp.FindMethodInfo(
                        renderImg, "", kAnchors.clsCrtFeature, kAnchors.mtdGetSettings, 0)) {
                    g_fn_crt_get_settings = reinterpret_cast<FnGetSettings0>(
                        g_il2cpp.GetValidatedMethodPointer(mi, "CrtRendererFeature::get_Settings(0)"));
                    Il2CppClass* settingsCls = g_il2cpp.GetMethodReturnClass(mi);
                    g_off_crt_amount = g_il2cpp.ResolveFieldOffset(settingsCls, kAnchors.fldCrtAmount);
                    if (g_fn_crt_get_settings && g_off_crt_amount >= 0) {
                        fnCrtAddPasses = g_il2cpp.ResolveMethodPointer(
                            renderImg, "", kAnchors.clsCrtFeature, kAnchors.mtdAddRenderPasses, 2);
                    }
                }

                if (const MethodInfo* mi = g_il2cpp.FindMethodInfo(
                        renderImg, "", kAnchors.clsCaFeature, kAnchors.mtdGetSettings, 0)) {
                    g_fn_ca_get_settings = reinterpret_cast<FnGetSettings0>(
                        g_il2cpp.GetValidatedMethodPointer(mi, "ChromaticAberrationRendererFeature::get_Settings(0)"));
                    Il2CppClass* settingsCls = g_il2cpp.GetMethodReturnClass(mi);
                    g_off_ca_strength = g_il2cpp.ResolveFieldOffset(settingsCls, kAnchors.fldCaStrength);
                    if (g_fn_ca_get_settings && g_off_ca_strength >= 0) {
                        fnCaAddPasses = g_il2cpp.ResolveMethodPointer(
                            renderImg, "", kAnchors.clsCaFeature, kAnchors.mtdAddRenderPasses, 2);
                    }
                }

                if (const MethodInfo* mi = g_il2cpp.FindMethodInfo(
                        renderImg, "", kAnchors.clsGlitchFeature, kAnchors.mtdGetSettings, 0)) {
                    g_fn_glitch_get_settings = reinterpret_cast<FnGetSettings0>(
                        g_il2cpp.GetValidatedMethodPointer(mi, "AnalogGlitchRendererFeature::get_Settings(0)"));
                    Il2CppClass* settingsCls = g_il2cpp.GetMethodReturnClass(mi);
                    g_glitch_float_count = g_il2cpp.CollectInstanceFloatFieldOffsets(
                        settingsCls, g_off_glitch_floats, static_cast<int>(std::size(g_off_glitch_floats)));
                    if (g_fn_glitch_get_settings && g_glitch_float_count > 0) {
                        fnGlitchAddPasses = g_il2cpp.ResolveMethodPointer(
                            renderImg, "", kAnchors.clsGlitchFeature, kAnchors.mtdAddRenderPasses, 2);
                    }
                }

                Il2CppClass* glassFeatCls = g_il2cpp.FindClass(renderImg, "", kAnchors.clsGlassFeature);
                void* fnShouldRender = nullptr;
                if (g_il2cpp.FindInstanceFieldWithMethod(glassFeatCls, kAnchors.mtdShouldRender, 0,
                                                         g_off_glass_pass, fnShouldRender,
                                                         kAnchors.clsGlassFeature)) {
                    g_fn_glass_should_render = reinterpret_cast<FnShouldRender0>(fnShouldRender);
                    fnGlassAddPasses = g_il2cpp.ResolveMethodPointer(
                        renderImg, "", kAnchors.clsGlassFeature, kAnchors.mtdAddRenderPasses, 2);
                }
            }
        }

        traceFmodInit = FmodInitTraceRequested();
        const bool needAudioDeviceSync =
            g_cfg.managed_by_host || g_cfg.fix_fmod_audio_device_sync || g_cfg.fmod_auto_follow_default_device;
        const bool needFmodUpdate = needAudioDeviceSync || g_cfg.fix_fmod_spin_thread;
        if (const Il2CppImage* fmodImg = g_il2cpp.FindImage(kAnchors.imgFmodUnity)) {
            fnFmodSetDspBuffer = g_il2cpp.ResolveMethodPointer(
                fmodImg, kAnchors.nsFmod, kAnchors.clsFmodSystem, kAnchors.mtdSetDspBufferSize, 2);
            fnFmodGetDriverInfo = g_il2cpp.ResolveMethodPointer(
                fmodImg, kAnchors.nsFmod, kAnchors.clsFmodSystem, kAnchors.mtdGetDriverInfo, 7);
            if (traceFmodInit || needAudioDeviceSync) {
                fnFmodSetOutput = g_il2cpp.ResolveMethodPointer(
                    fmodImg, kAnchors.nsFmod, kAnchors.clsFmodSystem, kAnchors.mtdSetOutput, 1);
                fnFmodSetDriver = g_il2cpp.ResolveMethodPointer(
                    fmodImg, kAnchors.nsFmod, kAnchors.clsFmodSystem, kAnchors.mtdSetDriver, 1);
                fnFmodInit = g_il2cpp.ResolveMethodPointer(
                    fmodImg, kAnchors.nsFmod, kAnchors.clsFmodSystem, kAnchors.mtdInit, 3);
            }
            if (needAudioDeviceSync) {
                fnFmodRelease = g_il2cpp.ResolveMethodPointer(
                    fmodImg, kAnchors.nsFmod, kAnchors.clsFmodSystem, kAnchors.mtdRelease, 0);
                fnFmodSetCallbackRaw = g_il2cpp.ResolveMethodPointer(
                    fmodImg, kAnchors.nsFmod, kAnchors.clsFmodSystem, kAnchors.mtdSetCallbackRaw, 2);
            }
            if (needFmodUpdate) {
                fnFmodUpdate = g_il2cpp.ResolveMethodPointer(
                    fmodImg, kAnchors.nsFmod, kAnchors.clsFmodSystem, kAnchors.mtdFmodUpdate, 0);
            }
            if (traceFmodInit) {
                fnFmodGetNumDrivers = g_il2cpp.ResolveMethodPointer(
                    fmodImg, kAnchors.nsFmod, kAnchors.clsFmodSystem, kAnchors.mtdGetNumDrivers, 1);
                fnFmodSetSoftwareFormat = g_il2cpp.ResolveMethodPointer(
                    fmodImg, kAnchors.nsFmod, kAnchors.clsFmodSystem, kAnchors.mtdSetSoftwareFormat, 3);
                fnFmodGetDspBuffer = g_il2cpp.ResolveMethodPointer(
                    fmodImg, kAnchors.nsFmod, kAnchors.clsFmodSystem, kAnchors.mtdGetDspBufferSize, 2);
            }
        }

        if (needAudioDeviceSync && g_il2cpp.CanReadStrings() && g_il2cpp.CanCreateStrings()) {
            fnPlayerPrefsGetString = g_il2cpp.ResolveMethodPointer(
                coreImg, kAnchors.nsUnity, kAnchors.clsPlayerPrefs, kAnchors.mtdGetString, 2);
            fnPlayerPrefsSetString = g_il2cpp.ResolveMethodPointer(
                coreImg, kAnchors.nsUnity, kAnchors.clsPlayerPrefs, kAnchors.mtdSetString, 2);
            g_fn_playerprefs_get_int = reinterpret_cast<FnPlayerPrefsGetInt>(
                g_il2cpp.ResolveMethodPointer(coreImg, kAnchors.nsUnity, kAnchors.clsPlayerPrefs, kAnchors.mtdGetInt, 2));
        }

        if (const Il2CppImage* urpImg = g_il2cpp.FindImage(kAnchors.imgUrpRuntime)) {
            fnCreateRgTexture6 = g_il2cpp.ResolveMethodByParamTypeSubstring(
                urpImg, kAnchors.nsUrp, kAnchors.clsUniversalRenderer,
                kAnchors.mtdCreateRenderGraphTexture, 6, 1, kAnchors.typeSubRtDesc);
        }

        if (gameImg) {
            fnGameSceneOnDestroy = g_il2cpp.ResolveMethodPointer(
                gameImg, kAnchors.nsGameScenes, kAnchors.clsGameScene, kAnchors.mtdOnDestroy, 0);
            fnGameSceneUpdate = g_il2cpp.ResolveMethodPointer(
                gameImg, kAnchors.nsGameScenes, kAnchors.clsGameScene, kAnchors.mtdUpdate, 0);
            fnC2dVpOnDestroy = g_il2cpp.ResolveMethodPointer(
                gameImg, kAnchors.nsGameUi, kAnchors.clsC2DVideoPlayer, kAnchors.mtdOnDestroy, 0);
            fnMeshVpOnDestroy = g_il2cpp.ResolveMethodPointer(
                gameImg, kAnchors.nsGameUi, kAnchors.clsGenericMeshVideoPlayer, kAnchors.mtdOnDestroy, 0);
            fnJudgeLineOnDisable = g_il2cpp.ResolveMethodPointer(
                gameImg, "", kAnchors.clsJudgementLineMeshEffect, kAnchors.mtdOnDisable, 0);

            // Layer 14: Obfuscation-proof structural reflection for BackgroundDiamond & JudgementLineMeshEffect
            if (g_cfg.managed_by_host || g_cfg.vfx_blur_mode > 0) {
                static constexpr const char* kRgEntryParams[2] = {"RenderGraph", "ContextContainer"};
                static constexpr const char* kBlurStepParams[5] = {
                    "RenderGraph", "String", "TextureHandle", "TextureHandle", "Int32"
                };
                Il2CppClass* diamondCls = g_il2cpp.FindClass(gameImg, "", kAnchors.clsBackgroundDiamond);
                if (diamondCls) {
                    fnDiamondRecordRg = g_il2cpp.ResolveUniqueMethodByParamTypeSubstrings(
                        diamondCls, 2, kRgEntryParams, "BackgroundDiamond.RecordRG");
                    fnDiamondBlurStep = g_il2cpp.ResolveUniqueMethodByParamTypeSubstrings(
                        diamondCls, 5, kBlurStepParams, "BackgroundDiamond.BlurStep");
                }
                Il2CppClass* jlineCls = g_il2cpp.FindClass(gameImg, "", kAnchors.clsJudgementLineMeshEffect);
                if (jlineCls) {
                    fnJLineRecordRg = g_il2cpp.ResolveUniqueMethodByParamTypeSubstrings(
                        jlineCls, 2, kRgEntryParams, "JudgementLineMeshEffect.RecordRG");
                    fnJLineBlurStep = g_il2cpp.ResolveUniqueMethodByParamTypeSubstrings(
                        jlineCls, 5, kBlurStepParams, "JudgementLineMeshEffect.BlurStep");
                }
            }
        }

        DiscoverDynamicLayouts(g_il2cpp, coreImg, gameImg, gameInputImg, miGetCursorLockMode);
        if (g_cfg.optimize_video_player && (!g_fn_component_get_game_object || !g_fn_game_object_get_scene ||
            !g_fn_scene_get_name || (g_scene_struct_size != 4 && g_scene_struct_size != 8) ||
            !g_fn_vp_get_clip || !g_fn_object_get_name || g_unity_obj_cached_ptr_offset < 0)) {
            PerfFixLog("[WARN] Layer 7: cannot resolve VideoPlayer scene/clip identity; leaving skipOnDrop unchanged.");
        }
    }

    if (g_stop_init.load(std::memory_order_acquire)) {
        return 0;
    }

    if (!fnImUpdate) {
        PerfFixLog("[ERROR] Essential symbol InputManager.Update could not be resolved; aborting.");
        return 0;
    }

    // 5. Serialize MinHook installation across coexisting proxy DLLs so two independent
    //    MinHook instances never call SuspendThread concurrently.
    HANDLE hookMutex = CreateMutexW(nullptr, FALSE, kAnchors.hookInitMutexName);
    bool mutexLocked = false;
    if (hookMutex) {
        DWORD wr = WaitForSingleObject(hookMutex, kHookMutexTimeoutMs);
        mutexLocked = (wr == WAIT_OBJECT_0 || wr == WAIT_ABANDONED);
    }
    auto releaseMutex = [&]() {
        if (hookMutex) {
            if (mutexLocked) ReleaseMutex(hookMutex);
            CloseHandle(hookMutex);
            hookMutex = nullptr;
            mutexLocked = false;
        }
    };

    if (g_stop_init.load(std::memory_order_acquire)) {
        releaseMutex();
        return 0;
    }

    MH_STATUS initSt = MH_Initialize();
    if (initSt != MH_OK) {
        releaseMutex();
        PerfFixLog("[ERROR] MH_Initialize failed: status=%d", static_cast<int>(initSt));
        return 0;
    }
    g_minhook_initialized.store(true, std::memory_order_release);

    int installed = 0;
    if (TryCreateHook("InputManager.Update", fnImUpdate,
                      reinterpret_cast<void*>(&Hook_InputManager_Update),
                      reinterpret_cast<void**>(&g_orig_im_update))) ++installed;

    if (TryCreateHook("InputManager.OnInputSystemEvent", fnOnEvent,
                      reinterpret_cast<void*>(&Hook_OnInputSystemEvent),
                      reinterpret_cast<void**>(&g_orig_on_input_event))) ++installed;

    if (((g_cfg.managed_by_host || g_cfg.coalesce_menu_mouse) && g_ring_layout_ready) || g_cfg.log_hitch_ms > 0) {
        if (TryCreateHook("InputSystem.Update", fnInputSysUpdate,
                          reinterpret_cast<void*>(&Hook_InputSystem_Update),
                          reinterpret_cast<void**>(&g_orig_input_system_update))) ++installed;
    }

    if (g_cfg.managed_by_host || g_cfg.fix_physics_raycast) {
        if (TryCreateHook("Physics.SyncTransforms", fnSyncTransforms,
                          reinterpret_cast<void*>(&Hook_Physics_SyncTransforms),
                          reinterpret_cast<void**>(&g_orig_sync_transforms))) ++installed;
        if (TryCreateHook("Physics.RaycastNonAlloc(Ray,...)", fnRaycast4,
                          reinterpret_cast<void*>(&Hook_Physics_RaycastNonAlloc4),
                          reinterpret_cast<void**>(&g_orig_raycast_non_alloc))) ++installed;
        if (TryCreateHook("Camera.ScreenPointToRay(Vector3)", fnCameraScreenToRay,
                          reinterpret_cast<void*>(&Hook_Camera_ScreenPointToRay1),
                          reinterpret_cast<void**>(&g_orig_camera_screen_to_ray))) ++installed;
    }

    if (g_cfg.managed_by_host || g_cfg.fix_cursor_spam) {
        if (TryCreateHook("Cursor.set_visible", fnCursorSetVisible,
                          reinterpret_cast<void*>(&Hook_Cursor_set_visible),
                          reinterpret_cast<void**>(&g_orig_cursor_set_visible))) ++installed;
        if (TryCreateHook("Cursor.set_lockState", fnCursorSetLockState,
                          reinterpret_cast<void*>(&Hook_Cursor_set_lockState),
                          reinterpret_cast<void**>(&g_orig_cursor_set_lock_state))) ++installed;
    }

    if (g_cfg.managed_by_host || g_cfg.cache_display_metrics) {
        if (TryCreateHook("Display.get_main", fnDisplayGetMain,
                          reinterpret_cast<void*>(&Hook_Display_get_main),
                          reinterpret_cast<void**>(&g_orig_display_get_main))) ++installed;
        if (TryCreateHook("Display.get_systemWidth", fnDisplaySysW,
                          reinterpret_cast<void*>(&Hook_Display_get_systemWidth),
                          reinterpret_cast<void**>(&g_orig_display_get_sys_width))) ++installed;
        if (TryCreateHook("Display.get_systemHeight", fnDisplaySysH,
                          reinterpret_cast<void*>(&Hook_Display_get_systemHeight),
                          reinterpret_cast<void**>(&g_orig_display_get_sys_height))) ++installed;
        if (TryCreateHook("Screen.get_width", fnScreenW,
                          reinterpret_cast<void*>(&Hook_Screen_get_width),
                          reinterpret_cast<void**>(&g_orig_screen_get_width))) ++installed;
        if (TryCreateHook("Screen.get_height", fnScreenH,
                          reinterpret_cast<void*>(&Hook_Screen_get_height),
                          reinterpret_cast<void**>(&g_orig_screen_get_height))) ++installed;
        if (TryCreateHook("Application.get_platform", fnAppGetPlatform,
                          reinterpret_cast<void*>(&Hook_Application_get_platform),
                          reinterpret_cast<void**>(&g_orig_app_get_platform))) ++installed;
    }
    if (!g_orig_display_get_main) g_orig_display_get_main = reinterpret_cast<FnDisplayGetMain>(fnDisplayGetMain);
    if (!g_orig_screen_get_width) g_orig_screen_get_width = reinterpret_cast<FnScreenGetDim>(fnScreenW);
    if (!g_orig_screen_get_height) g_orig_screen_get_height = reinterpret_cast<FnScreenGetDim>(fnScreenH);

    if (g_cfg.managed_by_host || g_cfg.batch_gameplay_visuals) {
        if (TryCreateHook("Transform.get_position", fnTransformGetPos,
                          reinterpret_cast<void*>(&Hook_Transform_get_position),
                          reinterpret_cast<void**>(&g_orig_transform_get_pos))) ++installed;
        if (TryCreateHook("Transform.get_localPosition", fnTransformGetLocalPos,
                          reinterpret_cast<void*>(&Hook_Transform_get_localPosition),
                          reinterpret_cast<void**>(&g_orig_transform_get_local_pos))) ++installed;
        if (TryCreateHook("Transform.set_localPosition", fnTransformSetLocalPos,
                          reinterpret_cast<void*>(&Hook_Transform_set_localPosition),
                          reinterpret_cast<void**>(&g_orig_transform_set_local_pos))) ++installed;
        if (TryCreateHook("Material.SetFloat(int,float)", fnMatSetFloat,
                          reinterpret_cast<void*>(&Hook_Material_SetFloat),
                          reinterpret_cast<void**>(&g_orig_material_set_float))) ++installed;
        if (TryCreateHook("Material.SetTextureOffset(int,Vector2)", fnMatSetTexOffset,
                          reinterpret_cast<void*>(&Hook_Material_SetTextureOffset),
                          reinterpret_cast<void**>(&g_orig_material_set_tex_offset))) ++installed;
        if (TryCreateHook("Material.set_color", fnMatSetColor,
                          reinterpret_cast<void*>(&Hook_Material_set_color),
                          reinterpret_cast<void**>(&g_orig_material_set_color))) ++installed;
        if (TryCreateHook("Component.get_transform", fnComponentGetTransform,
                          reinterpret_cast<void*>(&Hook_Component_get_transform),
                          reinterpret_cast<void**>(&g_orig_component_get_transform))) ++installed;
    }

    if ((g_cfg.managed_by_host || g_cfg.fix_audio_thread_leak || g_cfg.fix_boss_vfx_keyword_thrash) && fnGameSceneOnDestroy) {
        if (TryCreateHook("GameScene.OnDestroy", fnGameSceneOnDestroy,
                          reinterpret_cast<void*>(&Hook_GameScene_OnDestroy),
                          reinterpret_cast<void**>(&g_orig_gamescene_ondestroy))) ++installed;
    }

    if ((g_cfg.managed_by_host || g_cfg.fix_boss_vfx_keyword_thrash) &&
        fnGameSceneUpdate && fnMatDisableLocalKw && fnMatEnableLocalKw) {
        if (TryCreateHook("GameScene.Update", fnGameSceneUpdate,
                          reinterpret_cast<void*>(&Hook_GameScene_Update),
                          reinterpret_cast<void**>(&g_orig_gamescene_update))) ++installed;
        if (TryCreateHook("Material.DisableKeyword(LocalKeyword)", fnMatDisableLocalKw,
                          reinterpret_cast<void*>(&Hook_Material_DisableLocalKeyword),
                          reinterpret_cast<void**>(&g_orig_mat_disable_local_kw))) ++installed;
        if (TryCreateHook("Material.EnableKeyword(LocalKeyword)", fnMatEnableLocalKw,
                          reinterpret_cast<void*>(&Hook_Material_EnableLocalKeyword),
                          reinterpret_cast<void**>(&g_orig_mat_enable_local_kw))) ++installed;
        if (fnMatSetLocalKw) {
            if (TryCreateHook("Material.SetKeyword(LocalKeyword,bool)", fnMatSetLocalKw,
                              reinterpret_cast<void*>(&Hook_Material_SetLocalKeyword),
                              reinterpret_cast<void**>(&g_orig_mat_set_local_kw))) ++installed;
        }
        if (fnMatIsLocalKwEnabled) {
            if (TryCreateHook("Material.IsKeywordEnabled(LocalKeyword)", fnMatIsLocalKwEnabled,
                              reinterpret_cast<void*>(&Hook_Material_IsLocalKeywordEnabled),
                              reinterpret_cast<void**>(&g_orig_mat_is_local_kw_enabled))) ++installed;
        }
        if (fnMatSetShader) {
            if (TryCreateHook("Material.set_shader", fnMatSetShader,
                              reinterpret_cast<void*>(&Hook_Material_set_shader),
                              reinterpret_cast<void**>(&g_orig_mat_set_shader))) ++installed;
        }
    }

    if ((g_cfg.managed_by_host || g_cfg.boss_vfx_rt_scale < 100 || g_cfg.judgement_vfx_rt_scale < 100 ||
         g_cfg.vfx_blur_mode > 0) &&
        fnCreateRgTexture6 && g_rt_desc_size > 0) {
        if (TryCreateHook("UniversalRenderer.CreateRenderGraphTexture(RenderTextureDescriptor)", fnCreateRgTexture6,
                          reinterpret_cast<void*>(&Hook_UniversalRenderer_CreateRenderGraphTexture),
                          reinterpret_cast<void**>(&g_orig_create_rg_texture))) ++installed;
    }

    if (g_cfg.managed_by_host || g_cfg.optimize_video_player) {
        if (TryCreateHook("VideoPlayer.set_targetTexture", fnVpSetTargetTexture,
                          reinterpret_cast<void*>(&Hook_VideoPlayer_set_targetTexture),
                          reinterpret_cast<void**>(&g_orig_vp_set_target_texture))) ++installed;
        if (TryCreateHook("VideoPlayer.Prepare", fnVpPrepare,
                          reinterpret_cast<void*>(&Hook_VideoPlayer_Prepare),
                          reinterpret_cast<void**>(&g_orig_vp_prepare))) ++installed;
        if (TryCreateHook("VideoPlayer.Play", fnVpPlay,
                          reinterpret_cast<void*>(&Hook_VideoPlayer_Play),
                          reinterpret_cast<void**>(&g_orig_vp_play))) ++installed;
    }

    if ((g_cfg.managed_by_host || g_cfg.reduce_post_process_blur) && fnSetBlur) {
        if (TryCreateHook("RuntimeRendererFeaturesAccess.SetBlur", fnSetBlur,
                          reinterpret_cast<void*>(&Hook_RuntimeRendererFeaturesAccess_SetBlur),
                          reinterpret_cast<void**>(&g_orig_set_blur))) ++installed;
    }

    if ((g_cfg.managed_by_host || g_cfg.fix_rt_leak) && g_fn_unity_obj_destroy) {
        if (g_c2d_vp_rt_fields.IsValid() && fnC2dVpOnDestroy) {
            if (TryCreateHook("C2DVideoPlayer.OnDestroy", fnC2dVpOnDestroy,
                              reinterpret_cast<void*>(&Hook_C2DVideoPlayer_OnDestroy),
                              reinterpret_cast<void**>(&g_orig_c2d_vp_ondestroy))) ++installed;
        }
        if (g_mesh_vp_rt_fields.IsValid() && fnMeshVpOnDestroy) {
            if (TryCreateHook("GenericMeshVideoPlayer.OnDestroy", fnMeshVpOnDestroy,
                              reinterpret_cast<void*>(&Hook_GenericMeshVideoPlayer_OnDestroy),
                              reinterpret_cast<void**>(&g_orig_mesh_vp_ondestroy))) ++installed;
        }
        if (g_judgeline_rt_fields.IsValid() && fnJudgeLineOnDisable) {
            if (TryCreateHook("JudgementLineMeshEffect.OnDisable", fnJudgeLineOnDisable,
                              reinterpret_cast<void*>(&Hook_JudgementLineMeshEffect_OnDisable),
                              reinterpret_cast<void**>(&g_orig_judgeline_ondisable))) ++installed;
        }
    }

    if (fnFmodSetDspBuffer) {
        if (TryCreateHook("FMOD.System.setDSPBufferSize", fnFmodSetDspBuffer,
                          reinterpret_cast<void*>(&Hook_FmodSystem_setDSPBufferSize),
                          reinterpret_cast<void**>(&g_orig_fmod_set_dsp_buffer))) ++installed;
    }

    g_fmod_init_trace_enabled = traceFmodInit;
    const bool fmodRateHook = fnFmodGetDriverInfo &&
        TryCreateHook("FMOD.System.getDriverInfo [rate compatibility]", fnFmodGetDriverInfo,
                      reinterpret_cast<void*>(&Hook_FmodGetDriverInfo),
                      reinterpret_cast<void**>(&g_orig_fmod_get_driver_info));
    if (fmodRateHook) ++installed;
    if (!fmodRateHook) {
        PerfFixLog("[WARN] FMOD sample-rate compatibility hook unavailable.");
    }

    const bool installAudioDeviceSync =
        g_cfg.managed_by_host || g_cfg.fix_fmod_audio_device_sync || g_cfg.fmod_auto_follow_default_device;
    bool hookedFmodSetOutput = false;
    bool hookedFmodSetDriver = false;
    bool hookedFmodInit = false;

    if (installAudioDeviceSync || traceFmodInit) {
        if (fnFmodSetOutput && TryCreateHook("FMOD.System.setOutput", fnFmodSetOutput,
                                             reinterpret_cast<void*>(&Hook_FmodSetOutput),
                                             reinterpret_cast<void**>(&g_orig_fmod_set_output))) {
            hookedFmodSetOutput = true;
            ++installed;
        }
        if (fnFmodSetDriver && TryCreateHook("FMOD.System.setDriver", fnFmodSetDriver,
                                             reinterpret_cast<void*>(&Hook_FmodSetDriver),
                                             reinterpret_cast<void**>(&g_orig_fmod_set_driver))) {
            hookedFmodSetDriver = true;
            ++installed;
        }
        if (fnFmodInit && TryCreateHook("FMOD.System.init", fnFmodInit,
                                        reinterpret_cast<void*>(&Hook_FmodInit),
                                        reinterpret_cast<void**>(&g_orig_fmod_init))) {
            hookedFmodInit = true;
            ++installed;
        }
    }

    bool hookedFmodUpdate = false;
    if (installAudioDeviceSync) {
        int l12Hooks = (hookedFmodSetOutput ? 1 : 0) + (hookedFmodSetDriver ? 1 : 0) + (hookedFmodInit ? 1 : 0);
        if (fnFmodRelease && TryCreateHook("FMOD.System.release", fnFmodRelease,
                                           reinterpret_cast<void*>(&Hook_FmodRelease),
                                           reinterpret_cast<void**>(&g_orig_fmod_release))) {
            ++l12Hooks;
            ++installed;
        }
        if (fnFmodSetCallbackRaw && TryCreateHook("FMOD.System.setCallbackRaw", fnFmodSetCallbackRaw,
                                                  reinterpret_cast<void*>(&Hook_FmodSetCallbackRaw),
                                                  reinterpret_cast<void**>(&g_orig_fmod_set_callback_raw))) {
            ++l12Hooks;
            ++installed;
        }
        if (fnFmodUpdate && TryCreateHook("FMOD.System.update", fnFmodUpdate,
                                          reinterpret_cast<void*>(&Hook_FmodUpdate),
                                          reinterpret_cast<void**>(&g_orig_fmod_update))) {
            hookedFmodUpdate = true;
            ++l12Hooks;
            ++installed;
        }
        if (fnPlayerPrefsGetString && TryCreateHook("PlayerPrefs.GetString", fnPlayerPrefsGetString,
                                                    reinterpret_cast<void*>(&Hook_PlayerPrefs_GetString),
                                                    reinterpret_cast<void**>(&g_orig_playerprefs_get_string))) {
            ++l12Hooks;
            ++installed;
        }
        if (fnPlayerPrefsSetString && TryCreateHook("PlayerPrefs.SetString", fnPlayerPrefsSetString,
                                                    reinterpret_cast<void*>(&Hook_PlayerPrefs_SetString),
                                                    reinterpret_cast<void**>(&g_orig_playerprefs_set_string))) {
            ++l12Hooks;
            ++installed;
        }
        // If ifapp_fmod_native.dll is already loaded (e.g. BepInEx 6 late-attach), hook its native FMOD system
        // callback directly in pass-through mode so device events are received even if setCallbackRaw already ran.
        if (HMODULE nativeBridge = GetModuleHandleW(L"ifapp_fmod_native.dll")) {
            using FnGetSysCb = void* (*)();
            auto fnGetSysCb = reinterpret_cast<FnGetSysCb>(
                GetProcAddress(nativeBridge, "ifapp_fmod_native_get_system_callback"));
            if (fnGetSysCb) {
                if (void* nativeCb = fnGetSysCb()) {
                    if (TryCreateHook("ifapp_fmod_native_system_callback", nativeCb,
                                      reinterpret_cast<void*>(&Hook_NativeFmodSystemCallback),
                                      reinterpret_cast<void**>(&g_orig_native_fmod_sys_cb))) {
                        g_hooked_native_fmod_cb_target = nativeCb;
                        ++l12Hooks;
                        ++installed;
                    }
                }
            }
        }
        PerfFixLog("[INFO] Layer 12: FMOD WASAPI audio device sync registered %d hooks (12A_sync=%d, 12B_auto_follow=%d, native_cb_hooked=%d).",
                   l12Hooks,
                   g_cfg.fix_fmod_audio_device_sync ? 1 : 0,
                   g_cfg.fmod_auto_follow_default_device ? 1 : 0,
                   g_hooked_native_fmod_cb_target ? 1 : 0);
    }

    if (traceFmodInit) {
        int traceHooks = (fmodRateHook ? 1 : 0) + (hookedFmodSetOutput ? 1 : 0) +
                         (hookedFmodSetDriver ? 1 : 0) + (hookedFmodInit ? 1 : 0);
        if (fnFmodGetNumDrivers && TryCreateHook("FMOD.System.getNumDrivers [trace]", fnFmodGetNumDrivers,
                                                 reinterpret_cast<void*>(&Hook_FmodGetNumDrivers),
                                                 reinterpret_cast<void**>(&g_orig_fmod_get_num_drivers))) { ++traceHooks; ++installed; }
        if (fnFmodSetSoftwareFormat && TryCreateHook("FMOD.System.setSoftwareFormat [trace]", fnFmodSetSoftwareFormat,
                                                      reinterpret_cast<void*>(&Hook_FmodSetSoftwareFormat),
                                                      reinterpret_cast<void**>(&g_orig_fmod_set_software_format))) { ++traceHooks; ++installed; }
        if (fnFmodGetDspBuffer && TryCreateHook("FMOD.System.getDSPBufferSize [trace]", fnFmodGetDspBuffer,
                                                 reinterpret_cast<void*>(&Hook_FmodGetDspBufferSize),
                                                 reinterpret_cast<void**>(&g_orig_fmod_get_dsp_buffer))) { ++traceHooks; ++installed; }
        PerfFixLog("[INFO] FMOD init tracing requested: registered %d/7 trace points.", traceHooks);
    }

    // Layer 13: FMOD-UpdateThread 120 Hz busy-spin fix
    if (g_cfg.managed_by_host || g_cfg.fix_fmod_spin_thread) {
        if (!hookedFmodUpdate && fnFmodUpdate &&
            TryCreateHook("FMOD.System.update [L13]", fnFmodUpdate,
                          reinterpret_cast<void*>(&Hook_FmodUpdate),
                          reinterpret_cast<void**>(&g_orig_fmod_update))) {
            hookedFmodUpdate = true;
            ++installed;
        }
        EnsureIfappTimeNativeHooked(false);
        if (g_fmod_spin_hook_state.load(std::memory_order_acquire) == 2) {
            ++installed;
        }
    }

    // Layer 14: Gameplay VFX blur-pass collapse & optional half-rate cadence
    if (g_cfg.managed_by_host || g_cfg.vfx_blur_mode > 0) {
        int l14Hooks = 0;
        if (fnDiamondRecordRg && fnDiamondBlurStep) {
            if (TryCreateHook("BackgroundDiamond.RecordRG [L14]", fnDiamondRecordRg,
                              reinterpret_cast<void*>(&Hook_BackgroundDiamond_RecordRG),
                              reinterpret_cast<void**>(&g_orig_diamond_rg))) {
                ++l14Hooks;
                ++installed;
            }
            if (TryCreateHook("BackgroundDiamond.BlurStep [L14]", fnDiamondBlurStep,
                              reinterpret_cast<void*>(&Hook_BackgroundDiamond_BlurStep),
                              reinterpret_cast<void**>(&g_orig_diamond_blur))) {
                ++l14Hooks;
                ++installed;
            }
        }
        if (fnJLineRecordRg && fnJLineBlurStep) {
            if (TryCreateHook("JudgementLineMeshEffect.RecordRG [L14]", fnJLineRecordRg,
                              reinterpret_cast<void*>(&Hook_JudgementLine_RecordRG),
                              reinterpret_cast<void**>(&g_orig_jline_rg))) {
                ++l14Hooks;
                ++installed;
            }
            if (TryCreateHook("JudgementLineMeshEffect.BlurStep [L14]", fnJLineBlurStep,
                              reinterpret_cast<void*>(&Hook_JudgementLine_BlurStep),
                              reinterpret_cast<void**>(&g_orig_jline_blur))) {
                ++l14Hooks;
                ++installed;
            }
        }
        PerfFixLog("[INFO] Layer 14: VFX blur collapse registered %d/4 hooks (mode=%d).",
                   l14Hooks, g_cfg.vfx_blur_mode);
    }

    // Layer 15: Lossless idle URP post-process feature pruning + one-shot RenderObjects audit
    if (g_cfg.managed_by_host || g_cfg.skip_idle_postprocess) {
        int l15Hooks = 0;
        if (fnBlurAddPasses && TryCreateHook("BlurRendererFeature.AddRenderPasses [L15]", fnBlurAddPasses,
                                             reinterpret_cast<void*>(&Hook_Blur_AddRenderPasses),
                                             reinterpret_cast<void**>(&g_orig_blur_add_passes))) {
            ++l15Hooks;
            ++installed;
        }
        if (fnCrtAddPasses && TryCreateHook("CrtRendererFeature.AddRenderPasses [L15]", fnCrtAddPasses,
                                            reinterpret_cast<void*>(&Hook_Crt_AddRenderPasses),
                                            reinterpret_cast<void**>(&g_orig_crt_add_passes))) {
            ++l15Hooks;
            ++installed;
        }
        if (fnCaAddPasses && TryCreateHook("ChromaticAberrationRendererFeature.AddRenderPasses [L15]", fnCaAddPasses,
                                           reinterpret_cast<void*>(&Hook_Ca_AddRenderPasses),
                                           reinterpret_cast<void**>(&g_orig_ca_add_passes))) {
            ++l15Hooks;
            ++installed;
        }
        if (fnGlitchAddPasses && TryCreateHook("AnalogGlitchRendererFeature.AddRenderPasses [L15]", fnGlitchAddPasses,
                                               reinterpret_cast<void*>(&Hook_Glitch_AddRenderPasses),
                                               reinterpret_cast<void**>(&g_orig_glitch_add_passes))) {
            ++l15Hooks;
            ++installed;
        }
        if (fnGlassAddPasses && TryCreateHook("GlassEffectRendererFeature.AddRenderPasses [L15]", fnGlassAddPasses,
                                              reinterpret_cast<void*>(&Hook_Glass_AddRenderPasses),
                                              reinterpret_cast<void**>(&g_orig_glass_add_passes))) {
            ++l15Hooks;
            ++installed;
        }
        PerfFixLog("[INFO] Layer 15: idle post-process pruning registered %d/5 feature hooks (glitchFloats=%d).",
                   l15Hooks, g_glitch_float_count);
    }

    MH_STATUS enSt = MH_EnableHook(MH_ALL_HOOKS);
    releaseMutex();
    if (enSt != MH_OK) {
        PerfFixLog("[ERROR] MH_EnableHook failed: status=%d", static_cast<int>(enSt));
        if (g_minhook_initialized.exchange(false, std::memory_order_acq_rel)) {
            MH_Uninitialize();
        }
        return 0;
    }

    PerfFixLog("[READY] Installed and activated %d optimization hooks. Init thread exiting (no init thread remains; async log worker is created only when logging is used).",
               installed);
    return 0;
}

} // namespace

void StartPerfFixInitThread() {
    if (g_init_started.exchange(true, std::memory_order_acq_rel)) {
        return;
    }
    g_stop_init.store(false, std::memory_order_release);
    g_init_thread = CreateThread(nullptr, 0, InitThreadProc, nullptr, 0, nullptr);
    if (!g_init_thread) {
        g_init_started.store(false, std::memory_order_release);
    }
}

int32_t StartPerfFixWithExternalConfig(const PerfFixExternalConfig* cfg) {
    if (!mousefix::IsValidExternalConfigHeader(cfg)) {
        return kPerfFixInitInvalidArg;
    }
    if (g_init_started.exchange(true, std::memory_order_acq_rel)) {
        return kPerfFixInitAlreadyActive;
    }
    if (!AcquireProcessSingletonGuard()) {
        g_init_started.store(false, std::memory_order_release);
        return kPerfFixInitAlreadyActive;
    }

    ApplyExternalPerfFixConfig(*cfg, true);
    SetPerfFixLogCallback(cfg->log_callback);

    g_stop_init.store(false, std::memory_order_release);
    g_init_thread = CreateThread(nullptr, 0, InitThreadProc, nullptr, 0, nullptr);
    if (!g_init_thread) {
        ClearPerfFixLogCallback();
        if (g_instance_event) {
            CloseHandle(g_instance_event);
            g_instance_event = nullptr;
        }
        g_init_started.store(false, std::memory_order_release);
        return kPerfFixInitThreadFailed;
    }
    return kPerfFixInitStarted;
}

int32_t UpdatePerfFixRuntimeConfig(const PerfFixExternalConfig* cfg) {
    if (!mousefix::IsValidExternalConfigHeader(cfg)) {
        return kPerfFixInitInvalidArg;
    }
    ApplyExternalPerfFixConfig(*cfg, false);
    PerfFixLog("[INFO] Live runtime config updated from host: enabled=%d, L1=%d, L2=%d, L3=%d, L4=%d, L5=%d, L6=%d, "
               "L7_vid=%d(cap=%d,maxH=%d,blur=%d), L8_rt=%d, L9_dsp=%dx%d, L10_boss_kw=%d, L11_vfx_rt=%d%%/%d%%, "
               "L12_audio=%d(auto=%d), L13_spin=%d, L14_vfx_blur=%d, L15_idle_pp=%d, stats=%ds, hitch=%dms",
               g_cfg.enabled ? 1 : 0,
               g_cfg.fix_physics_raycast ? 1 : 0,
               g_cfg.fix_cursor_spam ? 1 : 0,
               g_cfg.cache_display_metrics ? 1 : 0,
               g_cfg.coalesce_menu_mouse ? 1 : 0,
               g_cfg.batch_gameplay_visuals ? 1 : 0,
               g_cfg.fix_audio_thread_leak ? 1 : 0,
               g_cfg.optimize_video_player ? 1 : 0,
               g_cfg.video_rt_cap_to_screen ? 1 : 0,
               g_cfg.video_rt_max_height,
               g_cfg.reduce_post_process_blur ? 1 : 0,
               g_cfg.fix_rt_leak ? 1 : 0,
               g_cfg.fmod_dsp_buffer_length,
               g_cfg.fmod_dsp_num_buffers,
               g_cfg.fix_boss_vfx_keyword_thrash ? 1 : 0,
               g_cfg.boss_vfx_rt_scale,
               g_cfg.judgement_vfx_rt_scale,
               g_cfg.fix_fmod_audio_device_sync ? 1 : 0,
               g_cfg.fmod_auto_follow_default_device ? 1 : 0,
               g_cfg.fix_fmod_spin_thread ? 1 : 0,
               g_cfg.vfx_blur_mode,
               g_cfg.skip_idle_postprocess ? 1 : 0,
               g_cfg.log_stats_interval_sec,
               g_cfg.log_hitch_ms);
    return kPerfFixInitStarted;
}

int32_t ShutdownPerfFix() {
    g_stop_init.store(true, std::memory_order_release);
    bool initStopped = true;
    if (g_init_thread) {
        const DWORD waitResult = WaitForSingleObject(g_init_thread, 2000);
        if (waitResult == WAIT_OBJECT_0) {
            CloseHandle(g_init_thread);
            g_init_thread = nullptr;
        } else {
            // Keep both the handle and the active-init flag.  Closing the handle
            // here would make a still-running reflection/MinHook thread invisible
            // and allow a second initialization to race with it.
            initStopped = false;
        }
    }
    if (initStopped) {
        g_init_started.store(false, std::memory_order_release);
    }
    if (initStopped && g_minhook_initialized.exchange(false, std::memory_order_acq_rel)) {
        MH_DisableHook(MH_ALL_HOOKS);
        MH_Uninitialize();
    }
    const bool logWorkerStopped = ClosePerfFixLog();
    if (initStopped && logWorkerStopped) {
        ClearPerfFixLogCallback();
    }
    if (initStopped && logWorkerStopped && g_instance_event) {
        CloseHandle(g_instance_event);
        g_instance_event = nullptr;
    }
    return (initStopped && logWorkerStopped) ? 0 : 1;
}
