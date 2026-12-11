# In Falsus Performance Patch (`hid.dll`)

[![Build & Verify](https://github.com/Nanagokyuu/InFalsusPerfPatch/actions/workflows/ci.yml/badge.svg)](https://github.com/Nanagokyuu/InFalsusPerfPatch/actions/workflows/ci.yml)

**Language / 语言**: [简体中文](README.md) | English | [Technical Forensics](docs/TECHNICAL_ANALYSIS.en.md) | [Plain-Language Explainer (ZH)](docs/PLAIN_EXPLAINER.md)

> A lightweight runtime performance & stability patch for **In Falsus** (Unity 6000 / IL2CPP, `v1.3.0`) that fixes:  
> 1. **High-polling-rate mouse & BongoCat overlay FPS drops** (Layers 1–5)  
> 2. **Multi-hour slowdown / OOM & CrossOver per-song A/V drift** (Layers 6 & 8: 1000 Hz audio thread leak + native `RenderTexture` leaks)  
> 3. **Boss Challenge 2560×1440 CPU-decoded VP8 CG & VFX stutter** (Layer 7: `skipOnDrop` in known scenes other than startup and title and optional screen-capped video `RenderTexture`; optional lower height cap and downsampled blur)
> 4. **FMOD high sample rate compatibility & optional DSP buffer tuning** (Layer 9)
>
> Supports **Windows**, **Linux / Steam Deck (Proton)**, and **macOS (CrossOver / Whisky / Wine)** — drop-in automatic activation, zero edits to original game files, **100% vanilla gameplay judgment preservation**, **conflict-free BepInEx 6 (IL2CPP) & multi-mod coexistence**, and immune to future obfuscation updates.

---

## Symptoms Fixed

- **Mouse-movement stutter / FPS crash**: Smooth FPS when stationary, instant FPS drop or CPU spike when moving a **1000–8000 Hz mouse**;
- **Multi-hour slowdown / recording lag**: Smooth right after launch, then progressively slower after 1–3 hours of playing/retrying songs — especially noticeable when recording with OBS;
- **macOS (`WindowServer`) / Linux (Proton) compositor overhead**: OS cursor spam every frame and dozens of zombie spinning threads saturating the OS scheduler.

---

## Technical Post-Mortem: Ten Performance & Resource Defects Verified in `GameAssembly.dll`

> Full binary fingerprints (Steam BuildID `26151514` / SHA-256), annotated x86-64 disassembly excerpts, whole-binary xref counts, and suggested 1–5 line upstream fixes are documented in [docs/TECHNICAL_ANALYSIS.en.md](docs/TECHNICAL_ANALYSIS.en.md).

Static disassembly and runtime telemetry of `Game.Input.dll`, `Game.dll`, `Game.Audio.dll`, and `Game.Common.Rendering.dll` inside `GameAssembly.dll` (`v1.0.7b`, Unity `6000.3.9f1` / IL2CPP, SHA-256 `0314adae...`) identify ten binary root causes (plus cross-platform FMOD `256×3` & BongoCat overlay interaction documented in the technical report):

1. **Defect #1 — Inverted Boolean Cursor Check + Empty-Queue Replay** (`InputManager.Update()`, `RVA 0x4d8f50 .. 0x4d9019`): compares `CursorMode == 0` vs `CursorMode == 2` side-by-side and reveals a copy-paste inversion:
   ```asm
   ; CursorMode == 0 (Menus — correct):   if (!visible || lockState != None)   -> set visible=true
   1804d8f7a: 84 db 74 04          test bl, bl ; je 0x1804d8f82
   ; CursorMode == 2 (Gameplay — bug):    if (!visible || lockState != Locked) -> set visible=false!
   1804d9000: 84 db 74 05          test bl, bl ; je 0x1804d9009   ; should be jne (75 05)
   ```
   Because `visible` is already `false` during gameplay (and empty-queue event replay at `0x4d8a50..0x4d8ae9` forces the flag active even when stationary), `Cursor.set_visible(false)` and `Cursor.set_lockState(Locked)` fire on 100% of frames.
2. **Defect #2 — Per-Packet Full-Scene `Physics.SyncTransforms` & 3× `ScreenPointToRay` + `RaycastNonAlloc`** (`RVA 0x4d8b90 .. 0x4d8da2`, `0x4d72e0 .. 0x4d7980`): whole-binary xref scans confirm `0x4d8cab` and `0x4d8d9d` are the **sole callers** of `Physics.SyncTransforms` and `Physics.RaycastNonAlloc` in the entire 56 MB DLL. Every raw mouse packet runs full-scene PhysX sync + 3× ray construction + raycasting even during locked-cursor gameplay where `Gameplay.OnMouseMove` ignores raycast hits.
3. **Defect #3 — Per-Packet Display / Screen / Platform Queries (+ Dead macOS Scroll-Flip Logic)** (`InputManager.OnInputSystemEvent`, `RVA 0x4d65c0 .. 0x4d72d5`): 12 native-boundary calls inside the raw OS callback (`Display.main` ×4, `systemWidth/Height` ×4, `Screen.width/height` ×2, and process-constant `Application.platform` ×2 — 48,000+ calls/sec at 8000 Hz). Disassembly (`0x4d6e4e..0x4d6ecc`) further shows the two `Application.platform` checks test for `OSXEditor (0)` / `OSXPlayer (1)` without checking `scroll.y != 0` or using `#if` — impossible for any player to hit on a Windows-only release (`WindowsPlayer == 2`, always evaluating both), and even when hit in a macOS Editor, the negated `xmm9` is discarded while the original un-negated `xmm6` (`scroll.y`) is enqueued.
4. **Defect #4 — No Menu Mouse-Move Coalescing**: forwards every raw 48-byte `InputEvent` in `RingBuffer<InputEvent>(512)` individually to UI hover logic in unlocked menus.
5. **Defect #5 — Per-Packet Cursor `Transform` / `Material` Write Storm** (`Gameplay.OnMouseMove`, `RVA 0x5f6180` → `SetGhostCursorPos` `0x676b50` & `UpdateSkyCursorMat` `0x6740d0`): synchronously writes `Transform.localPosition`, 4× `Material.SetTextureOffset(int, Vector2)`, 4× `Material.SetFloat(int, float)`, and 2× `Material.set_color` on every raw packet even though Unity renders once per frame.
6. **Defect #6 — Permanent 1000 Hz Audio Clock Thread & FMOD Handle Leak in `GameScene::OnDestroy()`** (`RVA 0x704540 .. 0x7047f1` & `Game.Audio.dll::_J._Dg`, `RVA 0x43d590 .. 0x43e033`):
   - Each song spawns an unnamed background `Thread` looping `while (this.isRunning)` with `ManualResetEventSlim.Wait(TimeSpan.FromMilliseconds(1.0))` (`.rdata` constant `double 1.0` at `RVA 0x2609110`).
   - A complete stop/dispose method (`0x43d590`) exists, but whole-binary xref scanning confirms it has **only 1 caller** (`0x70960f`, mid-scene replacement). `GameScene::OnDestroy()` disposes 7 other audio fields (`+0x170`..`+0x1c0`) and **omits `+0x1e8`**.
   - Because the running `ThreadStart` delegate pins `this` as a GC root, neither the thread nor its FMOD handle is ever reclaimed. After ~140 plays/retries (~2h 47m), ~140 permanent zombie threads hammer the OS scheduler (`Load Avg: 112.92`, `38%` kernel CPU, `0.54%` idle on a 14-core M4 Pro; memory grew from 2.4 GB to 3.8 GB).
7. **Defect #7 (v1.3.0) — Native `RenderTexture` Leak in `C2DVideoPlayer`, `GenericMeshVideoPlayer` & `JudgementLineMeshEffect`** (`0x6ac40a`, `0x6ad72b`, `0x475902/37/6f`): all three call `RenderTexture.Release()` and null their fields **without ever calling `UnityEngine.Object.Destroy(rt)`**, while `Resources.UnloadUnusedAssets()` is completely stripped by IL2CPP (0 methods), accumulating leaked native `RenderTexture` objects across long sessions (10–20 h OOM).
8. **Defect #8 (v1.3.0 — Boss CG Video Lag) — 2K (`2560×1440`) CPU-Decoded VP8 Boss BGAs with Uncapped `RenderTexture`s & 0 `skipOnDrop` Callers**: all 11 Boss intro bundles (145.6–169.9 MB each, 1.72 GB total) are `2560×1440 V_VP8` videos software-decoded via `libvpx` with fixed native-resolution RTs even on 1080p/720p displays and zero calls to `VideoPlayer.set_skipOnDrop` across the entire binary.
9. **Defect #9 (v1.4.0 — In-Song Boss VFX Lag) — Per-Frame `Material.DisableKeyword → EnableKeyword` Thrashing Across All 12 Boss `SpecialScene_*::Update()`**: all 12 Boss controllers (`0x5fe40c..0x67b6e6`) unconditionally call `Material.DisableKeyword(in LocalKeyword)` **3–11 times** per frame (**79** global call sites) and immediately re-call `EnableKeyword` (**78** global sites) 5 instructions later whenever weight > 0 — up to **22 redundant `ON → OFF → ON` keyword state flips per frame** on the same `Material` even during steady-state effects.
10. **Defect #10 (v1.4.0 — In-Song Boss VFX Lag) — Zero Shader Warmup Callers + Stacked Full-Res URP RenderGraph Blits**: whole-binary scans confirm **0** callers of `Shader.WarmupAllShaders()` and `ShaderVariantCollection.WarmUp()` (causing first-time Boss PSO compile hitches), alongside **15** `Hub::AddRenderGraph` registrations and **30** `UniversalRenderer.CreateRenderGraphTexture` allocations (full-res `_SpecialScene_*_TempRT` dual-blit passes + 8-pass `JudgementLineMeshEffect` + 5-pass `BackgroundDiamond` + 6-RT `BlurRenderPass`). Full disassembly & equivalent code are in [docs/TECHNICAL_ANALYSIS.en.md](docs/TECHNICAL_ANALYSIS.en.md).

---

## Independent Verification (No Patch Required)

You can verify all claims directly against your own unmodified Steam installation without running any binary from this project:

1. **60-Second Vanilla Thread-Leak Repro (Task Manager Only)**:
   - Launch an **unmodified** copy of *In Falsus*. Open Windows **Task Manager → Details → Select Columns → Threads** (or macOS **Activity Monitor → View → Columns → Threads**) and watch `infalsus.exe`.
   - Start any song and click **Retry 10 times** → the thread count permanently rises by **+10** and never drops even after returning to the title screen.
2. **2-Second Read-Only Binary Check (Python 3 stdlib only, zero game edits)**:
   ```bash
   python3 scripts/verify_bugs.py "/path/to/In Falsus/GameAssembly.dll"
   ```
   Independently verifies SHA-256, PE sections, `0x4d9000` inverted branch bytes (`84 db 74 05`), whole-binary `0xE8` xrefs, missing `+0x1e8` cleanup in `GameScene::OnDestroy()`, leaked `RenderTexture` teardowns, uncapped video RTs / FMOD `256×3` DSP config, all 12 Boss `SpecialScene_*` keyword thrashing sites (79/78), and 0 Shader warmup callers (`Summary: 10/10 checks verified against binary.`).
3. **Unedited Live `v1.0.1` Telemetry (10-Second Gameplay Window + Scene Exit)**:
   ```text
   [STATS 10s] skipped: SyncTransforms=1812, Raycast=1812, ScreenToRay=5436, CursorVis=1787, CursorLock=1787 | cached: Display/Screen=13450, Platform=2578 | batched Visual=14792 | coalesced menu=0 | reaped AudioThreads=0 (handles=0)
   [OK] Layer 6 active: cleanly stopped leaked GameScene audio clock thread (inner_disposed=1)
   ```
   *(Exact 3:1 ratio `5436 / 1812 = 3.000`; full log & methodology in [docs/TECHNICAL_ANALYSIS.en.md](docs/TECHNICAL_ANALYSIS.en.md#3-zero-trust-independent-verification-no-patch-required)).*

---

## 11-Layer Fix Architecture (Up to 38 Hooks by Default, 100% Judgment-Preserving)

```mermaid
flowchart LR
    OS["OS / Wine Raw Mouse Stream<br/>(125 – 8000 Hz)"] --> OnEv["OnInputSystemEvent<br/>[Layer 3] Cache Display.main / Screen / Platform"]
    OnEv --> RB["inputEventRingBuffer"]
    RB --> Coalesce["Post-InputSystem.Update Hook<br/>[Layer 4] Coalesce MousePosition in Menus ONLY<br/>Gameplay: 100% raw pass-through"]
    Coalesce --> Loop["InputManager.Update Dispatch Loop"]
    Loop -->|"Gameplay (CursorMode.Locked)"| SkipPhys["[Layer 1] Skip SyncTransforms, Raycast & ScreenPointToRay<br/>[Layer 5] Cache Component.transform + Batch Transform / Material writes<br/>100% raw packets, StopwatchTime & Flick reversals untouched"]
    Loop -->|"Menus / Pause"| MenuPhys["[Layer 1] Max 1 SyncTransforms/frame<br/>+ accurate UI hover raycast"]
    SkipPhys --> Flush["Flush final visual state before rendering<br/>[Layer 2] Focus-aware process-wide Cursor.set_* dedup (BongoCat-safe)"]
    MenuPhys --> Flush
    Scene["GameScene::OnDestroy()<br/>(Song Exit / Retry / Unload)"] --> Reap["[Layer 6] Stop leaked 1000 Hz audio clock thread & dispose FMOD handle<br/>(isRunning=false -> mre.Set -> Join(500ms) -> Dispose)"]
    Video["VideoPlayer / Boss CG<br/>& RenderTexture Lifecycle"] --> VidFix["[Layer 7] Enable skipOnDrop in known scenes other than startup and title + optionally cap oversized video RTs<br/>[Layer 8] Object.Destroy(rt) on C2DVideoPlayer / GenericMeshVideoPlayer / JudgementLineMeshEffect<br/>[Layer 9] FMOD high sample rate compatibility (192 kHz mixer limit) + optional DSP buffer override"]
    BossVfx["GameScene::Update() /<br/>12 Boss SpecialScene_* VFX"] --> VfxFix["[Layer 10] Lossless Material LocalKeyword diff guard (22 OFF->ON flips/frame -> 0)<br/>[Layer 11] Optional allowlist resolution scaling for _SpecialScene_* / JudgementLine RenderGraph RTs"]
```

### Guaranteed 100% Vanilla Gameplay Judgment
- **Zero Alteration to Gameplay Input**: Gameplay `MousePosition` packets (`CursorMode.Locked`) are **never coalesced, dropped, delayed, or modified** — every raw packet, exact `StopwatchTime`, `DeltaVector2Value`, Flick direction reversal (`FlickWindow.Clear()`), and `EvaluateChart()` tick executes identically to vanilla.
- **Does not skip entire videos**: Layer 7 lets players drop frames when playback falls behind (`skipOnDrop=true`), except in the startup and title scenes, for the title background clip `Main-Title-Bg-V3-Loop`, or when the scene or clip is unknown. Existing options still control video `RenderTexture` capping independently.
- **Layer 6 & Layer 8 Only Run on Teardown**: Run *after* vanilla `OnDestroy()` / `OnDisable()` — never touch active audio threads or live `RenderTexture`s, and automatically become no-ops if an upstream patch fixes the leak itself.
- **Layer 10 Guarantees Zero Visual Difference**: Deferred `DisableKeyword` calls flush deterministically on `GameScene::Update()` exit (prior to `LateUpdate()` and rendering), `Unknown` states never suppress `EnableKeyword`, `IsKeywordEnabled` flushes before reading, and `set_shader` / `GameScene::OnDestroy()` clear cached state.
- **Zero Hardcoded Offsets / Zero Obfuscated Symbols / Zero Background Threads**: Hook targets and runtime struct/field/enum layouts are discovered dynamically via public IL2CPP reflection; the init thread exits immediately after attaching hooks.

---

## Installation

Two distribution tracks are provided (both run the **exact same pure native C++ / MinHook core** on the 8000 Hz mouse hot path with zero managed overhead):

### Option 1: Thunderstore / Gale / r2modman (Recommended for BepInEx Users)
1. Install **`InFalsusPerfPatch`** from the *In Falsus* Thunderstore community using **Gale**, **r2modman**, or **Thunderstore Mod Manager** (automatically depends on `BepInEx-BepInExPack_IL2CPP` ≥ `6.0.755`).
   - Or import `InFalsusPerfPatch-Thunderstore.zip` from GitHub Releases via **Import local mod**.
2. Launch via your mod manager — works inside isolated profiles with zero root-directory edits and no extra `hid=n,b` Wine override required.
3. Toggle all optimization layers, optional video/audio tuning, or the hitch profiler live via the manager's **Config Editor** (`BepInEx/config/com.nanagokyuu.infalsusperfpatch.cfg`); logs route directly to `BepInEx/LogOutput.log`.
   - *(Process-scoped singleton guard ensures safe coexistence even if a root `hid.dll` is also present.)*

### Option 2: Standalone `hid.dll` (Recommended for Vanilla / No-BepInEx Users)

Grab `hid.dll` and `infalsus_perf_fix.ini` from `dist/InFalsusPerfPatch.zip` (or `dist/InFalsusPerfPatch/`):

> **Why `hid.dll`?** *In Falsus*'s `UnityPlayer.dll` statically imports 14 `HID.DLL` functions. Using `hid.dll` avoids collisions with **BepInEx 6 (Doorstop `winhttp.dll`)**, third-party **`version.dll` mods**, and **ReShade / DXVK / D3DMetal (`dxgi.dll` / `d3d11.dll`)**.
> If upgrading from an older `winhttp.dll` build of this patch, remove the old `winhttp.dll` first (**do not delete `winhttp.dll` if it belongs to BepInEx**).

### Windows (Drop-In)
1. Steam → right-click **In Falsus** → **Manage** → **Browse local files**.
2. Copy `hid.dll` and `infalsus_perf_fix.ini` next to `infalsus.exe` (legacy `infalsus_mouse_fix.ini` is still supported as a fallback).
3. Launch the game normally.

### Linux / Steam Deck (Proton)
1. Copy `hid.dll` and `infalsus_perf_fix.ini` into the game root directory.
2. Set Steam Launch Options to:
   - Vanilla / standalone:
     ```bash
     WINEDLLOVERRIDES="hid=n,b" %command%
     ```
   - Coexisting with BepInEx 6 (IL2CPP):
     ```bash
     WINEDLLOVERRIDES="winhttp=n,b;hid=n,b" %command%
     ```

### macOS (CrossOver / Whisky / Wine)
- **CrossOver Helper Scripts**:
  - Double-click `scripts/EnablePerfFix.command` / `scripts/DisablePerfFix.command`, or run:
    ```bash
    ./scripts/perfctl.sh enable     # Install hid.dll, safely migrate legacy PerfPatch winhttp.dll (preserving BepInEx) & register hid=native,builtin
    ./scripts/perfctl.sh status     # Check status, BepInEx coexistence & tail infalsus_perf_fix.log
    ./scripts/perfctl.sh disable    # Remove hid.dll & hid Wine override (leaves BepInEx untouched)
    ./scripts/perfctl.sh uninstall  # Clean up DLL, config & log files
    ```
- **Manual Whisky / Wine Setup**: Copy both files to the game folder and set a per-app override for `infalsus.exe`: `hid` = `native,builtin` (keep `winhttp` = `native,builtin` as well if using BepInEx).
- **macOS (CrossOver + OBS Recording) Tip**: On MacBook Pro XDR displays, refocusing fullscreen *In Falsus* while OBS ScreenCaptureKit is active can trigger a 241-step `EDR_RAMP` ~15s later when the privacy indicator dims, flooding CrossOver's `winemac.so` (`applicationDidChangeScreenParameters:`) for ~6s. Switching the built-in display to a non-EDR preset (`potEDR = 1.0`, e.g. sRGB or a custom P3 preset with HDR/EDR disabled) or triggering OBS recording via a global hotkey without unfocusing the game eliminates this completely.

### BepInEx 6 (IL2CPP) Coexistence
- *In Falsus* runs on **Unity `6000.3.9f1` / IL2CPP (`global-metadata.dat` v39)**, which requires **BepInEx 6 Bleeding Edge (IL2CPP x64, build ≥ #755)**.
- Keep BepInEx's `winhttp.dll`, `doorstop_config.ini`, and `BepInEx/` directory untouched and place `hid.dll` + `infalsus_perf_fix.ini` alongside them.
- The patch auto-detects `doorstop_config.ini` / `coreclr.dll`, extends startup timeout for first-run Cpp2IL/Il2CppInterop generation (`180s` default), waits for `UnityWndClass` + post-window grace before calling MinHook `SuspendThread`, and safely chains over any target method already patched by HarmonyX/Dobby.

### Upgrading from Legacy `winhttp.dll` & Uninstalling
- **Upgrading**:
  - **Windows / Proton**: Remove the old `winhttp.dll` belonging to an earlier release of this patch (**do not delete `winhttp.dll` if it belongs to BepInEx**), then copy `hid.dll` and `infalsus_perf_fix.ini` into the game folder. On Proton, update Launch Options to `WINEDLLOVERRIDES="hid=n,b" %command%` (or `WINEDLLOVERRIDES="winhttp=n,b;hid=n,b" %command%` with BepInEx).
  - **macOS (CrossOver)**: Simply run `./scripts/perfctl.sh enable` (or double-click `scripts/EnablePerfFix.command`). It inspects binary signatures to remove only legacy `InFalsusPerfPatch` `winhttp.dll` files while **strictly leaving BepInEx's `winhttp.dll` untouched**.
- **Uninstalling**: Delete `hid.dll` (and optionally `infalsus_perf_fix.ini` / `infalsus_perf_fix.log`) from the game directory and remove the `hid` Wine override (or run `./scripts/perfctl.sh uninstall`).

---

## Verification & Configuration

After launching the game, see the startup log in `infalsus_perf_fix.log`. The number of installed hooks depends on configuration and symbol resolution:

```text
In Falsus Performance Patch v1.4.0 starting (hid.dll proxy)
[INFO] Reflected IL2CPP ABI: objectHeader=0x10, arrayHeader=0x20, unityCachedPtr=0x10
[OK] Reflected enum CursorMode.Locked = 2
[OK] Reflected GameScene audio clock tracker: field=+0x1E8 (thread=+0x18, mre=+0x20, running=+0x28, inner=+0x10/+0x10) -> Layer 6 active
[OK] Reflected enum InputEventType.MousePosition = 6
[READY] Installed and activated 38 optimization hooks. Init thread exiting (0 background threads).
```

*(When coexisting with BepInEx 6, the log also records `[INFO] BepInEx / CoreCLR environment active: ...` and `[INFO] BepInEx compat: UnityWndClass detected; ...`, confirming automatic startup synchronization.)*

### FMOD high sample rate compatibility

With the patch enabled, a successful `FMOD.System.getDriverInfo` result above 192000 Hz is reported to the game as 192000 Hz, so the game uses a valid FMOD software mixer rate and matching audio clock rate. The patch does not set the ASIO hardware rate directly; FMOD may still negotiate a device rate when opening the output. Set `INFALSUS_PERFPATCH_FMOD_TRACE=1` before launch to enable optional initialization tracing.

### `infalsus_perf_fix.ini` Settings

| Key | Default | Description |
| --- | --- | --- |
| `enabled` | `1` | Master switch (`0` = bypass all fixes for A/B testing) |
| `target_process` | *(blank)* | Optional executable filename filter; leave blank to auto-detect any Unity IL2CPP host next to `GameAssembly.dll` |
| `fix_physics_raycast` | `1` | Layer 1: skip `SyncTransforms`, `RaycastNonAlloc`, and `Camera.ScreenPointToRay` during gameplay; cap menu `SyncTransforms` to 1/frame |
| `fix_cursor_spam` | `1` | Layer 2: process-wide focus-aware `Cursor.set_visible` / `Cursor.set_lockState` deduplication (fixes inverted boolean bug & prevents BongoCat / Alt-Tab desync) |
| `cache_display_metrics` | `1` | Layer 3: cache `Display.main`, `Display.systemWidth/Height`, `Screen.width/height`, and `Application.platform` |
| `display_cache_refresh_ms` | `500` | Periodic `Display` cache refresh interval in ms (always refreshes immediately on resize) |
| `coalesce_menu_mouse` | `1` | Layer 4: coalesce consecutive `MousePosition` events per frame in unlocked menus only (gameplay never coalesced) |
| `batch_gameplay_visuals` | `1` | Layer 5: batch/deduplicate redundant per-packet cursor `Transform` (with read-after-write `get_position` coherence), `Component.transform`, and `Material` writes during gameplay |
| `fix_audio_thread_leak` | `1` | Layer 6: stop leaked 1000 Hz audio clock thread & dispose FMOD handle in `GameScene::OnDestroy()` |
| `optimize_video_player` | `1` | Layer 7A (default ON): enable `skipOnDrop` only for known scenes and clips outside the startup/title exceptions above, and allow video `RenderTexture` capping via the options below |
| `video_rt_cap_to_screen` | `1` | Layer 7A (default ON): when `optimize_video_player` is enabled, scale oversized `VideoPlayer.targetTexture` assignments down to fit the current screen, preserving aspect ratio. Not limited to Boss CGs; the `skipOnDrop` exceptions do not apply to this cap. |
| `video_rt_max_height` | `0` | Layer 7B (default OFF): optional additional height limit (e.g. `720` or `540`), usable with or without the screen cap. `0` disables only the additional height limit. |
| `reduce_post_process_blur` | `0` | Layer 7B (default OFF, optional): force `BlurRendererFeature` downsampled blur path instead of full-res HQ blur |
| `fix_rt_leak` | `1` | Layer 8 (default ON, lossless): `Object.Destroy()` leaked native `RenderTexture`s in `C2DVideoPlayer`, `GenericMeshVideoPlayer`, and `JudgementLineMeshEffect` |
| `fmod_dsp_buffer_length` | `0` | Layer 9 (default OFF, optional): override FMOD DSP buffer length (`0` = vanilla `256`; e.g. `512` for Wine/CrossOver) |
| `fmod_dsp_num_buffers` | `0` | Layer 9 (default OFF, optional): override FMOD DSP buffer count (`0` = vanilla `3`; e.g. `4` for Wine/CrossOver) |
| `fix_boss_vfx_keyword_thrash` | `1` | Layer 10 (default ON, 100% lossless): eliminate per-frame `Material.DisableKeyword → EnableKeyword` thrashing in all 12 Boss `SpecialScene_*.Update()` controllers (up to 22 calls/frame → 0) |
| `boss_vfx_rt_scale` | `100` | Layer 11 (default OFF = `100`, optional low-spec / CrossOver): resolution scale (`50`–`100`%) for `_SpecialScene_*_TempRT` & `_BlurHighQualityTemp` RenderGraph RTs |
| `judgement_vfx_rt_scale` | `100` | Layer 11 (default OFF = `100`, optional): resolution scale (`50`–`100`%) for `JudgementLineMeshEffect` & `BackgroundDiamond` multi-pass blur RTs |
| `il2cpp_init_grace_ms` | `300` | Grace delay (ms) after IL2CPP runtime signals ready (vanilla mode) |
| `init_timeout_sec` | `60` | Startup timeout (seconds) waiting for `GameAssembly.dll` and assemblies (vanilla mode) |
| `bepinex_compat_mode` | `auto` | BepInEx coexistence mode (`auto` = detect `doorstop_config.ini`/`coreclr.dll`, `1` = force window-wait, `0` = disable) |
| `bepinex_init_timeout_sec` | `180` | Extended startup timeout (seconds) when BepInEx is detected (covers first-run Cpp2IL / Il2CppInterop generation) |
| `bepinex_post_window_grace_ms` | `1500` | Extra delay (ms) after `UnityWndClass` appears under BepInEx so `IL2CPPChainloader` & HarmonyX plugins finish first |
| `log_enabled` | `1` | Write diagnostics to `infalsus_perf_fix.log` |
| `log_stats_interval_sec` | `10` | Periodic stats interval in seconds (`0` = startup logs only) |
| `log_hitch_ms` | `0` | Optional single-frame hitch profiler threshold in ms (`0` = off, zero overhead); set to `20` to log per-frame inside/outside timing breakdown and focus/cursor-lock transitions |

---

## Building from Source & Testing

```bash
./scripts/build.sh                # Build standalone hid.dll + dist/InFalsusPerfPatch.zip
./scripts/build_thunderstore.sh   # Build Thunderstore package (BepInEx 6 loader + native core) -> dist/InFalsusPerfPatch-Thunderstore.zip
```

Optional proxy modes: `INFALSUS_PROXY_DLL=winhttp ./scripts/build.sh` (legacy `winhttp.dll`) or `INFALSUS_PROXY_DLL=none ./scripts/build.sh` (standalone `InFalsusPerfPatch.dll` exporting `PerfFix_Initialize` / `PerfFix_Shutdown`).

Run all host unit tests:

```bash
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/test_ring_coalesce.cpp -o /tmp/test_ring_coalesce && /tmp/test_ring_coalesce && rm -f /tmp/test_ring_coalesce
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/test_visual_batch.cpp -o /tmp/test_visual_batch && /tmp/test_visual_batch && rm -f /tmp/test_visual_batch
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/test_audio_leak_fix.cpp -o /tmp/test_audio_leak_fix && /tmp/test_audio_leak_fix && rm -f /tmp/test_audio_leak_fix
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/test_bepinex_compat.cpp -o /tmp/test_bepinex_compat && /tmp/test_bepinex_compat && rm -f /tmp/test_bepinex_compat
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/test_v13_features.cpp -o /tmp/test_v13_features && /tmp/test_v13_features && rm -f /tmp/test_v13_features
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/test_v14_boss_vfx.cpp -o /tmp/test_v14_boss_vfx && /tmp/test_v14_boss_vfx && rm -f /tmp/test_v14_boss_vfx
```

---

## Credits & License

- Licensed under the **MIT License** (see [LICENSE](LICENSE)).
- Uses [MinHook](https://github.com/TsudaKageyu/minhook) (BSD-2-Clause License) for x64 inline hooking.
- Strictly fixes input pipeline and scene teardown performance bugs without altering gameplay mechanics, judgement windows, save files, or DLC checks.
