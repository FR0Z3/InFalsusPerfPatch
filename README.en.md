# In Falsus Performance Patch (`winhttp.dll`)

**Language / 语言**: [简体中文](README.md) | English

> A lightweight standalone runtime performance patch for **In Falsus** (Unity 6000 / IL2CPP) that eliminates two major official performance bugs:  
> 1. **Severe FPS drops whenever moving the mouse** (high-polling-rate gaming mice, thin-and-light laptops/handhelds, Wine/CrossOver compositors)  
> 2. **Progressive FPS degradation over multi-hour sessions** (leaking 1 permanent 1000 Hz spin-wait background thread + FMOD audio handle on every single song play/retry)  
>
> Supports **Windows**, **Linux / Steam Deck (Proton)**, and **macOS (CrossOver / Whisky / Wine)** — drop-in automatic activation, zero edits to original game files, **100% vanilla gameplay judgment preservation**, and immune to future obfuscation updates.

---

## Symptoms Fixed

- **Mouse-movement stutter / FPS crash**: Smooth FPS when stationary, instant FPS drop or CPU spike when moving a **1000–8000 Hz mouse**;
- **Multi-hour slowdown / recording lag**: Smooth right after launch, then progressively slower after 1–3 hours of playing/retrying songs — especially noticeable when recording with OBS;
- **macOS (`WindowServer`) / Linux (Proton) compositor overhead**: OS cursor spam every frame and dozens of zombie spinning threads saturating the OS scheduler.

---

## Technical Post-Mortem: Six Compounding Bugs Found in `GameAssembly.dll`

Disassembly of `Game.Input.dll`, `Game.dll`, and `Game.Audio.dll` inside `GameAssembly.dll` (v1.0.7b, Unity `6000.3.9f1` / IL2CPP) identifies six distinct root causes:

1. **Bug #1 — Inverted Boolean Cursor Spam** (`InputManager.Update()` tail, `RVA 0x4d8f50 .. 0x4d9019`): checks `if (!visible || lockState != Locked)` instead of `if (visible || lockState != Locked)`. Because `visible` is already `false` during gameplay, `!visible` is *always* `true` — spamming `Cursor.set_visible(false)` and `Cursor.set_lockState(Locked)` on 100% of frames (even when stationary due to empty-queue event replay at `RVA 0x4d8a50 .. 0x4d8aed`).
2. **Bug #2 — Per-Packet Full-Scene PhysX Sync & 3× `ScreenPointToRay` + `RaycastNonAlloc`** (`RVA 0x4d8b90 .. 0x4d8da2`, `0x4d77e2`): every raw mouse packet runs `Physics.SyncTransforms()`, **3×** `Camera.ScreenPointToRay()`, and `Physics.RaycastNonAlloc()` — even during locked-cursor gameplay where no UI buttons exist and the gameplay handler ignores the ray completely.
3. **Bug #3 — Per-Packet Display / Screen / Platform Queries** (`InputManager.OnInputSystemEvent`, `RVA 0x4d6a86 .. 0x4d6e80`): queries `Display.main.systemWidth/Height`, `Screen.width/height`, and the process-constant `Application.platform` 6–8 times on every raw OS packet (48,000+ calls/sec at 8000 Hz).
4. **Bug #4 — Zero Menu Mouse-Move Coalescing**: forwards every raw `MousePosition` packet in unlocked menus individually to UI hover logic.
5. **Bug #5 — Per-Packet ~30-iCall Cursor `Transform` / `Material` Storm** (`Gameplay.OnMouseMove`, `RVA 0x5f6180`): synchronously writes cursor `Transform.localPosition` and a dozen `Material` float/texture-offset properties on *every* raw mouse packet within a frame, even though Unity only renders once per frame.
6. **Bug #6 — Permanent 1000 Hz Audio Clock Thread & FMOD Handle Leak in `GameScene::OnDestroy()`** (`RVA 0x704540 .. 0x7047f1` & `Game.Audio.dll::_J._Dg`, `RVA 0x43d590 .. 0x43e033`):
   - Each song play/retry spawns an unnamed background `Thread` looping `while (this.isRunning)` with `ManualResetEventSlim.Wait(TimeSpan.FromMilliseconds(1.0))` (1000 Hz spin-wait + timed wait).
   - `GameScene::OnDestroy()` disposes 7 other audio objects (`+0x170`..`+0x1c0`) but **completely forgets** to stop/dispose field `+0x1e8` (`AudioClockTracker`, `RVA 0x43d590`).
   - Because the running thread's `ThreadStart` delegate holds a strong reference to `this`, the GC can never collect the tracker or its nested FMOD audio handle. After ~140 song plays/retries (~2.8 hours), **~140 zombie threads** hammer the OS scheduler simultaneously (measured `Load Avg: 112.92`, `38%` kernel CPU, `0.54%` idle CPU on a 14-core Apple M4 Pro), tanking FPS and starving OBS recording.

