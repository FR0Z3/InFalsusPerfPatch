# Changelog

## 1.6.0
- **Layer 13 — `FMOD-UpdateThread` 120 Hz Busy-Spin Fix (Default ON, 100% Lossless)**:
  - Disassembly of `Game.Audio.dll!_k._jG::_dtA` (`v1.5.0b @ 0x36f4d0`) proved the audio background thread polls `ifapp_time_native.dll!ifapp_time_native_now_ticks()` in a tight 120 Hz loop with **zero `Thread.Sleep`**, pinning 1 CPU core at 100% for the entire session.
  - Hooks `FMOD.System.update` (sole caller `_dtA`) + `ifapp_time_native_now_ticks` (unobfuscated C export) to yield 1 ms slices via `NtDelayExecution` strictly on `FMOD-UpdateThread` while >1.5 ms remains before the next 8.333 ms beat — dropping thread CPU from `~100%` to `< 2%` with zero audio latency or clock impact.
- **Layer 14 — Gameplay VFX 16-Pass Blur Collapse & Optional Half-Rate Cadence (Default OFF, `vfx_blur_mode`)**:
  - Uses obfuscation-proof structural IL2CPP reflection (matching parameter types `(RenderGraph, ContextContainer)` and `(RenderGraph, String, TextureHandle, TextureHandle, Int32)` with zero hardcoded obfuscated names) on `BackgroundDiamond` and `JudgementLineMeshEffect`.
  - Mode `1` (`Collapse`, default in `Integrated GPU / Laptop` preset): preserves Pass #0 base drawing (100% crisp readability), skips 13 redundant multi-pass blurs (`16 → 3` passes), and skips 8 unused transient `CreateRenderGraphTexture` allocations.
  - Mode `2` (`Collapse + Half-Rate`, default in `Mac (CrossOver / Wine)` preset): updates the persistent VFX RenderTextures every 2nd frame (after a 2-frame warmup on song load) while keeping notes, tracks, and input at full refresh rate.
- **Layer 15 — Lossless Idle URP Post-Process Pruning (Default ON, `skip_idle_postprocess`)**:
  - Hooks `AddRenderPasses` on `BlurRendererFeature`, `CrtRendererFeature`, `ChromaticAberrationRendererFeature`, `AnalogGlitchRendererFeature`, and `GlassEffectRendererFeature` to skip enqueuing inactive passes when all reflected strength parameters are `0` (immediately runs on pause blur, Boss VFX, or any non-zero effect).
  - Adds a non-invasive one-shot `RenderObjects` audit log at startup to catalog all 7 `RenderObjectsPass` names/LayerMasks safely.
- **Official Game `v1.5.0` / `v1.5.0b` Audit Correction & `verify_bugs.py` `14/14` Upgrade**:
  - Added full `v1.5.0b` (BuildID `27494335`) profile and Defects #13 & #14 to `scripts/verify_bugs.py` (`14/14 PASS`).
  - Honestly corrected the `v1.5.0+` audit across all docs: upstream **substantively fixed Defect #4** (consecutive `MousePosition` coalescing in `InputManager.Update`, which also mitigates #2/#5 bursts), while leaving the remaining legacy defects plus #13 & #14 unfixed.
- Upgraded versioned C-ABI to `v5` (160 bytes, backwards-compatible with `v1`–`v4`), updated `Config.exe` / `补丁设置.exe` Graphics tab, and added unit tests (`tests/test_v16_features.cpp`).

