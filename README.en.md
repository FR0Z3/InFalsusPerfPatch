# In Falsus Performance Patch

**English** | [简体中文](README.md) | [Technical Disassembly Report](docs/TECHNICAL_ANALYSIS.en.md)

> A lightweight runtime performance & stability patch for **In Falsus** (Unity 6000 / IL2CPP).  
> Supports **Windows**, **Linux / Steam Deck (Proton)**, and **macOS (CrossOver / Whisky / Wine)** — zero edits to original game files, **100% vanilla gameplay judgment preservation**, **conflict-free BepInEx 6 (IL2CPP) & multi-mod coexistence**, and immune to future obfuscation updates via public IL2CPP reflection.

---

> **Official Game `v1.5.0` / `v1.5.0b` Audit (BuildID `27464125` / `27494335`, Unity `6000.6.12f1`)**:  
> Static disassembly of `v1.5.0` and `v1.5.0b` `GameAssembly.dll` confirms upstream **substantively fixed Defect #4** (adding consecutive `MousePosition` coalescing in `InputManager.Update`, which also mitigates #2/#5 bursts at high mouse polling rates), plus `GCMode = Manual` during songs and proper `Object.Destroy` inside new `LayerCanvas` RTs. However, the remaining core defects (**#1, #3, #6, legacy #7, #8–#12**) as well as newly verified **#13 (16-pass gameplay VFX blur chain)** and **#14 (`FMOD-UpdateThread` 120 Hz busy-spin pinning 1 CPU core at 100%)** remain unfixed.  
> Patch **`v1.6.0`** adds **Layers 13–15** with full `v1.5.0b` compatibility — **standalone `hid.dll` works out of the box**.

## What It Fixes

All **lossless fixes are ON by default**; visual or audio **tuning options are OFF by default**:

| Symptom | Root Cause (Verified in `GameAssembly.dll`) | Patch Fix |
| :--- | :--- | :--- |
| **Mouse movement / BongoCat overlay FPS drops** | High-polling-rate mice trigger per-packet full-scene `Physics.SyncTransforms` + raycasts, inverted `Cursor.set_*` spam, and repeated resolution/cursor material icalls | **Layers 1–5 (Default ON)**: skip unused gameplay PhysX/raycasts, focus-aware global `Cursor.set_*` dedup, cache `Display`/`Screen`/`Application.platform`, coalesce menu moves only, batch per-frame cursor visual writes (**gameplay input stream untouched**) |
| **Multi-hour slowdown / OOM / CrossOver per-song drift** | `GameScene::OnDestroy()` leaks a 1000 Hz audio clock thread + FMOD handle per song; video players & `JudgementLineMeshEffect` call `RT.Release()` without `Object.Destroy()` | **Layers 6 & 8 (Default ON)**: stop leaked audio clock threads & dispose FMOD handles on teardown; `Object.Destroy()` leaked native `RenderTexture`s |
| **Boss Challenge 2K CG video stutter** | Boss CGs are 2560×1440 CPU-decoded VP8 videos allocated at full 2K regardless of screen size | **Layer 7A (Default ON)**: enables `skipOnDrop=true` for identified gameplay/Boss clips (preserving `StartUpScene`, `TitleScene`, and `Main-Title-Bg-V3-Loop`) and caps oversized video RTs to screen size (**never skips videos**) |
| **Boss Challenge in-game VFX stutter** | All 12 Boss `SpecialScene_*.Update()` controllers thrash `Material.DisableKeyword → EnableKeyword` up to 22×/frame; 0 shader warmups + stacked full-res URP RenderGraph passes | **Layer 10 (Default ON, lossless)**: `GameScene::Update()`-scoped keyword diff guard eliminates steady-state thrashing (`→ 0` calls); **Layer 11 (Default OFF, optional)**: allowlist resolution scaling for Boss/JudgementLine post-effect RTs |
| **FMOD ASIO (>192 kHz) init failure / startup hang** | `FMOD.System.getDriverInfo` rates above 192 kHz (e.g. 384 kHz DACs) are passed unclamped to audio clock math & `setSoftwareFormat`, causing `ERR_INVALID_PARAM` | **Layer 9 (192 kHz compat Default ON)**: caps successful `getDriverInfo` rates above `192000 Hz` to `192000 Hz` for consistent mixer + audio clock init (does not touch hardware clock directly); optional DSP buffer override |
| **Audio playback device switching bugs (Settings shows Headphones while sound plays on Speakers)** | Native FMOD callback receives `0x2003` device events, but managed `_MGA` drops them after setting `_devicesDirty`; only 1 `setDriver` call exists; Settings UI & click guard only trust `PlayerPrefs` | **Layer 12A (Default ON, lossless)**: syncs Settings UI with FMOD's real WASAPI output (fixes click-ignored desync) & restores reconnected devices automatically; **Layer 12B (Default OFF, optional)**: auto-follows Windows' default WASAPI playback device live (never touches ASIO) |
| **Audio thread permanently pins 1 CPU core at 100%** | `FMOD-UpdateThread` (`Game.Audio.dll!_k._jG::_dtA`) polls `ifapp_time_native_now_ticks()` for `1/120 s` with **zero `Thread.Sleep`** | **Layer 13 (Default ON, lossless)**: yields 1 ms slices on `FMOD-UpdateThread` only between 120 Hz beats (with 1.5 ms wake guard), dropping thread CPU `~100% → < 2%` with zero audio latency change |
| **High-refresh / iGPU / CrossOver D3DMetal gameplay GPU drops** | `BackgroundDiamond` (1+7) & `JudgementLineMeshEffect` (1+7) submit **16 RenderGraph passes + 8 transient RTs** every frame; 26 inactive URP post-process passes are also enqueued every frame | **Layer 14 (Default OFF, optional)**: obfuscation-proof structural reflection keeps Pass #0 intact (zero readability loss), collapses 13 blur passes (`16 → 3`), skips 8 unused transient RTs, plus optional half-rate cadence; **Layer 15 (Default ON, lossless)**: skips inactive URP post-process features when strength is `0` |

