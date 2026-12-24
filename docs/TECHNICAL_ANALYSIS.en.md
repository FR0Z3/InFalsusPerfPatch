# In Falsus — Technical Forensics & Disassembly Analysis

**Language / 语言**: [简体中文](TECHNICAL_ANALYSIS.md) | English | [Plain-Language Explainer (ZH)](PLAIN_EXPLAINER.md) | [Back to README](../README.en.md)

> This document provides **complete x86-64 disassembly evidence, equivalent C#/C++ reconstructions, whole-binary cross-reference (xref) counts, zero-tool vanilla reproduction steps, and live runtime telemetry** for the **twelve** binary performance & stability defects (plus BongoCat / CrossOver platform amplifier mechanics) found in **In Falsus** (`v1.0.7b` / BuildID `26151514` and full re-verification on **`v1.5.0` / BuildID `27464125`**).
>
> No game binaries or full decompiled source files are redistributed here. Only minimal diagnostic x86-64 excerpts are quoted, accompanied by a zero-dependency read-only verification script ([`scripts/verify_bugs.py`](../scripts/verify_bugs.py), auto-detecting both `v1.0.7b` and `v1.5.0` with `12/12` checks) so anyone can independently verify every single claim directly against their own legitimate Steam installation.

### Contents & Overview of All 12 Defects

| # | Area | Summary | Key `GameAssembly.dll` RVAs | Patch Layer |
| :---: | :--- | :--- | :--- | :--- |
| **1** | 2.1 Mouse / Input | Inverted `!visible` check in `InputManager.Update()` + empty-queue replay (amplified by BongoCat) | `0x4d8f7a` / `0x4d9000` / `0x4d8ae9` | Layer 2 (Default ON) |
| **2** | 2.1 Mouse / Input | Per-packet `Physics.SyncTransforms` + 3× `ScreenPointToRay` + `RaycastNonAlloc` | `0x4d8cab` / `0x4d8cdf` / `0x4d8d9d` | Layer 1 (Default ON) |
| **3** | 2.1 Mouse / Input | Per-packet `Display` / `Screen` / 2× `Application.platform` queries (dead macOS scroll flip) | `0x4d6a86..0x4d70e6` | Layer 3 (Default ON) |
| **4** | 2.1 Mouse / Input | Uncoalesced 512-slot `RingBuffer<InputEvent>` in unlocked menus | `0x4d911a` / `0x4d8b98` | Layer 4 (Default ON) |
| **5** | 2.1 Mouse / Input | Per-packet gameplay cursor `Transform` / `Component.transform` / `Material` write storm | `0x676c21..0x676c76` / `0x6740d0` | Layer 5 (Default ON) |
| **6** | 2.2 Leaks | `GameScene::OnDestroy()` omits stopping `+0x1e8` 1000 Hz audio clock thread & FMOD handle | `0x704540` / `0x43d590` / `0x43da50` | Layer 6 (Default ON) |
| **7** | 2.2 Leaks | Video players & `JudgementLineMeshEffect` call `RT.Release()` without `Object.Destroy()` | `0x6ac40a` / `0x6ad72b` / `0x475902` | Layer 8 (Default ON) |
| **8** | 2.3 Video / VFX | 2560×1440 CPU-decoded VP8 Boss CGs + uncapped 2K target RT + 0 `skipOnDrop` callers | `0x6ad22a` / `0x6ad25f` / `0x46bc80` | Layer 7 (A ON / B opt) |
| **9** | 2.3 Video / VFX | All 12 Boss `SpecialScene_*::Update()` thrash `DisableKeyword → EnableKeyword` (up to 22×/frame) | `0x5fe40c..0x67b6e6` (79 / 78 sites) | Layer 10 (Default ON) |
| **10** | 2.3 Video / VFX | Zero shader warmup callers + 15 custom RenderGraph passes / 30 full-res post-effect RTs | `0x21bdcd0` / `0x468e50` / `0x20708b0` | Layer 11 (Default OFF) |
| **11** | 2.4 Audio | `FMOD.System.getDriverInfo` rate passed unclamped (>192 kHz) to clock math & `setSoftwareFormat` | `0x442eec` → `0x442f08` → `0x442f8b` | Layer 9 (192k ON) |
| **12** | 2.4 Audio | FMOD device events (`0x2003`) swallowed in `_MGA`, sole `setDriver` caller, Settings UI desyncs via `PlayerPrefs` | `0x443848` / `0x43fd97` / `0x6c3da0` | Layer 12 (A ON / B opt) |