## 1.5.1
- **Official Game `v1.5.0` (Unity `6000.6.12f1` / BuildID `27464125`) Full Compatibility**:
  - **Layer 7A (`UnityEngine.SceneManagement.Scene` 8-byte Handle)**: Unity `6000.6` widened `Scene` from 4 bytes (`int32_t`) to 8 bytes (`uint64_t`), causing v1.5.0's strict 4-byte reflection check to skip `VideoPlayer.skipOnDrop` resolution. Layer 7A now dynamically supports both 4-byte (`Unity <= 6000.3`) and 8-byte (`Unity >= 6000.6`) `Scene` handles at runtime with zero ABI assumptions.
  - **Layer 7A (`StartUpSceneV2` / `TitleSceneV2`)**: Updated `CanForceVideoSkipOnDrop()` to match versioned startup/title scene prefixes (`StartUpScene*`, `TitleScene*`) as well as `Intro-Splash-Final-V4` and `Main-Title-Bg-V3-Loop`, preserving vanilla `skipOnDrop` on startup and title screens while keeping Boss CGs & gameplay videos optimized.
- **Official Game `v1.5.0` Static Verification (`0 / 12` Fixed Upstream)**:
  - Upgraded `scripts/verify_bugs.py` to auto-detect both official `v1.0.7b` (BuildID `26151514`) and `v1.5.0` (BuildID `27464125`) via SHA-256 (`12/12 PASS` on both), confirming `0 / 12` defects were fixed in game `v1.5.0` (including the newly rewritten `LayerCanvasSettingsAudioPanel` duplicating Defect #12).
  - Documented the `v1.5.0` audit results and the IL2CPP metadata `v108` compatibility note for BepInEx 6 users (standalone `hid.dll` works out of the box on game `v1.5.0`).

## 1.5.0
- **Layer 12A — FMOD WASAPI Audio Device State Sync & Reconnect Recovery (Default ON, Lossless)**:
  - Fixes official Defect #12 where the game's FMOD wrapper registers `DEVICELISTCHANGED | DEVICELOST | DEVICEREINITIALIZE` (`0x2003`) callbacks via `ifapp_fmod_native.dll` but drops them in `_J._IF::_MGA` (only setting `_devicesDirty = true`), while `UiSettingAudioPanel` reads & deduplicates clicks solely against `PlayerPrefs("audio_device")` instead of FMOD's real active output driver.
  - Synchronizes `PlayerPrefs("audio_device")` on the Unity main thread whenever FMOD WASAPI falls back to another endpoint — eliminating the "Settings shows Headphones while sound plays on Speakers, requiring switching to Speakers then back to Headphones" bug — and seamlessly restores a previously active WASAPI device when it reconnects. Strictly WASAPI-only (never touches ASIO or NOSOUND) and preserves `ifapp_fmod_native`'s `PREMIX`/`POSTMIX` rhythm-game audio clock bit-for-bit.
- **Layer 12B — Optional WASAPI Auto-Follow Windows Default Playback Device (Default OFF)**:
  - Opt-in `fmod_auto_follow_default_device` / `Audio.FmodAutoFollowDefaultDevice`: automatically follows Windows' current default playback device at startup and live via debounced `FMOD_System_SetDriver(0)` hot-switching (no FMOD teardown, no dropped tracks, yields automatically if you manually select a non-default device in Settings during the session, and never touches ASIO).
- **Beginner-Friendly Visual Configuration (Zero Code / Zero Manual INI Editing)**:
  - **GitHub Standalone**: bundled lightweight zero-dependency native Win32 sidebar configurators (`补丁设置.exe` for Chinese & `Config.exe` for English) with Presets / Audio / Graphics / Advanced tabs that edit `infalsus_perf_fix.ini` cleanly while preserving comments.
  - **Thunderstore / BepInEx 6**: enhanced native `Config.Bind` entries with clear bilingual descriptions for Gale / r2modman Config Editor.
- Upgraded versioned C-ABI to `v4` (144 bytes, backwards-compatible with `v1`/`v2`/`v3`), added host unit tests (`tests/test_v15_audio_sync.cpp`), and extended `scripts/verify_bugs.py` to `12/12` read-only static disassembly checks.

## 1.4.2
- **Layer 9 — FMOD >192 kHz ASIO Sample-Rate Compatibility** (contributed by `@FR0Z3` in PR #1):
  - Clamps successful `FMOD.System.getDriverInfo()` sample rates above `192000 Hz` (e.g. `384 kHz` ASIO DACs) to `192000 Hz` before the game computes its audio clock ratios and calls `FMOD.System.setSoftwareFormat()`, preventing `FMOD_ERR_INVALID_PARAM` audio init failures and startup hangs while keeping rhythm-game audio clock timing consistent.
  - Added opt-in `INFALSUS_PERFPATCH_FMOD_TRACE=1` environment variable for FMOD initialization tracing (logs both raw `reported_rate_hz` and effective `game_rate_hz`).
- **Layer 7A — Narrowed `VideoPlayer.skipOnDrop` Scope** (contributed by `@FR0Z3` in PR #1):
  - Preserves vanilla `skipOnDrop` for `StartUpScene`, `TitleScene`, the title background clip `Main-Title-Bg-V3-Loop`, and unresolved scene/clip cases to avoid visible frame drops on the title background after window focus switches, while keeping Boss CG and gameplay video optimization active (RT resolution capping remains independent).
- Extended `scripts/verify_bugs.py` to `11/11` read-only static disassembly checks (adding Defect #11: unclamped FMOD sample rate), added unit tests for `ClampFmodReportedSampleRate`, and streamlined `README.md` / `README.en.md`.

## 1.4.1
- **Critical Startup Fix (`hid.dll` Proxy Self-Recursion Hang)**:
  - Fixed a bug in `src/dll_proxy.cpp` where passing bare `L"hid.dll"` to `LoadLibraryExW(..., LOAD_LIBRARY_SEARCH_SYSTEM32)` matched the already-loaded local proxy DLL in Windows/Wine's `LdrLoadDll` module list, causing `HidD_GetHidGuid` during `<RI> Initializing input.` to jump back to itself forever and hang game startup.
  - `LoadRealSystemProxyDll()` now always resolves the full `System32` path via `GetSystemDirectoryW` and enforces double self-module/self-address guards (`g_self_module` + `GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS)`) so proxy thunks can never recurse into themselves.
- **Layer 10 Hardening (`MaterialKeywordGuard`)**:
  - Restricted `Material.DisableKeyword` / `EnableKeyword` caching strictly to inside `GameScene::Update()` scope; calls outside `GameScene::Update()` (startup, menus, URP init) now always pass through natively while keeping any already-tracked Boss material entries coherent.

## 1.4.0
- **Layer 10 (Boss VFX Material Keyword Thrash Fix — Default ON, 100% Lossless)**:
  - Fixed a separate Boss VFX bug independent of Boss CG videos: all 12 Boss `SpecialScene_*.Update()` controllers unconditionally call `Material.DisableKeyword(in LocalKeyword)` 3–11 times per frame (79 call sites) and immediately re-call `EnableKeyword` (78 call sites) 5 instructions later — up to 22 redundant native keyword mutations/frame (`ON → OFF → ON`) even during steady-state effects.
  - Added a `GameScene.Update()`-scoped lossless keyword diff guard (`MaterialKeywordGuard`) that collapses steady-state thrashing to 0 native calls while guaranteeing read-your-writes consistency (`IsKeywordEnabled`), shader-change invalidation (`set_shader`), and teardown cleanup (`GameScene.OnDestroy`).
- **Layer 11 (Optional Boss VFX URP RenderGraph Scaling — Default OFF)**:
  - Hooked `UniversalRenderer.CreateRenderGraphTexture` with strict allowlist prefix matching to optionally scale `_SpecialScene_*_TempRT` / `_BlurHighQualityTemp` (`BossVfxRtScalePercent`, default `100`) and `_JudgementLine_*` / `_BackgroundDiamond_*` blur RTs (`JudgementVfxRtScalePercent`, default `100`) for integrated GPUs and macOS CrossOver.
- Upgraded versioned C-ABI to `v3` (128 bytes, backwards-compatible with `v1` and `v2`) and extended `scripts/verify_bugs.py` to `10/10` checks (including Defect #9 & #10).

## 1.3.0
- **Layers 2 / 3 / 5 Hardening (BongoCat & High-Polling-Rate Mouse)**:
  - Expanded `Cursor.set_visible` / `Cursor.set_lockState` deduplication process-wide (covering `StoryScene` and coroutines outside `InputManager`) with focus-transition pass-through (`Application.isFocused`) so OS cursor state never desyncs with overlays like BongoCat.
  - Added `Display.get_main()` caching in Layer 3 (eliminating 4× per-packet icalls in `OnInputSystemEvent`).
  - Added lightweight per-frame `Component.get_transform()` caching inside Layer 5 locked-cursor gameplay updates (zero mouse coalescing; 100% vanilla judgment preserved).
- **Layer 7 (Boss CG / 2560×1440 VP8 VideoPlayer & Optional Blur Tuning)**:
  - Default-ON lossless hardening: enforces `VideoPlayer.skipOnDrop = true` and caps oversized 2560×1440 Boss CG/BGA `RenderTexture`s to current screen resolution (never skips videos).
  - Optional default-OFF settings for low-spec / CrossOver devices: `VideoRtMaxHeight` (e.g. `720`/`540`) and `ReducePostProcessBlur` (uses built-in downsampled blur path instead of full-res HQ blur).
- **Layer 8 (Native `RenderTexture` Leak Fix)**:
  - Dynamically reflects and calls `UnityEngine.Object.Destroy()` on leaked `RenderTexture` objects that `C2DVideoPlayer.OnDestroy()`, `GenericMeshVideoPlayer.OnDestroy()`, and `JudgementLineMeshEffect.OnDisable()` only `Release()`d without destroying.
- **Layer 9 (Wine / CrossOver & FMOD DSP Diagnostics)**:
  - Logs detected Wine/CrossOver runtime version and `FMOD.System.setDSPBufferSize` configuration, plus optional default-OFF `FmodDspBufferLength` / `FmodDspNumBuffers` overrides.
- Upgraded versioned C-ABI to `v2` (backwards-compatible with `v1`).

## 1.2.0
- Added official **Thunderstore / BepInEx 6 (IL2CPP)** plugin package (`InFalsusPerfPatch.BepInEx.dll` + native `InFalsusPerfPatch.dll` core) with full Gale / r2modman isolated profile support.
- Added versioned C-ABI (`PerfFix_InitializeEx`, `PerfFix_UpdateRuntimeConfig`, `PerfFix_Shutdown`) allowing live hot-toggling of all 6 optimization layers and diagnostics from BepInEx config.
- Routed native core logs directly into BepInEx console & `BepInEx/LogOutput.log` (with optional `WriteStandaloneLogFile` toggle).
- Disabled `DllMain` auto-start for standalone `InFalsusPerfPatch.dll` builds so managed hosts deterministically supply config and log callbacks before startup.

## 1.1.0
- Switched standalone proxy DLL from `winhttp.dll` to conflict-free `hid.dll` (46 named exports, 0 ordinal-only) for seamless coexistence with BepInEx 6 (`winhttp.dll`) and `version.dll` mods.
- Added BepInEx 6 / CoreCLR auto-detection, extended first-run Cpp2IL/Il2CppInterop timeout (`180s`), `UnityWndClass` post-window grace synchronization, process-level singleton guard, and HarmonyX/Dobby hook-chain hardening.

## 1.0.1
- Fixed Layer 5 1-frame ghost cursor lag via `Transform.get_position` read-after-write flushing.
- Replaced inlined `Material.SetTextureOffsetImpl` with public `Material.SetTextureOffset(int, Vector2)` and added `Material.set_color` batching.
- Added RAII exception guards, `m_CachedPtr` liveness checks, multi-monitor `Display.main` scoping, and hitch profiler fixes.

## 1.0.0
- Initial release: 6-layer performance patch fixing high-polling-rate mouse FPS drops (L1–L5) and the `GameScene.OnDestroy()` 1000 Hz audio clock thread & FMOD handle leak (L6).