> Independently verify all 14 documented defects against your own unmodified `GameAssembly.dll` (auto-detects **`v1.0.7b`**, **`v1.5.0`**, and **`v1.5.0b`**, read-only, Python stdlib only):
> ```bash
> python3 scripts/verify_bugs.py "/path/to/In Falsus/GameAssembly.dll"
> ```

---

## Installation (Pick One)

> Both distributions share a process-level singleton guard so installing both won't double-hook, though keeping just one is recommended.

### Option A: Standalone Proxy (`hid.dll`, Recommended for Non-BepInEx / Cross-Platform)

Download **`InFalsusPerfPatch.zip`** from [GitHub Releases](https://github.com/Nanagokyuu/InFalsusPerfPatch/releases/latest) and copy `hid.dll`, `infalsus_perf_fix.ini`, and the optional visual configurator `Config.exe` (Chinese UI: `补丁设置.exe`) into the game root directory (next to `infalsus.exe`).

- **Windows**: Copy the two files and launch normally.
- **Linux / Steam Deck (Proton)**: Set Steam Launch Options:
  - Standalone: `WINEDLLOVERRIDES="hid=n,b" %command%`
  - Coexisting with BepInEx 6: `WINEDLLOVERRIDES="winhttp=n,b;hid=n,b" %command%`
- **macOS (CrossOver / Whisky / Wine)**: Register a per-app DLL override for `infalsus.exe`: `hid = native,builtin` (CrossOver users can run `./scripts/perfctl.sh enable` from this repo).

> **Multi-Mod Coexistence**: Uses a conflict-free `hid.dll` proxy that coexists seamlessly with BepInEx 6 (`winhttp.dll`) and `version.dll` mods. If upgrading from an old `winhttp.dll` release of this patch, delete the old `winhttp.dll` first (**do not delete BepInEx's `winhttp.dll`**).

### Option B: Thunderstore / BepInEx 6 (IL2CPP) Plugin

> **Game `v1.5.0` Compatibility Note**: Official `v1.5.0` upgraded Unity to `6000.6.12f1` and bumped `global-metadata.dat` to **`v108`**. Older `BepInExPack_IL2CPP` / Cpp2IL builds may fail to boot until updated for metadata `v108`. If BepInEx fails to start on game `v1.5.0`, switch to **Option A (Standalone `hid.dll`)** above, which uses native `il2cpp_*` runtime APIs directly and works on `v1.5.0` out of the box.

For **Gale** / **r2modman** users (requires `BepInExPack_IL2CPP >= 6.0.755`):

1. Install **`InFalsusPerfPatch`** from Thunderstore, or import `InFalsusPerfPatch-Thunderstore.zip` from Releases.
2. Uses a thin C# loader (`InFalsusPerfPatch.BepInEx.dll`) backed by the pure native C++ core (`InFalsusPerfPatch.dll`) — **zero GC / marshaling overhead on the 8000 Hz input hot path**, with live Config Editor support.

---

## Easy Visual Configuration & Optional Tuning

Default settings enable all lossless fixes automatically — no manual INI editing required:

- **Standalone (GitHub)**: Double-click **`Config.exe`** (or **`补丁设置.exe`** for Chinese UI) in the game directory — a lightweight native Win32 utility with Presets / Audio / Graphics / Advanced sidebar tabs that works on Windows, Proton, and macOS CrossOver.
- **Thunderstore / BepInEx**: Open **Config editor → `com.nanagokyuu.infalsusperfpatch.cfg`** in **Gale / r2modman** to toggle any option visually.

| Scenario | Standalone INI Key | BepInEx Config Key | Suggested Value |
| :--- | :--- | :--- | :--- |
| Auto-follow Windows default playback device (WASAPI) | `fmod_auto_follow_default_device` | `Audio.FmodAutoFollowDefaultDevice` | `1` / `true` (WASAPI only; ASIO untouched) |
| High-refresh / iGPU / CrossOver gameplay GPU drops | `vfx_blur_mode` | `VideoAndVfx.VfxBlurMode` | `1` (collapse `16→3`) or `2` (collapse + half-rate) |
| Boss 2K CGs still drop FPS | `video_rt_max_height` | `VideoAndVfx.VideoRtMaxHeight` | `720` or `540` (`0` = screen cap only) |
| Boss VFX GPU fillrate bottleneck | `boss_vfx_rt_scale` | `VideoAndVfx.BossVfxRtScalePercent` | `75` or `50` (`100` = vanilla) |
| Judgement line / diamond blur heavy | `judgement_vfx_rt_scale` | `VideoAndVfx.JudgementVfxRtScalePercent` | `75` or `50` (`100` = vanilla) |
| Full-res post-process blur heavy | `reduce_post_process_blur` | `VideoAndVfx.ReducePostProcessBlur` | `1` / `true` (uses built-in downsampled blur) |
| Wine / CrossOver audio crackles | `fmod_dsp_buffer_length` / `fmod_dsp_num_buffers` | `Audio.FmodDspBufferLength` / `FmodDspNumBuffers` | `512` & `4` (`0` = vanilla `256×3`) |

<details>
<summary>Show full <code>infalsus_perf_fix.ini</code> reference</summary>

| Key | Default | Description |
| :--- | :---: | :--- |
| `enabled` | `1` | Master switch (`0` = bypass all fixes for A/B testing) |
| `target_process` | *(blank)* | Optional exe filter (blank = auto-detect `GameAssembly.dll` host) |
| `fix_physics_raycast` | `1` | Layer 1: skip gameplay PhysX sync/raycasts; cap menu sync to 1/frame |
| `fix_cursor_spam` | `1` | Layer 2: process-wide focus-aware `Cursor.set_visible/lockState` dedup |
| `cache_display_metrics` | `1` | Layer 3: cache `Display.main` / `Display` / `Screen` / `Application.platform` |
| `display_cache_refresh_ms` | `500` | Display cache refresh interval in ms (immediate on window resize) |
| `coalesce_menu_mouse` | `1` | Layer 4: coalesce consecutive menu `MousePosition` events only (gameplay untouched) |
| `batch_gameplay_visuals` | `1` | Layer 5: batch/deduplicate gameplay cursor `Transform`, `Component.transform`, and `Material` writes |
| `fix_audio_thread_leak` | `1` | Layer 6: stop leaked 1000 Hz audio clock thread & dispose FMOD handle in `GameScene::OnDestroy()` |
| `optimize_video_player` | `1` | Layer 7A: enable `skipOnDrop=true` for identified non-startup/title clips & allow RT capping below |
| `video_rt_cap_to_screen` | `1` | Layer 7A: cap oversized `VideoPlayer.targetTexture` RTs to current screen size (aspect preserved) |
| `video_rt_max_height` | `0` | Layer 7B (optional): additional video RT height cap (`240..2160`, `0` = off) |
| `reduce_post_process_blur` | `0` | Layer 7B (optional): force `BlurRendererFeature` downsampled blur path |
| `fix_rt_leak` | `1` | Layer 8: `Object.Destroy()` leaked native RTs in `C2DVideoPlayer`, `GenericMeshVideoPlayer`, `JudgementLineMeshEffect` |
| `fmod_dsp_buffer_length` | `0` | Layer 9 (optional): override FMOD DSP buffer length (`256..2048`, `0` = vanilla `256`) |
| `fmod_dsp_num_buffers` | `0` | Layer 9 (optional): override FMOD DSP buffer count (`2..8`, `0` = vanilla `3`) |
| `fix_boss_vfx_keyword_thrash` | `1` | Layer 10: lossless Boss `SpecialScene_*` `Material` `LocalKeyword` diff guard |
| `boss_vfx_rt_scale` | `100` | Layer 11 (optional): scale Boss `_SpecialScene_*_TempRT` & HQ Blur RTs (`50..100`) |
| `judgement_vfx_rt_scale` | `100` | Layer 11 (optional): scale `_JudgementLine_*` & `_BackgroundDiamond_*` blur RTs (`50..100`) |
| `fix_fmod_audio_device_sync` | `1` | Layer 12A (default ON, lossless): sync Settings UI with real FMOD WASAPI output & recover reconnected devices |
| `fmod_auto_follow_default_device` | `0` | Layer 12B (optional): auto-follow Windows' default WASAPI playback device live (ASIO untouched) |
| `fix_fmod_spin_thread` | `1` | Layer 13 (default ON, lossless): eliminate 100% single-core `FMOD-UpdateThread` 120 Hz busy-spin |
| `vfx_blur_mode` | `0` | Layer 14 (optional): collapse `BackgroundDiamond` & `JudgementLineMeshEffect` blur passes (`0`=Native, `1`=Collapse `16→3`, `2`=Collapse + half-rate) |
| `skip_idle_postprocess` | `1` | Layer 15 (default ON, lossless): skip inactive URP post-process features when strength is `0` |
| `bepinex_compat_mode` | `auto` | BepInEx coexistence mode (`auto` / `1` / `0`) |
| `bepinex_init_timeout_sec` | `180` | Startup timeout under BepInEx (covers first-run Cpp2IL / Il2CppInterop) |
| `bepinex_post_window_grace_ms` | `1500` | Extra delay (ms) after `UnityWndClass` appears so sibling HarmonyX plugins load first |
| `log_enabled` / `log_stats_interval_sec` | `1` / `10` | Enable diagnostic/periodic stats logging and interval in seconds |
| `log_hitch_ms` | `0` | Optional frame-hitch profiler threshold in ms (`0` = off, e.g. `20`) |

</details>

---

## Verification & FMOD Tracing

After launching the game, check `infalsus_perf_fix.log` (or `BepInEx/LogOutput.log`) for:

```text
In Falsus Performance Patch v1.6.0 starting (hid.dll proxy)
[OK] Layer 7: reflected Scene handle layout (size=8 bytes)
[OK] Reflected enum CursorMode.Locked = 2
[OK] Reflected GameScene audio clock tracker: field=+0x1E8 (...) -> Layer 6 active
[OK] Reflected enum InputEventType.MousePosition = 6
[INFO] Layer 12: FMOD WASAPI audio device sync registered ... hooks (12A_sync=1, 12B_auto_follow=0, ...)
[READY] Installed and activated 44 optimization hooks. Init thread exiting (no init thread remains; async log worker is created only when logging is used).
```

*(44 hooks in default standalone mode; up to 47 with optional layers enabled or under BepInEx host management. The init thread exits immediately after attaching hooks; when logging is used, one bounded async log worker may remain until shutdown.)*

- **FMOD >192 kHz compatibility**: When an ASIO device reports a rate above `192000 Hz`, the log records:
  `[FMOD compatibility] driver_index=0 reported_rate_hz=384000 game_rate_hz=192000 (capped at FMOD 192 kHz limit)`
- **Opt-in FMOD init tracing**: Set `INFALSUS_PERFPATCH_FMOD_TRACE=1` before launching to trace FMOD driver/mixer initialization (off by default).

---

## Why 100% Vanilla Gameplay Judgment Is Guaranteed

1. **Zero Input Alteration**: Gameplay `MousePosition` packets (`CursorMode.Locked`) are never coalesced, dropped, delayed, or modified — timestamps, deltas, `FlickWindow.Clear()`, and `EvaluateChart()` run bit-for-bit identically to vanilla.
2. **Never Skips Videos**: Layer 7 only enables `skipOnDrop` for identified non-startup/title clips and scales oversized RTs — all intros and Boss BGAs play in full.
3. **Post-Teardown Only**: Layers 6 & 8 execute strictly *after* vanilla `OnDestroy()` / `OnDisable()`, never touching active audio threads or live `RenderTexture`s, and automatically become no-ops if fixed upstream.
4. **Zero Visual Regression**: Layer 10 is strictly scoped to `GameScene::Update()`, flushing all unmatched `DisableKeyword`s before rendering and maintaining `IsKeywordEnabled`, `set_shader`, and scene teardown coherence.

---

## Technical Docs, Building & Uninstall

- **Full Disassembly Analysis & Architecture**: [docs/TECHNICAL_ANALYSIS.en.md](docs/TECHNICAL_ANALYSIS.en.md) ([中文](docs/TECHNICAL_ANALYSIS.md))
- **Changelog**: [thunderstore/CHANGELOG.md](thunderstore/CHANGELOG.md)

<details>
<summary>Show build from source & uninstall instructions</summary>

### Build from Source (macOS / Linux with MinGW-w64 & CMake; .NET SDK for BepInEx loader)

```bash
# 1. Standalone hid.dll proxy (build/hid.dll & dist/InFalsusPerfPatch.zip)
./scripts/build.sh

# 2. Thunderstore / BepInEx 6 package (dist/InFalsusPerfPatch-Thunderstore.zip)
./scripts/build_thunderstore.sh

# 3. Run all 7 host C++ unit test suites
for t in tests/test_*.cpp; do
  clang++ -std=c++17 -O2 -Wall -Wextra -Isrc "$t" -o "/tmp/$(basename "$t" .cpp)" && "/tmp/$(basename "$t" .cpp)"
done
```

### Uninstall

- **Standalone**: Delete `hid.dll` (and optionally `infalsus_perf_fix.ini` / `infalsus_perf_fix.log`) from the game directory, and remove the `hid` Wine/Proton DLL override (`./scripts/perfctl.sh disable` on CrossOver).
- **BepInEx**: Disable or uninstall `InFalsusPerfPatch` in Gale / r2modman.

</details>

---

## Credits & License

- Licensed under the **MIT License**; uses [MinHook](https://github.com/TsudaKageyu/minhook) (BSD-2-Clause).
- Thanks to **[@FR0Z3](https://github.com/FR0Z3)** ([PR #1](https://github.com/Nanagokyuu/InFalsusPerfPatch/pull/1): FMOD >192 kHz ASIO sample-rate compatibility & narrowed startup/title `skipOnDrop` scope) and everyone who reported bugs and tested builds.