---

## 6-Layer Fix Architecture (20 Hooks, 100% Judgment-Preserving)

```mermaid
flowchart LR
    OS["OS / Wine Raw Mouse Stream<br/>(125 – 8000 Hz)"] --> OnEv["OnInputSystemEvent<br/>[Layer 3] Cache Display / Screen / Platform"]
    OnEv --> RB["inputEventRingBuffer"]
    RB --> Coalesce["Post-InputSystem.Update Hook<br/>[Layer 4] Coalesce MousePosition in Menus ONLY<br/>Gameplay: 100% raw pass-through"]
    Coalesce --> Loop["InputManager.Update Dispatch Loop"]
    Loop -->|"Gameplay (CursorMode.Locked)"| SkipPhys["[Layer 1] Skip SyncTransforms, Raycast & ScreenPointToRay<br/>[Layer 5] Batch & deduplicate Transform / Material writes<br/>100% raw packets, StopwatchTime & Flick reversals untouched"]
    Loop -->|"Menus / Pause"| MenuPhys["[Layer 1] Max 1 SyncTransforms/frame<br/>+ accurate UI hover raycast"]
    SkipPhys --> Flush["Flush final visual state before rendering<br/>[Layer 2] Fix Inverted Boolean Bug (dedup Cursor.set_*)"]
    MenuPhys --> Flush
    Scene["GameScene::OnDestroy()<br/>(Song Exit / Retry / Unload)"] --> Reap["[Layer 6] Stop leaked 1000 Hz audio clock thread & dispose FMOD handle<br/>(isRunning=false -> mre.Set -> Join(500ms) -> Dispose)"]
```

### Guaranteed 100% Vanilla Gameplay Judgment
- **Zero Alteration to Gameplay Input**: Gameplay `MousePosition` packets (`CursorMode.Locked`) are **never coalesced, dropped, delayed, or modified** — every raw packet, exact `StopwatchTime`, `DeltaVector2Value`, Flick direction reversal (`FlickWindow.Clear()`), and `EvaluateChart()` tick executes identically to vanilla.
- **Layer 6 Only Runs on Scene Teardown**: Runs *after* vanilla `GameScene::OnDestroy()` when leaving or reloading a song — never touches the active song's audio clock thread, and automatically becomes a no-op if a future official patch fixes the leak itself.
- **Zero Hardcoded Offsets / Zero Obfuscated Symbols / Zero Background Threads**: All 20 hooks and runtime struct/field/enum layouts are discovered dynamically via public IL2CPP reflection; the init thread exits immediately after attaching hooks.

---

## Installation

Grab `winhttp.dll` and `infalsus_perf_fix.ini` from `dist/InFalsusPerfPatch.zip` (or `dist/InFalsusPerfPatch/`):

### Windows (Drop-In)
1. Steam → right-click **In Falsus** → **Manage** → **Browse local files**.
2. Copy `winhttp.dll` and `infalsus_perf_fix.ini` next to `infalsus.exe` (upgrading from `InFalsusMouseFix`? Just overwrite `winhttp.dll`; legacy `infalsus_mouse_fix.ini` is also supported as a fallback).
3. Launch the game normally.

### Linux / Steam Deck (Proton)
1. Copy `winhttp.dll` and `infalsus_perf_fix.ini` into the game root directory.
2. Set Steam Launch Options to:
   ```bash
   WINEDLLOVERRIDES="winhttp=n,b" %command%
   ```

### macOS (CrossOver / Whisky / Wine)
- **CrossOver Helper Scripts**:
  - Double-click `scripts/EnablePerfFix.command` / `scripts/DisablePerfFix.command`, or run:
    ```bash
    ./scripts/perfctl.sh enable     # Install winhttp.dll, migrate config & register winhttp=native,builtin
    ./scripts/perfctl.sh status     # Check status & tail infalsus_perf_fix.log
    ./scripts/perfctl.sh disable    # Remove winhttp.dll & Wine override
    ./scripts/perfctl.sh uninstall  # Clean up DLL, config & log files
    ```