- [1. Binary Fingerprints](#1-binary-fingerprints-chain-of-custody)
- [2. Disassembly Evidence for All 12 Defects](#2-disassembly-evidence-for-all-twelve-binary-defects) ([2.1 Mouse / Input](#21-mouse-input--compositor-pipeline-defects-15--bongocat) · [2.2 Thread & RT Leaks](#22-long-session-thread--rendertexture-leaks-defects-67) · [2.3 Boss CG & VFX](#23-boss-2k-video--in-song-vfx-pipeline-defects-810) · [2.4 Audio Subsystem](#24-audio-subsystem-asio-192-khz--wasapi-device-switching-defects-1112))
- [3. Zero-Trust Independent Verification](#3-zero-trust-independent-verification-no-patch-required)
- [4. Proof of 100% Vanilla Gameplay Judgment Preservation](#4-proof-of-100-vanilla-gameplay-judgment-preservation)
- [5. Proxy Selection (`hid.dll`) & BepInEx 6 Coexistence Forensics](#5-proxy-selection-hiddll--bepinex-6-il2cpp-coexistence-forensics)
- [6. Official Game `v1.5.0` / `v1.5.0b` (Unity `6000.6.12f1` / Metadata `v108`) Audit & New Defects #13–#14](#6-official-game-v150--v150b-unity-6000612f1--metadata-v108-audit--new-defects-1314)

---

## 1. Binary Fingerprints (Chain of Custody)

All virtual addresses (VAs), relative virtual addresses (RVAs), raw machine-code bytes, and cross-references below were verified against an unmodified Steam installation:

| Field | Value |
| --- | --- |
| Title / Version | **In Falsus** `v1.0.7b` |
| Steam App ID / Depot / BuildID | App `3971950` / Depot `3971951` / BuildID `26151514` |
| Depot Manifest ID | `5701068522419632017` |
| Engine / Scripting Backend | Unity `6000.3.9f1` (IL2CPP x86-64 / PE32+) |
| `GameAssembly.dll` Size | `56,802,816` bytes |
| `GameAssembly.dll` SHA-256 | `0314adaedf482bb9c3d8d300b69e1fa47235aaf618033c03bd631ade567ab98f` |
| `UnityPlayer.dll` SHA-256 | `e957f46a61b444f8a6f9bc11b1fbcda5d0c81aaf24206b23f73093cf44a7d528` |
| `global-metadata.dat` SHA-256 | `6232b6f50ed7fa3962bb2f69203f05e4ac919aed1441a0c5c412b69a3749bbb0` |

### PE Section Mapping (`ImageBase = 0x180000000`)

| Section | Virtual Address (RVA) | Virtual Size | Raw File Offset | Conversion (RVA → File Offset) |
| --- | --- | --- | --- | --- |
| `.text` | `0x00001000` | `0x0040b3ac` | `0x00000400` | `file_off = rva - 0xC00` |
| `il2cpp` | `0x0040d000` | `0x021f992e` | `0x0040b800` | `file_off = rva - 0x1800` |

Every instruction quoted below can be checked directly in IDA Pro, Ghidra, Binary Ninja, or `x86_64-w64-mingw32-objdump -d -M intel`.

---

## 2. Disassembly Evidence for All Twelve Binary Defects

### 2.1 Mouse Input & Compositor Pipeline (Defects #1–#5 + BongoCat)

#### Defect #1: Inverted Boolean Check in `InputManager.Update()` + Empty-Queue Event Replay

- **Method**: `Game.Input.dll::ifapp.Game.Input.InputManager::Update()`
- **Location**: Entry `RVA 0x4d88f0`; empty-queue replay `RVA 0x4d8a49..0x4d8ae9`; cursor sync `RVA 0x4d8f50..0x4d9019`
- **Native Targets**:
  - `UnityEngine.Cursor::get_visible` = `RVA 0x21eb2d0`
  - `UnityEngine.Cursor::get_lockState` = `RVA 0x21eb2a0`
  - `UnityEngine.Cursor::set_visible` = `RVA 0x21eb340`
  - `UnityEngine.Cursor::set_lockState` = `RVA 0x21eb300`

#### Raw x86-64 Side-by-Side (Mode 0 Correct vs. Mode 2 Inverted Bug)

```asm
; Query OS cursor state: bl = Cursor.visible, eax/edx = Cursor.lockState
1804d8f50: 33 c9                xor    ecx, ecx
1804d8f52: e8 79 23 d1 01       call   0x1821eb2d0          ; Cursor::get_visible() -> al
1804d8f57: 33 c9                xor    ecx, ecx
1804d8f59: 0f b6 d8             movzx  ebx, al              ; bl = visible (bool)
1804d8f5c: e8 3f 23 d1 01       call   0x1821eb2a0          ; Cursor::get_lockState() -> eax
1804d8f68: 8b d0                mov    edx, eax             ; edx = lockState (0=None, 1=Locked)

; --- Branch A: CursorMode == 0 (Unlocked / Menus — Correct) ---
1804d8f71: 83 39 00             cmp    DWORD PTR [rcx], 0x0
1804d8f74: 0f 85 76 00 00 00    jne    0x1804d8ff0
1804d8f7a: 84 db                test   bl, bl               ; if (!visible) -> set visible=true
1804d8f7c: 74 04                je     0x1804d8f82          ; bytes: 84 db 74 04
1804d8f7e: 85 c0                test   eax, eax             ; if (lockState != None)
1804d8f80: 74 6e                je     0x1804d8ff0          ; already matches -> skip setters
1804d8f82: 33 d2                xor    edx, edx
1804d8f84: b1 01                mov    cl, 0x1              ; visible = true
1804d8f86: e8 b5 23 d1 01       call   0x1821eb340          ; Cursor::set_visible(true)
1804d8f8b: 33 d2                xor    edx, edx
1804d8f8d: 33 c9                xor    ecx, ecx             ; lockState = None (0)
1804d8f8f: e8 6c 23 d1 01       call   0x1821eb300          ; Cursor::set_lockState(None)

; --- Branch C: CursorMode == 2 (Locked / Gameplay — Copy-Paste Inverted Boolean Bug) ---
1804d8ffb: 83 39 02             cmp    DWORD PTR [rcx], 0x2
1804d8ffe: 75 94                jne    0x1804d8f94
1804d9000: 84 db                test   bl, bl               ; [BUG] branches to setter when visible == false!
1804d9002: 74 05                je     0x1804d9009          ; bytes: 84 db 74 05 (should be jne / 75 05)
1804d9004: 83 fa 01             cmp    edx, 0x1             ; skips ONLY when visible==true && lockState==Locked!
1804d9007: 74 8b                je     0x1804d8f94          ; return (skip)
1804d9009: 33 d2                xor    edx, edx
1804d900b: 33 c9                xor    ecx, ecx             ; visible = false
1804d900d: e8 2e 23 d1 01       call   0x1821eb340          ; Cursor::set_visible(false)
1804d9012: 33 d2                xor    edx, edx
1804d9014: b9 01 00 00 00       mov    ecx, 0x1             ; lockState = Locked (1)
1804d9019: e9 71 ff ff ff       jmp    0x1804d8f8f          ; -> Cursor::set_lockState(Locked)
```

In addition, when the input ring buffer is empty, `InputManager.Update()` (`0x4d8a49..0x4d8ae9`) re-enqueues `lastMouseMoveEvent` with `IsReplayed = true` (`1804d8ae9: c6 40 28 01` → `mov BYTE PTR [rax+0x28], 0x1`), forcing the `[rbp+0x30]` "had mouse event" flag to `1` on every frame. Consequently, **even when the mouse is completely stationary**, gameplay calls `Cursor.set_visible(false)` and `Cursor.set_lockState(Locked)` on 100% of frames.

#### Reconstructed C# & Suggested Upstream Fix

```csharp
// Actual binary behavior (0x4d8ffb .. 0x4d9019)
if (cursorMode == CursorMode.Locked)
{
    if (!visible || lockState != CursorLockMode.Locked) // BUG: stray '!'
    {
        Cursor.visible = false;
        Cursor.lockState = CursorLockMode.Locked;
    }
}

// One-character upstream fix:
if (visible || lockState != CursorLockMode.Locked)
```

---

#### Defect #2: Per-Packet `Physics.SyncTransforms()` + 3× `ScreenPointToRay()` + `RaycastNonAlloc()`

- **Methods**: `InputManager::Update()` dispatch loop (`RVA 0x4d8c3f..0x4d8da2`) and `InputManager::ProcessEventOnInputReceiver()` (`RVA 0x4d72e0..0x4d7980`)
- **Whole-Binary Xref Counts**:
  - `Physics::SyncTransforms` (`RVA 0x22ad300`): **1** direct `0xE8` caller in the entire 56 MB binary — `RVA 0x4d8cab`.
  - `Physics::RaycastNonAlloc` (`RVA 0x22aba60`): **1** direct `0xE8` caller in the entire binary — `RVA 0x4d8d9d`.
  - `Camera::ScreenPointToRay` (`RVA 0x217f4f0`): called once in `Update` (`0x4d8cdf`) and across 4 branches in `ProcessEventOnInputReceiver` (`0x4d7476`, `0x4d75ac`, `0x4d76a6`, `0x4d77e2`). During gameplay, 2 active receivers trigger it once each, totaling **exactly 3× per raw mouse packet** (confirmed in live telemetry: `5436 / 1812 = 3.000`).

#### Raw x86-64 Excerpt (`MousePosition` Case inside `InputManager::Update`)

```asm
1804d8c5c: e8 df e2 cd 01       call   0x1821b6f40          ; Screen::get_width()
1804d8c71: e8 9a e1 cd 01       call   0x1821b6e10          ; Screen::get_height()
1804d8ca9: 33 c9                xor    ecx, ecx
1804d8cab: e8 50 46 dd 01       call   0x1822ad300          ; Physics::SyncTransforms()   <-- SOLE caller in binary
1804d8cb0: 48 8b 53 28          mov    rdx, QWORD PTR [rbx+0x28] ; mainCamera
...
1804d8cdf: e8 0c 68 ca 01       call   0x18217f4f0          ; Camera::ScreenPointToRay(pos)
...
1804d8d9d: e8 be 2c dd 01       call   0x1822aba60          ; Physics::RaycastNonAlloc()  <-- SOLE caller in binary
1804d8da2: 89 83 a8 00 00 00    mov    DWORD PTR [rbx+0xa8], eax ; this.raycastHitCount = count
```

At 8000 Hz and 60 FPS (~133 packets/frame), this executes **133 full-scene PhysX transform syncs, 399 ray constructions, and 133 raycasts in a single frame** — even during locked-cursor gameplay where `Gameplay.OnMouseMove` (`RVA 0x5f6180`) only consumes mouse delta and `StopwatchTime` and never reads the raycast hit buffer.

#### Suggested Upstream Fix

1. Run `Physics.SyncTransforms()` at most once per frame in unlocked menu mode rather than per packet.
2. Skip `SyncTransforms`, `ScreenPointToRay`, and `RaycastNonAlloc` when `CursorLockMode == CursorMode.Locked`.

---

#### Defect #3: Per-Packet Display / Screen / Platform Queries in `OnInputSystemEvent()`

- **Method**: `InputManager::OnInputSystemEvent(InputEventPtr, InputDevice)` (`RVA 0x4d65c0..0x4d72d5`)

Static scan confirms **12** native boundary queries inside the raw OS input callback:

| Call Site RVAs | Target Method | Target RVA | Count | Mutability |
| --- | --- | --- | --- | --- |
| `0x4d6a86`, `0x4d6aa2`, `0x4d70b1`, `0x4d70cd` | `Display::get_main` | `0x21998e0` | 4 | Rare (display change) |
| `0x4d6a99`, `0x4d70c4` | `Display::get_systemWidth` | `0x2199b20` | 2 | Rare (resolution change) |
| `0x4d6acb`, `0x4d70e6` | `Display::get_systemHeight` | `0x2199aa0` | 2 | Rare (resolution change) |
| `0x4d6c0b` / `0x4d6c1e` | `Screen::get_width` / `get_height` | `0x21b6f40` / `0x21b6e10` | 2 | Rare (window resize) |
| `0x4d6e4e`, `0x4d6e72` | `Application::get_platform` | `0x2178d70` | 2 | **Process-lifetime constant** |

At 8000 Hz this produces **48,000+ redundant native boundary calls/sec**; live 10-second gameplay logs measure **13,450 Display/Screen** and **2,578 Platform** calls per 10 seconds even at moderate movement rates.

#### Why `Application.platform` Is Queried Twice per Packet (Dead macOS Scroll-Inversion Logic)

Disassembling `0x4d6e25..0x4d6f12` reveals that both `Application::get_platform` calls sit in the scroll-reading tail executed on every mouse event, intended to invert macOS natural scrolling — but broken in three ways at once:

```asm
; Read normalized Mouse.scroll (0x1821f4510 = Vector2::get_normalized), extract scroll.y into xmm6
1804d6e31: 66 4c 0f 6e d0          movq   xmm10, rax
1804d6e3d: 41 0f 28 f2             movaps xmm6, xmm10
1804d6e41: 0f c6 f6 55             shufps xmm6, xmm6, 0x55              ; xmm6 = scroll.y

; Check #1: RuntimePlatform.OSXEditor == 0
1804d6e4e: e8 1d 1f ca 01          call   0x182178d70                   ; Application::get_platform()
1804d6e53: 85 c0                   test   eax, eax                      ; bytes: 85 c0 74 25
1804d6e55: 74 25                   je     0x1804d6e7c

; Check #2: RuntimePlatform.OSXPlayer == 1 (WindowsPlayer == 2 always evaluates both)
1804d6e72: e8 f9 1e ca 01          call   0x182178d70                   ; Application::get_platform()
1804d6e77: 83 f8 01                cmp    eax, 0x1                      ; bytes: 83 f8 01 75 0c
1804d6e7a: 75 0c                   jne    0x1804d6e88

; macOS branch: flip sign bit of scroll.y into xmm9 (.rdata 0x2608470 = 0x80000000)
1804d6e7c: 44 0f 28 ce             movaps xmm9, xmm6
1804d6e80: 44 0f 57 0d e8 15 13 02 xorps  xmm9, XMMWORD PTR [0x182608470] ; xmm9 = -scroll.y

; Only compares xmm9 against 0.0f (.rdata 0x26093c0) — identical to comparing scroll.y != 0.0f
1804d6e88: 44 0f 2e 0d 30 25 13 02 ucomiss xmm9, DWORD PTR [0x1826093c0]
1804d6e92: 74 51                   je     0x1804d6ee5

; Enqueue MouseScroll (type = 5): writes ORIGINAL un-negated xmm6 instead of xmm9!
1804d6ec6: f3 44 0f 11 53 18       movss  DWORD PTR [rbx+0x18], xmm10   ; event.x = scroll.x
1804d6ecc: f3 0f 11 73 1c          movss  DWORD PTR [rbx+0x1c], xmm6    ; [BUG] stores xmm6, NOT xmm9
1804d6ed1: c7 43 10 05 00 00 00    mov    DWORD PTR [rbx+0x10], 0x5
...
; Epilogue restores xmm9 without ever reading the negated value again
1804d6f12: 44 0f 28 8c 24 30 01 00 00 movaps xmm9, XMMWORD PTR [rsp+0x130]
```

Reconstructed C#:

```csharp
Vector2 scroll = mouse.scroll.ReadValueFromEvent(eventPtr).normalized;
float scrollY = (Application.platform == RuntimePlatform.OSXEditor ||
                 Application.platform == RuntimePlatform.OSXPlayer)
                ? -scroll.y
                : scroll.y;
if (scrollY != 0f)
{
    EnqueueScroll(scroll.x, scroll.y); // BUG: passes un-negated scroll.y instead of scrollY
}
```

Because `scroll.y != 0f` is not checked first, `#if UNITY_EDITOR_OSX || UNITY_STANDALONE_OSX` is not used, and *In Falsus* ships exclusively as a Windows binary (so every end user — whether on native Windows, Linux/Proton, or macOS CrossOver/VMs — always evaluates `WindowsPlayer == 2` and fails to short-circuit `||`), the `true` branch has a **0% hit rate for players** and is only reachable inside the developers' own macOS Unity Editor (`OSXEditor == 0`). Worse still, because the enqueued event writes the original un-negated `xmm6` (`scroll.y`) instead of `xmm9`, the sign flip has **zero effect even on the developers' own Macs**, making the entire check 100% dead work.

---

#### Defect #4: Non-Coalesced Menu Queue & `RingBuffer<InputEvent>` Layout

- **Locations**: `InputManager::.ctor` (`RVA 0x4d9090`) and `InputManager::Update` (`RVA 0x4d8b90`)

```asm
; RingBuffer<InputEvent> capacity = 512 (0x200)
1804d911a: ba 00 02 00 00       mov    edx, 0x200           ; bytes: ba 00 02 00 00
1804d9125: e8 d6 73 ca 00       call   0x181180500          ; RingBuffer<InputEvent>::.ctor(512)

; sizeof(InputEvent) == 48 (i * 3 * 16)
1804d8b98: 4c 8d 3c 40          lea    r15, [rax+rax*2]     ; bytes: 4c 8d 3c 40
1804d8b9c: 49 c1 e7 04          shl    r15, 0x4             ; bytes: 49 c1 e7 04
```

Every raw `MousePosition` packet in unlocked menus is dispatched individually to `UIManager` hover code. *(Note: `UIManager` also invokes `ReplayLastMouseMove` at `RVA 0x4d80f0` with `IsReplayed = 1`, which explains why idle menus show `coalesced menu=0` while still skipping redundant `SyncTransforms`.)*

---

#### Defect #5: Per-Packet Gameplay Cursor `Transform` & `Material` Write Storm

- **Call Chain**: `Gameplay::OnMouseMove` (`RVA 0x5f6180`) → `SetGhostCursorPos` (`RVA 0x676b50`) & `UpdateSkyCursorMat` (`RVA 0x6740d0`)

1. **`SetGhostCursorPos` (`RVA 0x676b50..0x676ce0`)**:
   - `0x676c21`: `Transform::set_localPosition` (`RVA 0x2237ba0`, writes `this+0x170`)
   - `0x676c41`: immediately calls `Transform::get_position` (`RVA 0x22371f0`, reads world position of `this+0x170` to compute `this+0x1a8`)
   - `0x676c76`: `Transform::set_localPosition` (`RVA 0x2237ba0`, writes `this+0x1a8`)
   *(Because `0x676c21 → 0x676c41` is a read-after-write dependency, the `v1.0.1` patch hooks `Transform::get_position` and flushes any pending `localPosition` for that specific transform on demand.)*

2. **`UpdateSkyCursorMat` (`RVA 0x6740d0..0x674ee0`)**:
   - **4×** `Material::SetTextureOffset(int, Vector2)` (`RVA 0x21b0f50` at `0x6745ff`, `0x674634`, `0x674669`, `0x67469e`; private `SetTextureOffsetImpl` `0x21b0dd0` is inlined with 0 callers)
   - **4×** `Material::SetFloat(int, float)` (`RVA 0x21af3c0` at `0x6746de`, `0x67470a`, `0x674996`, `0x6749e0`)
   - **2×** `Material::set_color(Color)` (`RVA 0x21b27f0` at `0x674c5b`, `0x674db9`)

Live 10-second gameplay telemetry measures **~15,500 redundant Transform/Material writes per 10 seconds** eliminated by batching until frame render. Moving visual cursor/material updates to `LateUpdate()` fixes this cleanly upstream.

#### Platform Note: Why BongoCat Overlays Amplify Defects #1–#5
- BongoCat installs a global `WH_MOUSE_LL` hook and renders a topmost transparent layered window (`WS_EX_TOPMOST | WS_EX_LAYERED`), forcing Windows DWM out of DirectFlip / Independent Flip. Larger/faster mouse sweeps produce more raw packets per frame, amplifying Defects #1–#5 plus external `Cursor.set_visible` calls (`StoryScene` `0x542b67` / `0x543fb4`, coroutine `0x5676e5`), 4× per-packet `Display.get_main()` (`0x21998e0`), and 2× per-packet `Component.get_transform()` in `Track::_BBA` (`0x673013` / `0x673047`).
- The patch addresses this with process-wide focus-aware `Cursor` deduplication (`Application.isFocused`), `Display.get_main()` caching in Layer 3, and per-frame `Component.get_transform()` caching in Layer 5 (still 0 gameplay coalescing).

---

### 2.2 Long-Session Thread & `RenderTexture` Leaks (Defects #6–#7)

#### Defect #6: Permanent 1000 Hz Audio Clock Thread & FMOD Handle Leak in `GameScene::OnDestroy()`

#### Proof A: `GameScene::OnDestroy()` Disposes 7 Audio Fields, Omitting `+0x1e8`

`Game.dll::ifapp.Game.Scenes.GameScene::OnDestroy()` (`RVA 0x704540..0x7047f1`):

```asm
; Disposes 3 managed audio components (0x180447500)
180704720: 48 8b 8b 70 01 00 00 mov    rcx, QWORD PTR [rbx+0x170]
180704732: e8 c9 2d d4 ff       call   0x180447500
180704737: 48 8b 8b 80 01 00 00 mov    rcx, QWORD PTR [rbx+0x180]
180704749: e8 b2 2d d4 ff       call   0x180447500
18070474e: 48 8b 8b 78 01 00 00 mov    rcx, QWORD PTR [rbx+0x178]
180704760: e8 9b 2d d4 ff       call   0x180447500

; Disposes 4 native audio handles (0x18043cea0)
180704765: 48 8b 8b a0 01 00 00 mov    rcx, QWORD PTR [rbx+0x1a0]
180704773: e8 28 87 d3 ff       call   0x18043cea0
180704778: 48 8b 8b 90 01 00 00 mov    rcx, QWORD PTR [rbx+0x190]
180704786: e8 15 87 d3 ff       call   0x18043cea0
18070478b: 48 8b 8b b0 01 00 00 mov    rcx, QWORD PTR [rbx+0x1b0]
180704799: e8 02 87 d3 ff       call   0x18043cea0
18070479e: 48 8b 8b c0 01 00 00 mov    rcx, QWORD PTR [rbx+0x1c0]
1807047ac: e8 ef 86 d3 ff       call   0x18043cea0

; Returns without EVER touching [rbx+0x1e8] (AudioClockTracker)!
1807047f1: c3                   ret
```

#### Proof B: The Developers Wrote `StopAndDispose` (`0x43d590`), But Only Called It on Mid-Scene Replacement

```asm
18043d590: 40 53                push   rbx
18043d592: 48 83 ec 20          sub    rsp, 0x20
18043d596: 48 8b d9             mov    rbx, rcx
18043d599: c6 41 28 00          mov    BYTE PTR [rcx+0x28], 0x0   ; this.isRunning = false
18043d59d: 48 8b 49 20          mov    rcx, QWORD PTR [rcx+0x20]  ; this.mre
18043d5ad: e8 6e 9d 52 01       call   0x181967320                ; mre.Set()
18043d5b2: 48 8b 4b 18          mov    rcx, QWORD PTR [rbx+0x18]  ; this.thread
18043d5bd: e8 de 1d 53 01       call   0x18196f3a0                ; thread.Join()
18043d5c2: 48 8b 7b 10          mov    rdi, QWORD PTR [rbx+0x10]  ; this.innerWrapper
18043d5d3: 48 8b 4f 10          mov    rcx, QWORD PTR [rdi+0x10]  ; innerWrapper.audioHandle
18043d5de: e8 bd f8 ff ff       call   0x18043cea0                ; Dispose FMOD handle
18043d5fd: c3                   ret
```

Whole-binary `0xE8` xref scan results:
- `AudioClockTracker::.ctor` (`0x43d610`) has **2** callers: `0x709949` (scene init) and `0x70962c` (replacement).
- `AudioClockTracker::StopAndDispose` (`0x43d590`) has **exactly 1** caller: `0x70960f` (just before overwriting `this+0x1e8` inside `0x7095d0`).
- **`GameScene::OnDestroy()` never calls `0x43d590`**, permanently leaking the final `AudioClockTracker` on every song completion, exit, or retry.

#### Proof C: Unstoppable 1000 Hz Background Spin-Wait Loop (`0x43da50..0x43e033`)

```asm
; 0x43db2c loads IEEE-754 double 1.0 from RVA 0x2609110 into xmm9
18043dfcc: 48 8b 4d 20          mov    rcx, QWORD PTR [rbp+0x20]  ; this.mre
18043dfdb: e8 d0 a4 52 01       call   0x1819684b0                ; mre.get_IsSet()
18043dfe2: 75 3b                jne    0x18043e01f
18043dfff: 41 0f 28 c1          movaps xmm0, xmm9                 ; 1.0 ms
18043e003: e8 c8 d5 4d 01       call   0x18191b5d0                ; TimeSpan::FromMilliseconds(1.0)
18043e01a: e8 11 98 52 01       call   0x181967830                ; mre.Wait(1ms) -> 1000 Hz spin + timed wait!
18043e01f: 48 8b 4d 20          mov    rcx, QWORD PTR [rbp+0x20]
18043e02a: e8 f1 91 52 01       call   0x181967220                ; mre.Reset()
18043e02f: 80 7d 28 00          cmp    BYTE PTR [rbp+0x28], 0x0   ; while (this.isRunning)
18043e033: 0f 85 27 fb ff ff    jne    0x18043db60
```

Because the running thread's `ThreadStart` delegate holds a strong reference to `this`, the GC can never reclaim the tracker or its FMOD handle. After ~140 song plays/retries (~2h 47m), **~140 permanent zombie threads** hammer the scheduler simultaneously (measured `Load Avg: 112.92`, `38%` kernel CPU, `0.54%` idle CPU on a 14-core Apple M4 Pro; memory grew from 2.4 GB to 3.8 GB).

#### Suggested Upstream Fix

```csharp
// Add inside GameScene::OnDestroy():
this.audioClockTracker?.Dispose();
this.audioClockTracker = null;
```

---

#### Defect #7: Native `RenderTexture` Leak (`Release()` Without `Object.Destroy()`)

- **Functions & Locations**:
  - `Game.dll::ifapp.Game.UI.C2DVideoPlayer::OnDestroy()` (`RVA 0x6ac180..0x6ac4d4`, calls `RenderTexture::Release` at `0x6ac40a`)
  - `Game.dll::ifapp.Game.UI.GenericMeshVideoPlayer::OnDestroy()` (`RVA 0x6ad5d0..0x6ad7b2`, calls `RenderTexture::Release` at `0x6ad72b`)
  - `Game.dll::.JudgementLineMeshEffect::OnDisable()` (`RVA 0x475830..0x4759be`, calls `RenderTexture::Release` 3× at `0x475902`, `0x475937`, `0x47596f`)
- **Whole-Binary Xref Audit**:
  - Across all 9 `RenderTexture::.ctor(RenderTextureDescriptor)` (`RVA 0x21dd030`) and 10 `RenderTexture::Release()` (`RVA 0x21dc1c0`) sites in game code, these three high-frequency components call `rt.Release()` and null their managed field **without calling `UnityEngine.Object.Destroy(rt)`**.
  - Meanwhile, `Resources.UnloadUnusedAssets()` has **0 callers** (stripped by IL2CPP) and `GC.Collect()` has **0 callers**. While `Release()` frees the GPU backing surface, the native C++ `UnityEngine::RenderTexture` wrapper objects accumulate across every song (`JudgementLineMeshEffect` ×3 RTs) and every video playback during 10–20 hour sessions.

#### Disassembly Proof

```asm
; --- (A) C2DVideoPlayer::OnDestroy (0x6ac3d2 .. 0x6ac413) ---
1806ac3d9: 48 8b 5f 30          mov    rbx, QWORD PTR [rdi+0x30]  ; this.renderTexture
1806ac3f2: e8 99 18 b6 01       call   0x18220dc90                ; UnityEngine.Object::op_Implicit(rt)
1806ac3f9: 74 18                je     0x1806ac413
1806ac40a: e8 b1 fd b2 01       call   0x1821dc1c0                ; RenderTexture::Release()
1806ac40f: 48 89 6f 30          mov    QWORD PTR [rdi+0x30], rbp  ; this.renderTexture = null (no Object::Destroy!)

; --- (B) GenericMeshVideoPlayer::OnDestroy (0x6ad6f9 .. 0x6ad738) ---
1806ad6f9: 48 8b 7b 40          mov    rdi, QWORD PTR [rbx+0x40]  ; this.renderTexture
1806ad72b: e8 90 ea b2 01       call   0x1821dc1c0                ; RenderTexture::Release()
1806ad730: 48 c7 43 40 00 00 00 00 mov QWORD PTR [rbx+0x40], 0x0  ; this.renderTexture = null (no Object::Destroy!)

; --- (C) JudgementLineMeshEffect::OnDisable (0x4758eb .. 0x475974, 3 RTs per song exit/retry) ---
1804758eb: e8 70 d3 b4 01       call   0x181fc2c60                ; RTHandle::Release(rtHandle1)
180475902: e8 b9 68 d6 01       call   0x1821dc1c0                ; rt1.Release() ([rbx+0x78])
180475907: 48 89 7b 78          mov    QWORD PTR [rbx+0x78], rdi  ; rt1 = null (no Object::Destroy! Repeated for +0x80 & +0x88)
```

#### Equivalent C# Reconstruction & Suggested Upstream Fix

```csharp
// Actual binary behavior
if (this.renderTexture)
{
    this.renderTexture.Release();
    this.renderTexture = null; // BUG: native RenderTexture object never destroyed
}

// Suggested upstream fix:
if (this.renderTexture)
{
    this.renderTexture.Release();
    UnityEngine.Object.Destroy(this.renderTexture);
    this.renderTexture = null;
}
```

---

### 2.3 Boss 2K Video & In-Song VFX Pipeline (Defects #8–#10)

> **Key Distinction**: Boss CG lag (intro cutscenes) is caused by Defect #8 (`2560×1440` CPU-decoded VP8 WebM videos), whereas in-song Boss VFX lag is caused by Defects #9 and #10 inside the 12 `SpecialScene_*` shader/RenderGraph controllers.

#### Defect #8: 2560×1440 CPU-Decoded VP8 Boss CG Videos + Uncapped Target `RenderTexture` + Full-Res HQ Blur

- **Assets & Functions**:
  - 11 Boss intro BGA Addressables bundles (`Albedo/CodeLeviathan/Enigma/Zetta/PhylaXron/...-BGAIntro.webm`) are **145.6–169.9 MB each** (**1.72 GB total**). Parsing their WebM EBML headers confirms **`V_VP8`** at **`2560 × 1440`** (some with alpha).
  - Unity Windows/Wine decodes WebM VP8 **100% on the CPU (`libvpx`)** with zero GPU hardware decode, uploading ~14.7 MB RGBA frames per tick.
  - `VideoPlayer::set_skipOnDrop` has **0 callers** globally, and `C2DVideoPlayer::_ne` (`0x6ad22a`) / `GenericMeshVideoPlayer::_Te` (`0x6adca8`) always allocate full `2560 × 1440` `RenderTexture`s even on 1080p or 720p displays.
  - This explains why high-end desktop CPUs never notice Boss CG stutter while laptops, integrated GPUs, and macOS CrossOver (Rosetta 2 translating `libvpx`) drop frames sharply.
  - Note: All 5 URP `ScriptableRendererFeature` passes in `Game.Common.Rendering.dll` (`Blur`, `AnalogGlitch`, `ChromaticAberration`, `Crt`, `GlassEffect`) were verified to early-out properly when intensity is `0`; when active, `RuntimeRendererFeaturesAccess::SetBlur` (`RVA 0x46bc80`) toggles `BlurSettings.IsHigherResolution` (`+0x14`).

#### Disassembly Proof & Equivalent C#

```asm
; C2DVideoPlayer::_ne (0x6ad1fa .. 0x6ad263)
1806ad22a: e8 01 fe b2 01       call   0x1821dd030                ; new RenderTexture(desc) (native 2560x1440)
1806ad25f: e8 dc 73 f1 01       call   0x1825c4640                ; videoPlayer.set_targetTexture(rt)

; RuntimeRendererFeaturesAccess::SetBlur (0x46bc80 .. 0x46bcd7)
18046bca9: f3 0f 11 50 10       movss  DWORD PTR [rax+0x10], xmm2 ; settings.BlurAmount = blurAmount
18046bccf: 44 88 48 14          mov    BYTE PTR [rax+0x14], r9b   ; settings.IsHigherResolution = isHigherResolution
```

```csharp
// Layer 7A (default ON, NEVER skips videos):
// - Static xref scan confirms 0 callers of VideoPlayer::set_url; 100% of game videos use VideoPlayer.clip
//   (set_clip is called immediately before Prepare()). GameObject::get_scene(0) (0x2205820) returns a 4-byte
//   SceneHandle in EAX, verified dynamically at runtime via GetArrayElementSize(Scene) == 4.
// - Enables videoPlayer.skipOnDrop = true on Prepare() / Play() for identified scenes/clips outside
//   StartUpScene, TitleScene, and Main-Title-Bg-V3-Loop (preserving vanilla intro/title playback).
// - Caps oversized 2560x1440 RenderTexture to current Screen.width x Screen.height before Prepare()
//   (44% fewer pixels at 1080p, 75% fewer at 720p; optional video_rt_max_height for low-spec).
// Layer 7B (default OFF): optional SetBlur(..., isHigherResolution: false) uses built-in downsampled blur.
```

---

#### Defect #9: Per-Frame `Material.DisableKeyword → EnableKeyword` Thrashing Across All 12 Boss `SpecialScene_*::Update()`

- **Call chain**: `GameScene::Update()` (`0x705c60` → `0x705dee`) → `Gameplay::Update()` (`0x5f9490` → `0x5f98bd: call [rax+0x188]`) → all 12 Boss `SpecialScene_*::Update()` (`0x5fe40c..0x67b6e6`).
- **Disassembly (`SpecialScene_1::Update`, `0x5fe4dd..0x5fe576`, repeated across all 12 Boss scenes)**:

```asm
1805fe4dd: 48 8d 93 b0 00 00 00  lea    rdx, [rbx+0xb0]          ; in LocalKeyword (24 bytes)
1805fe4e7: e8 44 94 ba 01        call   0x1821a7930              ; [BUG] Material::DisableKeyword(kw) unconditionally every frame
1805fe4f9: f3 0f 10 40 10        movss  xmm0, DWORD PTR [rax+0x10]
1805fe501: 0f 2f c7              comiss xmm0, xmm7               ; if (weight > 0.0f)
1805fe504: 76 75                 jbe    0x1805fe57b
1805fe520: e8 db 97 ba 01        call   0x1821a7d00              ; [BUG] immediately re-calls EnableKeyword(kw) 5 insns later!
1805fe576: e8 45 0e bb 01        call   0x1821af3c0              ; Material::SetFloat(propId, weight)
```

- **Whole-binary Xref counts**: All **79** `Material::DisableKeyword(in LocalKeyword)` and **78** `Material::EnableKeyword(in LocalKeyword)` call sites in `GameAssembly.dll` live inside these 12 Boss controllers (`[3, 4, 11, 8, 11, 6, 3, 6, 7, 10, 6, 4]` disables / `[3, 4, 11, 8, 11, 5, 3, 6, 7, 10, 6, 4]` enables — up to **22 redundant `ON → OFF → ON` keyword mutations per frame** on the same `Material` during steady-state Boss VFX!).
- **Layer 10 fix (default ON, 100% lossless)**: Scopes deferred `DisableKeyword` to `GameScene::Update()` via `MaterialKeywordGuard` (`src/material_keyword_guard.h`), cancelling matched steady-state `Disable → Enable` pairs to **0 native calls** while flushing any unmatched disables before `LateUpdate()` / rendering and maintaining strict `IsKeywordEnabled` / `set_shader` / `GameScene.OnDestroy` coherence.

---

#### Defect #10: Zero Shader Warmup Callers + Stacked Full-Res URP RenderGraph Blits

- **Zero Shader Warmup**: Whole-binary Xrefs confirm **`0` callers** of `Shader::WarmupAllShaders()` (`0x21bdcd0`) and **`0` callers** of `ShaderVariantCollection::WarmUp()` (`0x22133d0` / `0x221343a`). First-time Boss Challenge plays trigger synchronous D3D11 / DXVK / D3DMetal shader variant / PSO compilation hitches as new 3–11 keyword combinations activate mid-song. *(By design, the patch does NOT blindly call `Shader.WarmupAllShaders()` at startup to avoid 15–60s launch freezes; upstream should ship a curated `ShaderVariantCollection` warmed during song transitions.)*
- **Full-Res Stacked URP RenderGraph Passes**: `Hub::AddRenderGraph` (`0x468e50`, **15** registrations: 12 Boss `_SpecialScene_*_TempRT` full-res `Apply + CopyBack` dual-blit passes at `RenderPassEvent=600` + `JudgementLineMeshEffect` 8-pass/4-RT blur + `BackgroundDiamond` 5-pass/4-RT blur + `LatentDualityBackgroundV1`), plus **30** `UniversalRenderer::CreateRenderGraphTexture` (`0x20708b0`) call sites across `Game` & `Game.Common.Rendering`.

```asm
; SpecialScene_1 RenderGraph pass (0x603625..0x603717): full-res _SpecialScene_*_TempRT + 2x full-screen blit
180603690: 4c 8b 0d 09 f8 bb 02  mov    r9, [rip+0x2bbf809]      ; "_SpecialScene_Chronophobia_TempRT"
1806036cb: e8 e0 d1 a6 01        call   0x1820708b0              ; UniversalRenderer::CreateRenderGraphTexture(fullResDesc)
1806036f1: e8 da be ff ff        call   0x1805ff5d0              ; Pass 1: Blit activeColor -> TempRT (Boss Shader)
180603717: e8 54 00 00 00        call   0x180603770              ; Pass 2: Blit TempRT -> activeColor (CopyBack)
```

- **Layer 11 fix (default OFF = `100`, optional low-spec / CrossOver tuning)**: Hooks `UniversalRenderer::CreateRenderGraphTexture` with dynamic `RenderTextureDescriptor` reflection and strict prefix allowlist (`_SpecialScene_*`, `_BlurHighQualityTemp`, `_JudgementLine_*`, `_BackgroundDiamond_*`) to optionally downscale offscreen Boss/Judgement VFX RTs (`boss_vfx_rt_scale`, `judgement_vfx_rt_scale`), never touching camera color, depth, shadow, or UI targets.

---

### 2.4 Audio Subsystem: ASIO >192 kHz & WASAPI Device Switching (Defects #11–#12)

#### Defect #11: `FMOD.System.getDriverInfo` Sample Rate Passed Unclamped (>192 kHz) to Audio Clock & `setSoftwareFormat`

> Discovered and verified on a 384 kHz ASIO DAC (Fosi K7) by **[@FR0Z3](https://github.com/FR0Z3)** in [PR #1](https://github.com/Nanagokyuu/InFalsusPerfPatch/pull/1).

- **Whole-binary Xref counts**: `FMOD.System::getDriverInfo(7)` (`RVA 0x43b6e0`, sole overload) has 2 callers (`0x44271c` enumeration, `0x442eec` audio core init); `FMOD.System::setSoftwareFormat(3)` (`RVA 0x43c050`) has **1 sole caller** (`0x442f8b`).
- **Root cause**: FMOD Core enforces a maximum software mixer rate of **`192000 Hz`** (`FMOD_ERR_INVALID_PARAM` above 192 kHz). On >192 kHz ASIO devices (e.g. 384 kHz), the game stores the unclamped rate in `[static+0xC8]`, derives its audio clock conversion ratios (`+0xD0`, `+0xD8`) from it, and passes it directly into `setSoftwareFormat` — failing audio init and hanging startup.

```asm
; --- (A) Unclamped getDriverInfo -> audio clock math -> setSoftwareFormat (0x442eec..0x442f94) ---
180442eec: e8 ef 87 ff ff          call   0x18043b6e0                ; FMOD.System::getDriverInfo(..., out [static+0xC8], ...)
180442f08: 8b 99 c8 00 00 00       mov    ebx, DWORD PTR [rcx+0xc8]  ; unclamped sampleRate (e.g. 384000)
180442f25: f2 0f 5e c8             divsd  xmm1, xmm0                 ; [static+0xD0] = (double)sampleRate / StopwatchFreq
180442f59: f2 0f 59 c6             mulsd  xmm0, xmm6                 ; [static+0xD8] = (double)sampleRate * 0.001
180442f85: 8b 92 c8 00 00 00       mov    edx, DWORD PTR [rdx+0xc8]  ; unclamped sampleRate (e.g. 384000)
180442f8b: e8 c0 90 ff ff          call   0x18043c050                ; [BUG] FMOD.System::setSoftwareFormat(rate, 0, 2) -> ERR_INVALID_PARAM!

; --- (B) Game.Audio FMOD default DSP buffer (0x443236 .. 0x443398) ---
180443236: c7 44 24 50 00 01 00 00 mov DWORD PTR [rsp+0x50], 0x100   ; 256 samples
18044323e: c7 84 24 88 00 00 00 03 mov DWORD PTR [rsp+0x88], 0x3     ; 3 buffers (~16ms)
180443398: e8 93 89 ff ff          call 0x18043bd30                  ; FMOD.System::setDSPBufferSize(256, 3)

; --- (C) ifapp_fmod_native.dll clock extrapolation (0x1800021ac .. 0x1800021ff) ---
1800021ac: 48 8b 1d c5 9a 01 00    mov    rbx, QWORD PTR [rip+0x19ac5] ; lastDspSamples
1800021b3: 48 8b 15 c6 9a 01 00    mov    rdx, QWORD PTR [rip+0x19ac6] ; lastQpcTicks
1800021eb: 48 2b ea                sub    rbp, rdx                     ; deltaTicks = nowQpc - lastQpcTicks
1800021f7: e8 44 fd ff ff          call   0x180001f40                  ; TicksToSamples(deltaTicks, sampleRate)
1800021fc: 48 03 c3                add    rax, rbx                     ; audioSamples independent of Unity FPS
```

- **Why clamping at `getDriverInfo` (not `setSoftwareFormat`) is essential**: Clamping only in `setSoftwareFormat` would leave the game's audio clock factors (`+0xD0`, `+0xD8`) computed at 384 kHz while FMOD mixes at 192 kHz, causing a 2× rhythm timing desync. Clamping successful `getDriverInfo` results above `192000 Hz` keeps both software mixer and audio clock strictly synchronized without directly touching hardware rates.
- **CrossOver / Wine progressive A/V drift note**: Because `ifapp_fmod_native.dll` (excerpt C) extrapolates audio time via hardware QPC completely independently of Unity FPS, per-song leaks from Defects #6 and #7 compound render-queue latency on low-RAM macOS CrossOver while audio remains unaffected (+80–90 ms/song drift). Layers 6 + 8 fix the root cause; Layer 9 also provides optional default-off DSP buffer overrides and `INFALSUS_PERFPATCH_FMOD_TRACE=1`.

---

#### Defect #12: WASAPI Playback Device Switching Desync (`0x2003` Events Swallowed in `_MGA`, Sole `setDriver` Caller, Settings UI Blindly Trusts `PlayerPrefs`)

- **Not a Unity Engine Audio Bug**: Whole-binary scans confirm **`0` callers** of `UnityEngine.AudioSettings` or `UnityEngine.AudioListener` across `Game.dll` and `Game.Audio.dll`. *In Falsus* bypasses Unity audio completely and drives **FMOD Core (`fmodstudio.dll`)** directly via `Game.Audio.dll!_J._IF` and `ifapp_fmod_native.dll`.
- **Three-Part Root Cause**:
  1. **#12A (Hardcoded Hardware GUID, No "System Default")**: `StartUpScene::Start` (`0x6afa00..0x6afbdc`) and `UiSettingAudioPanel::_FK` (`0x6b62b0..0x6b6585`) persist the concrete physical device's 36-char GUID to `PlayerPrefs["audio_device"]` (alongside `"audio_device_output_type"` `0=WASAPI / 1=ASIO` and `"audio_device_buffer_size"`). `_J._IF::_kGA` (`0x4424a0..0x442927`) only lists physical devices plus trailing `FMOD_OUTPUTTYPE_NOSOUND`.
  2. **#12B (Causes Case 1 — Switching Windows Default Device Leaves Game Stuck on Old Output)**: `_J._IF::_lGA` (`0x443848..0x443851`) registers `ifapp_fmod_native_get_system_callback()` with mask **`0x2063`** (`DEVICELISTCHANGED 0x1 | DEVICELOST 0x2 | PREMIX 0x20 | POSTMIX 0x40 | DEVICEREINITIALIZE 0x2000`), and `ifapp_fmod_native.dll` (`0x1800014bf..0x18000151d`) enqueues `0x2003` events (`ev.kind = 1`). However, managed consumer `_J._IF::_MGA` (`0x43fd97..0x43fe79`) **only sets `Volatile.Write(ref _devicesDirty, true)`** and discards `ev.subType`. Whole-binary `FMOD.System::setDriver` (`0x43bdd0`) has **1 sole caller** (`0x442e6a` inside init).
  3. **#12C (Causes Case 2 — UI Shows "Headphones" While Audio Plays on Speakers, Requiring Switch Away & Back)**: `UiSettingAudioPanel::_oE` (`0x6b8c88..0x6b8d52`) highlights the dropdown from `PlayerPrefs["audio_device"]` rather than querying FMOD's active driver. Dropdown click handler `_yA::_iK` (`0x6c3da0..0x6c3db5`) checks `pickedGuidStr != PlayerPrefs.GetString("audio_device")` — short-circuiting `_FK()` if FMOD silently fell back to Speakers after a headset disconnect/sleep while `PlayerPrefs` still held the headset GUID.

```asm
; --- (A) _J._IF::_lGA (0x443848..0x443856): registers 0x2063 system callback mask ---
180443848: 41 b8 63 20 00 00       mov    r8d, 0x2063               ; DEVICELISTCHANGED|DEVICELOST|PREMIX|POSTMIX|DEVICEREINITIALIZE
180443851: e8 8a 84 ff ff          call   0x18043bce0               ; FMOD.System::setCallbackRaw

; --- (B) _J._IF::_MGA (0x43fd97..0x43fe79): swallows 0x2003 events into _devicesDirty only ---
18043fd97: f6 04 cf 01             test   BYTE PTR [rdi+rcx*8], 0x1 ; ev.kind & 1
...
18043fe75: c6 41 40 01             mov    BYTE PTR [rcx+0x40], 0x1  ; [BUG] _devicesDirty = true; no setDriver, no PlayerPrefs sync!

; --- (C) _yA::_iK (0x6c3da0..0x6c3db7): dropdown click short-circuits against stale PlayerPrefs ---
1806c3da0: e8 9b 75 b2 01          call   0x1821eb340               ; PlayerPrefs::GetString("audio_device", ...)
1806c3dae: e8 ...                  call   System.String::op_Inequality(pickedGuidStr, prefGuidStr)
1806c3db3: 84 c0                   test   al, al
1806c3db5: 74 74                   je     0x1806c3e2b               ; [BUG] returns early, skipping _FK()!
```

- **`fmodstudio.dll` Live-Switch Safety Proof**: Disassembly of `fmodstudio.dll!0x1802004c0..0x1802005d9` (`SystemI::setDriverInternal`) confirms `FMOD_System_SetDriver(sys, idx)` compares the target GUID against `this->mDriverGuid` (`[rbx+0xE4]`, no-op if unchanged) and only runs `stopOutput() → startOutput(idx)` — **keeping the software mixer, all channels/sounds, and the `ifapp_fmod_native` `PREMIX | POSTMIX` clock DSP intact (zero BGM cuts, zero timing drift)**.
- **Layer 12 Fix (100% public unobfuscated symbols, strictly WASAPI-only, ASIO/NOSOUND untouched)**:
  - Wraps the native callback returned by `ifapp_fmod_native_get_system_callback()` via MinHook (calling `orig_cb` FIRST to preserve `PREMIX | POSTMIX` rhythm timing), latching `type & 0x2003` atomically;
  - Executes 200 ms debounced checks inside `FMOD.System::update()` (with BepInEx 6 late-attach support and up to 3×500 ms backoff retries for slow USB/Bluetooth endpoints);
  - **Layer 12A (Default ON, lossless)**: recovers reconnected target devices and syncs FMOD's real output GUID into `PlayerPrefs["audio_device"]` **on the Unity main thread** inside `PlayerPrefs::GetString`, eliminating Case 2 cleanly;
  - **Layer 12B (Default OFF, optional)**: auto-follows Windows default playback device (driver `0`) on startup and live changes under WASAPI, automatically yielding if the user manually pins a non-default device in Settings;
  - **C-ABI v4 & Visual Configurator (`v1.5.0`)**: upgrades `PerfFixExternalConfig` backwards-compatibly to `v4` (144 bytes); Thunderstore builds expose bilingual native BepInEx `Config.Bind` entries for r2modman/Gale Config Editor, and the GitHub standalone bundle includes lightweight native Win32 sidebar configurators (**`Config.exe`** for English & **`补丁设置.exe`** for Chinese) with DPI awareness, 4 scenario presets, and comment-preserving INI I/O.

---

## 3. Zero-Trust Independent Verification (No Patch Required)

### Method A: 60-Second Vanilla Repro (Task Manager Only)

1. Launch an **unmodified** copy of *In Falsus*.
2. Open **Task Manager → Details → Select Columns → Threads** (Windows) or **Activity Monitor → View → Columns → Threads** (macOS), and watch `infalsus.exe`.
3. Start any song, note the thread count, and click **Retry 10 times**.
4. **Result**: Thread count permanently increases by **+10** and never drops even after returning to the title screen and waiting several minutes.

### Method B: 2-Second Read-Only Static Verifier

Run the standard-library-only Python verifier [`scripts/verify_bugs.py`](../scripts/verify_bugs.py) against your own Steam copy:

```bash
python3 scripts/verify_bugs.py "/path/to/In Falsus/GameAssembly.dll"
```

Verified output against official `v1.0.7b` (BuildID `26151514`):

```text
[PASS] Bug #1: Inverted !visible check in CursorMode.Locked + empty-queue replay
       mode0_check_0x4d8f7a: 84db740485c0746e
       mode2_check_0x4d9000: 84db740583fa01748b
[PASS] Bug #2: Per-packet Physics.SyncTransforms & RaycastNonAlloc (sole callers in binary)
       Physics::SyncTransforms_global_callers: ['0x4d8cab']
       Physics::RaycastNonAlloc_global_callers: ['0x4d8d9d']
[PASS] Bug #3: Per-packet Display / Screen / Application.platform queries in OnInputSystemEvent
[PASS] Bug #4: RingBuffer<InputEvent>(512) & 48-byte InputEvent stride (no menu coalescing)
[PASS] Bug #5: Per-packet Transform (write->read->write) & Material writes in Gameplay
[PASS] Bug #6: GameScene::OnDestroy() omits AudioClockTracker (+0x1e8) 1000 Hz thread stop
       OnDestroy_disposed_field_offsets: ['0x170', '0x180', '0x178', '0x1a0', '0x190', '0x1b0', '0x1c0']
       OnDestroy_touches_0x1e8: False
       StopAndDispose_0x43d590_global_callers: ['0x70960f']
[PASS] Bug #7 (v1.3.0): C2DVideoPlayer / GenericMeshVideoPlayer / JudgementLineMeshEffect Release() RTs without Object.Destroy()
       C2DVideoPlayer_OnDestroy_Release_0x6ac40a: 0x21dc1c0
       GenericMeshVideoPlayer_OnDestroy_Release_0x6ad72b: 0x21dc1c0
       JudgementLineMeshEffect_OnDisable_3x_Release: ['0x21dc1c0', '0x21dc1c0', '0x21dc1c0']
       Object_Destroy_calls_in_RT_teardown_blocks: 0
[PASS] Bug #8 (v1.3.0): Uncapped VideoPlayer RT (0 skipOnDrop callers) & FMOD default 256x3 DSP buffer
       VideoPlayer_set_skipOnDrop_global_callers: 0
       C2DVideoPlayer_rt_ctor_0x6ad22a: 0x21dd030
       C2DVideoPlayer_set_targetTexture_0x6ad25f: 0x25c4640
       FMOD_default_dsp_256_bytes_0x443236: c744245000010000
       FMOD_default_numbuf_3_bytes_0x44323e: c784248800000003000000
       FMOD_setDSPBufferSize_call_0x443398: 0x43bd30
[PASS] Bug #9 (v1.4.0): All 12 Boss SpecialScene_*.Update() thrash Material.DisableKeyword -> EnableKeyword every frame
       Material_DisableLocalKeyword_global_callers: 79
       Material_EnableLocalKeyword_global_callers: 78
       per_boss_scene_disable_counts: [3, 4, 11, 8, 11, 6, 3, 6, 7, 10, 6, 4]
       per_boss_scene_enable_counts: [3, 4, 11, 8, 11, 5, 3, 6, 7, 10, 6, 4]
       max_keyword_transitions_per_frame: 22
[PASS] Bug #10 (v1.4.0): Zero Shader warmup callers + 15 custom RenderGraph passes / 30 Game/Rendering RG textures
       Shader_WarmupAllShaders_callers: 0
       ShaderVariantCollection_WarmUp_callers: 0
       Hub_AddRenderGraph_callers: 15
       CreateRenderGraphTexture_game_and_rendering_callers: 30
[PASS] Bug #11 (v1.4.2): FMOD.System.getDriverInfo rate passed unclamped (>192 kHz) to audio clock & setSoftwareFormat
       FMOD_getDriverInfo_callers: ['0x44271c', '0x442eec']
       FMOD_setSoftwareFormat_callers: ['0x442f8b']
       clock_rate_load_0x442f08: 8b99c8000000
       sw_format_rate_load_0x442f85: 8b92c8000000
       has_192000_clamp_constant_between_calls: False
[PASS] Bug #12 (v1.5.0): FMOD device events (0x2003) swallowed in _MGA (only sets _devicesDirty), single setDriver caller, Settings UI short-circuits on PlayerPrefs
       FMOD_setDriver_callers: ['0x442e6a']
       FMOD_setCallbackRaw_callers: ['0x441c48', '0x443851']
       lGA_callback_mask_0x443848: 41b863200000
       MGA_event_kind1_test_0x43fd97: f604cf01
       MGA_only_sets_devicesDirty_0x43fe75: c6414001
       dropdown_click_short_circuit_0x6c3db3: 84c07474
Summary: 12/12 checks verified against binary.
```

### Method C: Unedited Live Telemetry (Boss Song + Normal Song Playthrough)

Every RVA dynamically resolved via public IL2CPP reflection matches the static disassembly 1-to-1, and live 10-second gameplay stats confirm Layers 1–10 active with zero errors (12,500–14,600/10s Boss `LocalKeyword` flips eliminated, `0/0` in normal songs; 5× 2K video RTs capped to 1080p; 8 leaked native RTs destroyed; leaked audio clock thread reaped):

```text
[19:33:44.969] [OK] Reflected RenderTextureDescriptor layout: size=52, width=+0x0, height=+0x4
[19:33:44.971] [OK] Reflected GameScene audio clock tracker: field=+0x1E8 (thread=+0x18, mre=+0x20, running=+0x28, inner=+0x10/+0x10) -> Layer 6 active
[19:33:45.020] [READY] Installed and activated 35 optimization hooks. Init thread exiting (no init thread remains; async log worker is created only when logging is used).
[19:33:46.712] [INFO] Layer 9: FMOD.System.setDSPBufferSize called (256x3, vanilla preserved)
[19:33:47.416] [INFO] Layer 7A: capped VideoPlayer RenderTexture 2560x1440 -> 1920x1080 (screen=1920x1080, maxH=0)
[19:33:53.059] [OK] Layer 8 active: destroyed 1 leaked native RenderTexture(s) in C2DVideoPlayer.OnDestroy
... (Boss Challenge song) ...
[19:37:37.376] [STATS 10s] skipped: SyncTransforms=1823, Raycast=1823, ScreenToRay=5469, CursorVis=1774, CursorLock=1774 | cached: Display/Screen=16882, Platform=2972 | batched Visual=17625 | coalesced menu=0 | reaped AudioThreads=0 (handles=0) | VideoRTsCapped=0, BlurHQDowngraded=0, LeakedRTsDestroyed=0 | MatKwSkipped=10775/3844, BossVfxRTsScaled=0
[19:38:08.066] [OK] Layer 6 active: cleanly stopped leaked GameScene audio clock thread (inner_disposed=1)
[19:38:17.385] [STATS 10s] skipped: SyncTransforms=399, Raycast=0, ScreenToRay=0, CursorVis=2, CursorLock=2 | cached: Display/Screen=6598, Platform=1002 | batched Visual=0 | coalesced menu=2 | reaped AudioThreads=1 (handles=1) | VideoRTsCapped=0, BlurHQDowngraded=0, LeakedRTsDestroyed=3 | MatKwSkipped=318/53, BossVfxRTsScaled=0
... (Normal song: 0 false positives on Layer 10) ...
[19:39:27.402] [STATS 10s] skipped: SyncTransforms=1806, Raycast=1806, ScreenToRay=5418, CursorVis=1770, CursorLock=1770 | cached: Display/Screen=16140, Platform=2652 | batched Visual=17010 | coalesced menu=0 | reaped AudioThreads=0 (handles=0) | VideoRTsCapped=0, BlurHQDowngraded=0, LeakedRTsDestroyed=0 | MatKwSkipped=0/0, BossVfxRTsScaled=0
```

---

## 4. Proof of 100% Vanilla Gameplay Judgment Preservation

| Path / Component | Patch Behavior | Guarantee |
| --- | --- | --- |
| Gameplay `RingBuffer<InputEvent>` | **100% raw pass-through** | Layer 4 only runs when `CursorLockMode != Locked` |
| `StopwatchTime` & `DeltaVector2Value` | **Untouched** | Delivered bit-for-bit identically to `Gameplay.OnMouseMove` |
| `FlickWindow` & `EvaluateChart()` | **Zero hooks, zero edits** | None of the hooks touch charting, timing, scoring, or save data |
| `Physics` / `Raycast` skips | Restricted to `CursorMode.Locked` | `Gameplay.OnMouseMove` ignores raycast hits; menus keep full raycasting |
| Visual `Transform` / `Material` batching (L5 & L10) | Per-frame dedup + on-demand read sync + pre-render flush | Final rendered frame matches vanilla with zero judgment impact |
| `AudioClockTracker` & `RenderTexture` cleanup (L6 & L8) | **Post-hook** on `OnDestroy()` / `OnDisable()` only | Runs only after teardown; becomes a silent no-op if fixed upstream |
| `FMOD.System.getDriverInfo` >192 kHz clamp (L9) | Active only on `RESULT.OK` and `rate > 192000` | Runs before both clock ratios (`+0xD0`/`+0xD8`) and `setSoftwareFormat` so audio timing stays strictly synchronized |
| WASAPI playback device sync & live switch (L12) | Strictly WASAPI (`6`) only; chains original callback first; main-thread `PlayerPrefs` sync | `FMOD_System_SetDriver` only restarts output endpoint, preserving software mixer & `PREMIX/POSTMIX` clock DSP; ASIO untouched |

---

## 5. Proxy Selection (`hid.dll`) & BepInEx 6 (IL2CPP) Coexistence Forensics

PE import-table and initialization-path analysis across `infalsus.exe`, `UnityPlayer.dll`, `GameAssembly.dll`, `UnityCrashHandler64.exe`, and `global-metadata.dat`:

1. **Why `hid.dll` instead of `winhttp.dll` / `version.dll`**:
   - `global-metadata.dat` header is magic `0xFAB11BAF`, **`version = 39`** (Unity `6000.3.9f1`), requiring **BepInEx 6 Bleeding Edge (IL2CPP x64, build ≥ #755)**, whose Unity Doorstop v4 defaults to `winhttp.dll` (while `version.dll` is commonly occupied by other community mods).
   - `UnityPlayer.dll` statically imports **14 functions from `HID.DLL`** (`HidP_GetData`, `HidP_MaxDataListLength`, `HidD_GetSerialNumberString`, `HidD_GetManufacturerString`, `HidD_GetProductString`, `HidD_FreePreparsedData`, `HidD_GetPreparsedData`, `HidD_GetHidGuid`, `HidP_SetUsages`, `HidP_SetUsageValue`, `HidP_GetButtonCaps`, `HidP_GetValueCaps`, `HidD_GetAttributes`, `HidP_GetCaps`).
   - System `hid.dll` has only **44 standard named exports + 2 Windows 11 API v2 exports (`HidP_GetButtonArray`, `HidP_SetButtonArray`)**, **0 ordinal-only exports**, is excluded from Windows `KnownDLLs`, never collides with BepInEx / Doorstop / ReShade / DXVK / D3DMetal, and is not imported by `UnityCrashHandler64.exe`.
2. **`il2cpp_init` Timing & CoreCLR / Dobby Synchronization**:
   - Disassembly of `UnityPlayer.dll` (`0x18077c580`, `0x180775b2f..0x180775b3d`) confirms the engine resolves and invokes `GameAssembly.dll!il2cpp_init` (`0x1803822c0` → `Runtime::Init` `0x180310ff0..0x180312130`).
   - Both `g_corlib` (`0x1833516a0`) and `s_MainThread` (`0x183351610`) become non-null before `Runtime::Init` returns, while Doorstop intercepts `il2cpp_init` to boot `.NET CoreCLR`, run Cpp2IL / Il2CppInterop generation (which can exceed 60s on first launch for a 56.8 MB DLL + 9.78 MB v39 metadata), and launch `IL2CPPChainloader`.
   - When `doorstop_config.ini` (enabled) or `coreclr.dll` is detected, `InFalsusPerfPatch` automatically extends the startup timeout (`180s` default) and uses a pure Win32 `EnumWindows` check (zero Unity icalls) to wait for `L"UnityWndClass"` (`UnityPlayer.dll` offset `0x1da05a8`) plus `bepinex_post_window_grace_ms` (`1500ms` default) before invoking MinHook — avoiding `SuspendThread` contention with CoreCLR startup and chaining cleanly over any method already patched by HarmonyX/Dobby.
3. **System32 Proxy Forwarding `LdrLoadDll` Self-Recursion Guard (`v1.4.1`)**:
   - Unity calls `HidD_GetHidGuid()` during `<RI> Initializing input.`. Passing a bare filename (`L"hid.dll"`) to `LoadLibraryExW(..., LOAD_LIBRARY_SEARCH_SYSTEM32)` matches the already-loaded local proxy DLL in Windows/Wine's `LdrLoadDll` module list and causes infinite thunk self-recursion.
   - `src/dll_proxy.cpp` therefore always resolves the absolute `System32` path via `GetSystemDirectoryW` and enforces double self-module (`g_self_module`) and self-address (`GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS)`) guards before populating `g_proxy_procs`.

---

## 6. Official Game `v1.5.0` / `v1.5.0b` (Unity `6000.6.12f1` / Metadata `v108`) Audit & New Defects #13–#14

On 2026-12-17 and 2026-12-19, **In Falsus `v1.5.0`** (Steam BuildID `27464125`) and **`v1.5.0b`** (Steam BuildID `27494335`, `GameAssembly.dll` SHA-256 `972e0bb6a121b1719f759bbc19741efe84026e81eeb108efc13c09b67e347b7a`) shipped with a Unity `6000.6.12f1` engine upgrade and a rewritten `LayerCanvas` UI. Re-checking every check against the full disassembly corrects our initial `0 / 12` headline: upstream **substantively fixed Defect #4** (adding consecutive `MousePosition` coalescing in `InputManager.Update`, which also mitigates #2/#5 bursts), while leaving the remaining core defects (**#1, #3, #6, legacy #7, #8–#12**) plus newly verified **Defects #13 (16-pass gameplay VFX blur chain)** and **#14 (`FMOD-UpdateThread` 120 Hz busy-spin pinning 1 CPU core at 100%)** unfixed.

### 6.1 Official `v1.5.0` Binary Fingerprints

| Field | Value |
| --- | --- |
| Title / Version | **In Falsus** `v1.5.0` (`1.5.0 - [26-12-17-Thu-05-31 af118d1456]`) |
| Steam App ID / Depot / BuildID | App `3971950` / Depot `3971951` / BuildID **`27464125`** |
| Depot Manifest ID | `9128128280295772949` |
| Engine / Scripting Backend | Unity **`6000.6.12f1`** (`ab2f669eaf9f`, IL2CPP x86-64 / PE32+) |
| `GameAssembly.dll` Size / SHA-256 | `47,448,576` bytes / `36db4bed0b69d17ca230683d76899a363a70e7675abf4b1c5a61e555d2d38dfc` |
| `UnityPlayer.dll` SHA-256 | `8f0c4fdc8b0937cbd82afd16db90eb4407cc848a673f27fe28f3f344221e257d` (still statically imports all 14 `HID.DLL` functions) |
| `global-metadata.dat` Size / Version / SHA-256 | `12,745,820` bytes / **`version = 108`** / `20931f552edd55fee5d1a03112f887747430f7544952c027f5fb33bc92840f10` |
| `ifapp_fmod_native.dll` & `fmodstudio.dll` | **Unchanged** (byte-identical to Sep 2026 release) |

PE section layout (`ImageBase = 0x180000000`): `.text` (`VA=0x1000`, `Raw=0x400`), `il2cpp` (`VA=0x338000`, `Raw=0x337400`), `.rdata` (`VA=0x22b3000`, `Raw=0x22b2400`) — uniform `file_off = rva - 0xC00`.

### 6.2 Verification Matrix on Official `v1.5.0` / `v1.5.0b`

| # | Defect | `v1.5.0` Status | Verified `v1.5.0` RVAs / Bytes |
| :---: | :--- | :---: | :--- |
| **1** | Inverted `!visible` check + empty-queue replay | **Unfixed** | Mode 0 `0x404ff1`; Mode 2 inverted check `0x4050a7` (`40 84 f6 74 05 83 ff 01 74 16`) → `set_visible` `0x4050b5`, `set_lockState` `0x4050c1`; `isReplayed=1` `0x404f33` |
| **2** | Per-packet `Physics.SyncTransforms` + `ScreenPointToRay` + `RaycastNonAlloc` | **Unfixed** | Sole `SyncTransforms` caller `0x405511`; sole `RaycastNonAlloc` caller `0x405643`; `ScreenPointToRay` `0x405555` + 4 sites in `ProcessEventOnInputReceiver` |
| **3** | Per-packet `Display` / `Screen` / 2× `Application.platform` (+ dead macOS scroll flip) | **Unfixed** | `OnInputSystemEvent` (`0x4024c0`) still queries `systemWidth/Height` (2×), `Screen.width/height` (1×), `get_platform` (2×); dead macOS scroll flip still at `0x402de5..0x402e56` (stores un-negated `xmm7` at `0x402e56: f3 0f 11 7b 1c`) |
| **4** | Uncoalesced 512-slot `RingBuffer<InputEvent>` in menus | **Unfixed** | Capacity `0x405c3a` (`ba 00 02 00 00` = 512); 48-byte stride loop `0x40528a` (`48 8d 0c 40 48 03 c9`) |
| **5** | Per-packet gameplay cursor `Transform` / `Material` writes | **Unfixed** | `SetGhostCursorPos` (`0x598a80`) still `set_localPosition → get_position → set_localPosition`; `UpdateSkyCursorMat` (`0x5959d0`) still 4× `SetTextureOffset`, 4× `SetFloat`, 2× `set_color` |
| **6** | `GameScene::OnDestroy()` leaks `+0x1e8` 1000 Hz audio clock thread | **Unfixed** | `GameScene::OnDestroy` (`0x67b640`) still disposes only `[+0x170..+0x1c0]`, omitting `+0x1e8`; `StopAndDispose` (`0x369d30`) sole caller `0x67da2f` (**reaped live in gameplay log**) |
| **7** | Video players & `JudgementLineMeshEffect` `Release()` RTs without `Object.Destroy()` | **Unfixed** | `C2DVideoPlayer::OnDestroy` (`0x5b4950`), `GenericMeshVideoPlayer::OnDestroy` (`0x5b5b91`), `JudgementLineMeshEffect::OnDisable` (`0x39a982/0x39a9b7/0x39a9ef`): `0` `Object.Destroy` calls (**3 leaked RTs destroyed live**) |
| **8** | 2K VP8 CPU videos + `0` `skipOnDrop` callers + FMOD default `256×3` | **Unfixed (+2 new VP8)** | `VideoPlayer::set_skipOnDrop` still `0` callers; all 11 original 145–170 MB VP8 bundles remain plus 2 new >50 MB VP8 bundles (13 total); FMOD `256×3` at `0x36e9cb`/`0x36e9d6` → `0x36eab0` |
| **9** | All 12 Boss `SpecialScene_*::Update()` thrash `Disable → EnableKeyword` | **Unfixed** | `DisableKeyword` (`0x1e8b810`) = **79**, `EnableKeyword` (`0x1e8bba0`) = **78**; exact same per-Boss counts `[4,3,11,8,11,6,6,3,6,10,7,4]` / `[4,3,11,8,11,6,5,3,6,10,7,4]` |
| **10** | Zero shader warmups + 15 custom RenderGraph passes / 30 game RG textures | **Unfixed** | `WarmupAllShaders` = 0, `ShaderVariantCollection::WarmUp` = 0, `Hub::AddRenderGraph` = 15, game `CreateRenderGraphTexture` = 30 |
| **11** | Unclamped `FMOD.System.getDriverInfo` >192 kHz sample rate | **Unfixed** | `0x36e6a2` `getDriverInfo` → `0x36e6be` `movd xmm6,[rcx+0xc8]` → `0x36e73a` `mov edx,[rdx+0xc8]` → `0x36e740` `setSoftwareFormat`; no `192000` clamp |
| **12** | FMOD device events swallowed + sole `setDriver` + Settings UI `PlayerPrefs` desync | **Unfixed (duplicated in new UI)** | Sole `setDriver` caller `0x36e633`; callback mask `0x2063` @ `0x36eece`; `_DtA` (`0x36bd88`/`0x36be7a`) only sets `_devicesDirty=1`; **both** legacy `_UE::_WDA` (`0x5c9634..0x5c9647`) and newly written `LayerCanvasSettingsAudioPanel::_oJA` (`0x5f2e98..0x5f2eab`) short-circuit on `PlayerPrefs.GetString` |

### 6.3 Objective Notes, Unity `6000.6` ABI Change & Metadata `v108`

- **Two genuine upstream improvements**: `GameScene` now switches `GarbageCollector.GCMode = Manual` during gameplay (reducing managed GC spikes, though unrelated to native thread/RT leaks), and the new `Lowiro.LayerCanvas` UI properly calls `Object.Destroy()` on its own internal `RenderTexture`s (while leaving legacy video players & `JudgementLineMeshEffect` unfixed).
- **Leftover debug shortcut**: `TitleSceneV2` ships with an unguarded `Ctrl + G` shortcut that invokes 4 consecutive `GC.Collect()` calls + `WaitForPendingFinalizers()`.
- **Unity `6000.6.12f1` 8-byte `Scene` handle (fixed in Patch `v1.5.1`)**: Disassembly of `GameObject::get_scene` (`0x1edf2d0`) and `Scene::get_name` (`0x1f2c030`: `mov rcx, qword ptr [rcx]; jmp GetNameInternal`) shows Unity `6000.6` widened `UnityEngine.SceneManagement.Scene` from 4 bytes to 8 bytes. Patch `v1.5.1` dynamically handles both 4-byte (`Unity <= 6000.3`) and 8-byte (`Unity >= 6000.6`) `Scene` structs and excludes `StartUpSceneV2`/`TitleSceneV2` from `skipOnDrop` forcing.
- **IL2CPP Metadata `v108` vs. BepInEx 6**: Older `BepInExPack_IL2CPP 6.0.755` / Cpp2IL builds cannot yet parse metadata `v108`. Because standalone `hid.dll` uses `GameAssembly.dll`'s public runtime `il2cpp_*` C API directly (zero static metadata parser dependency), all 44 hooks activate cleanly on official game `v1.5.0`.

### 6.4 Verbatim `verify_bugs.py` Output on Official `v1.5.0b`

```text
========================================================================
In Falsus (v1.5.0b) — Read-Only Static Disassembly Bug Verification
========================================================================
File size : 47,454,720 bytes
SHA-256   : 972e0bb6a121b1719f759bbc19741efe84026e81eeb108efc13c09b67e347b7a
Match     : YES (v1.5.0b / BuildID 27494335 (Unity 6000.6.12f1, metadata v108))
ImageBase : 0x180000000
------------------------------------------------------------------------
[PASS] Bug #1 .. #3, #5 .. #12 (UNFIXED in v1.5.0b; #2/#5 burst mitigated by #4)
[PASS] Bug #4 (FIXED BY OFFICIAL v1.5.0+: consecutive MousePosition coalescing @ 0x405345..0x40545b)
[PASS] Bug #13 (BackgroundDiamond 1+7 & JudgementLineMeshEffect 1+7 = 16 RenderGraph passes + 8 transient RTs/frame)
[PASS] Bug #14 (FMOD-UpdateThread _dtA 120 Hz busy-spin @ 0x36f4d0 with 0 Thread.Sleep calls, pinning 1 CPU core at 100%)
Summary: 14/14 checks verified against binary.
========================================================================
```
