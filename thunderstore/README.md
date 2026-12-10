# In Falsus Performance Patch

Fixes two major official performance bugs in **In Falsus** (Unity `6000.3.9f1` / IL2CPP) while strictly preserving **100% vanilla gameplay judgment**:

1. **High-polling-rate mouse FPS drops (Layers 1–5)** — stops per-packet full-scene `Physics.SyncTransforms` + 3× `ScreenPointToRay` + `RaycastNonAlloc`, fixes the inverted `Cursor.visible` boolean bug spamming OS cursor APIs every frame, caches `Display`/`Screen`/`Application.platform` queries (including the dead macOS scroll-flip check), coalesces redundant menu mouse moves, and batches per-packet cursor `Transform`/`Material` visual writes.
2. **Multi-hour FPS degradation / zombie thread leak (Layer 6)** — fixes `GameScene::OnDestroy()` forgetting to stop its 1000 Hz audio clock background thread and dispose its FMOD handle (~1 permanently leaked spinning thread per song play/retry).

---

## 中文简介

根治《In Falsus》两大核心性能缺陷（**100% 保持原版音游判定与成绩合法性**）：

1. **一动鼠标帧率暴跌（Layer 1–5）**：跳过打歌时无用的全场景 PhysX 物理同步与射线检测、修复 `InputManager.Update()` 反转布尔 Bug 导致的每帧光标 API 轰炸、缓存高频分辨率/平台查询、仅在菜单合并鼠标移动事件、并在打歌期间帧内去重批处理光标 `Transform` 与 `Material` 视觉写入。
2. **长时间打歌越玩越卡（Layer 6）**：补全 `GameScene::OnDestroy()` 遗漏的 1000 Hz 音频时钟线程停止与 FMOD 句柄释放，根治每局/每次 Retry 永久泄漏 1 条空转线程的问题。

---

## Pure Native C++ Performance Core

Unlike managed HarmonyX hooks on 8000 Hz input callbacks, this package uses a **~8 KB thin BepInEx 6 loader** (`InFalsusPerfPatch.BepInEx.dll`) to load our **pure native C++ / MinHook core** (`InFalsusPerfPatch.dll`):

- **Zero CoreCLR marshaling or GC overhead** on the 8000 Hz mouse hot path.
- **Zero background threads** once hooks finish initializing.
- **100% vanilla gameplay judgment**: gameplay `MousePosition` packets (`CursorMode.Locked`) are never coalesced, dropped, or altered; Layer 6 runs strictly after scene teardown.
- **Live Config Editor support**: toggle all 6 layers, master switch, or the hitch profiler live in Gale / r2modman Config Editor or in-game ConfigurationManager.
- **Safe coexistence**: shares a process-level singleton guard with the standalone `hid.dll` release (if both are accidentally installed, only one activates cleanly).

---

## Configuration

Settings live in `BepInEx/config/com.nanagokyuu.infalsusperfpatch.cfg` (editable directly in Gale / r2modman Config Editor):

| Section | Key | Default | Description |
| :--- | :--- | :---: | :--- |
| `General` | `Enabled` | `true` | Master switch (`false` = bypass all fixes for A/B testing) |
| `General` | `FixPhysicsRaycast` | `true` | Layer 1: skip gameplay PhysX sync/raycasts; cap menu sync to 1/frame |
| `General` | `FixCursorSpam` | `true` | Layer 2: fix inverted `Cursor.visible` boolean bug |
| `General` | `CacheDisplayMetrics` | `true` | Layer 3: cache `Display` / `Screen` / `Application.platform` |
| `General` | `DisplayCacheRefreshMs` | `500` | Display cache refresh interval in ms (immediate on resize) |
| `General` | `CoalesceMenuMouse` | `true` | Layer 4: coalesce consecutive menu mouse moves (gameplay untouched) |
| `General` | `BatchGameplayVisuals` | `true` | Layer 5: batch/deduplicate gameplay cursor `Transform` & `Material` writes |
| `General` | `FixAudioThreadLeak` | `true` | Layer 6: stop leaked 1000 Hz audio clock thread on `GameScene.OnDestroy` |
| `BepInEx` | `InitTimeoutSec` | `180` | Startup wait timeout (covers first-run Cpp2IL / Il2CppInterop generation) |
| `BepInEx` | `PostWindowGraceMs` | `1500` | Extra grace after `UnityWndClass` appears so sibling HarmonyX plugins load first |
| `Diagnostics` | `LogEnabled` | `true` | Route startup & periodic stats logs to `BepInEx/LogOutput.log` |
| `Diagnostics` | `LogStatsIntervalSec` | `10` | Periodic stats interval in seconds (`0` = startup logs only) |
| `Diagnostics` | `LogHitchMs` | `0` | Optional frame-hitch profiler threshold in ms (`0` = off) |
| `Diagnostics` | `WriteStandaloneLogFile` | `false` | Also write a separate `infalsus_perf_fix.log` inside the BepInEx profile |

---

## Source Code & Independent Verification

- **GitHub Repository & Standalone (`hid.dll`) Release**: https://github.com/Nanagokyuu/InFalsusPerfPatch
- **Full Disassembly Forensics & Read-Only Verifier (`verify_bugs.py`)**: see `docs/TECHNICAL_ANALYSIS.md` / `docs/TECHNICAL_ANALYSIS.en.md` on GitHub.
- Licensed under the **MIT License** (uses MinHook under BSD-2-Clause).