- **Manual Whisky / Wine Setup**: Copy both files to the game folder and set a per-app override for `infalsus.exe`: `winhttp` = `native,builtin`.
- **macOS (CrossOver + OBS Recording) Tip**: On MacBook Pro XDR displays, refocusing fullscreen *In Falsus* while OBS ScreenCaptureKit is active can trigger a 241-step `EDR_RAMP` ~15s later when the privacy indicator dims, flooding CrossOver's `winemac.so` (`applicationDidChangeScreenParameters:`) for ~6s. Switching the built-in display to a non-EDR preset (`potEDR = 1.0`, e.g. sRGB or a custom P3 preset with HDR/EDR disabled) or triggering OBS recording via a global hotkey without unfocusing the game eliminates this completely.

---

## Verification & Configuration

After launching the game, confirm `infalsus_perf_fix.log` contains:

```text
[INFO] Reflected IL2CPP ABI: objectHeader=0x10, arrayHeader=0x20, unityCachedPtr=0x10
[OK] Reflected enum CursorMode.Locked = 2
[OK] Reflected GameScene audio clock tracker: field=+0x1E8 (thread=+0x18, mre=+0x20, running=+0x28, inner=+0x10/+0x10) -> Layer 6 active
[OK] Reflected enum InputEventType.MousePosition = 6
[READY] Installed and activated 20 optimization hooks. Init thread exiting (0 background threads).
```

### `infalsus_perf_fix.ini` Settings

| Key | Default | Description |
| --- | --- | --- |
| `enabled` | `1` | Master switch (`0` = bypass all fixes for A/B testing) |
| `target_process` | *(blank)* | Optional executable filename filter; leave blank to auto-detect any Unity IL2CPP host next to `GameAssembly.dll` |
| `fix_physics_raycast` | `1` | Layer 1: skip `SyncTransforms`, `RaycastNonAlloc`, and `Camera.ScreenPointToRay` during gameplay; cap menu `SyncTransforms` to 1/frame |
| `fix_cursor_spam` | `1` | Layer 2: fix inverted boolean bug by deduplicating `Cursor.set_visible` / `Cursor.set_lockState` |
| `cache_display_metrics` | `1` | Layer 3: cache `Display.systemWidth/Height`, `Screen.width/height`, and `Application.platform` |
| `display_cache_refresh_ms` | `500` | Periodic `Display` cache refresh interval in ms (always refreshes immediately on resize) |
| `coalesce_menu_mouse` | `1` | Layer 4: coalesce consecutive `MousePosition` events per frame in unlocked menus only (gameplay never coalesced) |
| `batch_gameplay_visuals` | `1` | Layer 5: batch/deduplicate redundant per-packet cursor `Transform` (with read-after-write `get_position` coherence) and `Material` (`SetFloat` / `SetTextureOffset` / `set_color`) writes during gameplay |
| `fix_audio_thread_leak` | `1` | Layer 6: stop leaked 1000 Hz audio clock thread & dispose FMOD handle in `GameScene::OnDestroy()` |
| `il2cpp_init_grace_ms` | `300` | Grace delay (ms) after IL2CPP runtime signals ready |
| `init_timeout_sec` | `60` | Startup timeout (seconds) waiting for `GameAssembly.dll` and assemblies |
| `log_enabled` | `1` | Write diagnostics to `infalsus_perf_fix.log` |
| `log_stats_interval_sec` | `10` | Periodic stats interval in seconds (`0` = startup logs only) |
| `log_hitch_ms` | `0` | Optional single-frame hitch profiler threshold in ms (`0` = off, zero overhead); set to `20` to log per-frame inside/outside timing breakdown and focus/cursor-lock transitions |

---

## Building from Source & Testing

```bash
./scripts/build.sh
```

Run all host unit tests:

```bash
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/test_ring_coalesce.cpp -o /tmp/test_ring_coalesce && /tmp/test_ring_coalesce && rm -f /tmp/test_ring_coalesce
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/test_visual_batch.cpp -o /tmp/test_visual_batch && /tmp/test_visual_batch && rm -f /tmp/test_visual_batch
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/test_audio_leak_fix.cpp -o /tmp/test_audio_leak_fix && /tmp/test_audio_leak_fix && rm -f /tmp/test_audio_leak_fix
```

---

## Credits & License

- Licensed under the **MIT License** (see [LICENSE](LICENSE)).
- Uses [MinHook](https://github.com/TsudaKageyu/minhook) (BSD-2-Clause License) for x64 inline hooking.
- Strictly fixes input pipeline and scene teardown performance bugs without altering gameplay mechanics, judgement windows, save files, or DLC checks.
