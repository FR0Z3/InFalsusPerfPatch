# Changelog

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
