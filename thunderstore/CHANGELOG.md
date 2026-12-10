# Changelog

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
