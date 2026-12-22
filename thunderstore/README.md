# In Falsus Performance Patch

Fixes major official performance & stability bugs in **In Falsus** (Unity `6000.3` / `6000.6` IL2CPP — verified **`0 / 12` fixed** in official game `v1.5.0`) while strictly preserving **100% vanilla gameplay judgment**:

> **Game `v1.5.0` (Unity `6000.6.12f1` / Metadata `v108`) Note**: Official `v1.5.0` bumped `global-metadata.dat` to `v108`. Older `BepInExPack_IL2CPP` / Cpp2IL builds may fail to boot until updated for `v108`. If BepInEx fails to start on game `v1.5.0`, download the standalone `hid.dll` build from GitHub Releases (uses native `il2cpp_*` runtime APIs directly and works on `v1.5.0` out of the box).

1. **High-polling-rate mouse & BongoCat overlay FPS drops (Layers 1–5)** — stops per-packet full-scene `Physics.SyncTransforms` + 3× `ScreenPointToRay` + `RaycastNonAlloc`, deduplicates `Cursor.set_visible` / `set_lockState` globally with focus-transition safety, caches `Display.main` / `Display` / `Screen` / `Application.platform` queries, coalesces redundant menu mouse moves, and batches per-packet gameplay cursor `Transform` / `Material` / `Component.transform` calls.
2. **Multi-hour FPS degradation / OOM & CrossOver latency drift (Layers 6 & 8)** — fixes `GameScene::OnDestroy()` leaking 1000 Hz audio clock threads & FMOD handles per song/retry, and destroys leaked native `RenderTexture` objects that `C2DVideoPlayer.OnDestroy()`, `GenericMeshVideoPlayer.OnDestroy()`, and `JudgementLineMeshEffect.OnDisable()` only `Release()`d.
3. **Boss Challenge CG videos (Layer 7) & Boss VFX shaders/RenderGraph (Layers 10–11)** — enables `VideoPlayer.skipOnDrop = true` for identified gameplay/Boss videos (preserving vanilla `skipOnDrop` on startup & title screens) and caps oversized 2K VP8 video `RenderTexture`s (never skips videos), eliminates per-frame `Material.DisableKeyword → EnableKeyword` thrashing across all 12 Boss `SpecialScene_*` controllers (up to 22 redundant native calls/frame → 0, lossless), and provides optional default-off `VideoRtMaxHeight`, `ReducePostProcessBlur`, `BossVfxRtScalePercent`, and `JudgementVfxRtScalePercent` tuning for integrated GPUs & CrossOver.
4. **FMOD >192 kHz ASIO compatibility & Wine/CrossOver DSP diagnostics (Layer 9)** — caps reported `getDriverInfo` sample rates above `192000 Hz` to `192000 Hz` so high-rate ASIO DACs (e.g. 384 kHz) initialize cleanly without `ERR_INVALID_PARAM`, plus optional default-off DSP buffer tuning and `INFALSUS_PERFPATCH_FMOD_TRACE=1` diagnostics.
5. **Windows WASAPI audio device sync & optional auto-follow (Layer 12)** — fixes the official FMOD wrapper swallowing `DEVICELISTCHANGED`/`DEVICELOST`/`DEVICEREINITIALIZE` events and Settings UI trusting stale `PlayerPrefs` (eliminates "Settings shows Headphones while audio plays on Speakers until switching away and back"), auto-recovers reconnected WASAPI devices (**Layer 12A**, default ON), and provides an opt-in **Layer 12B** (`FmodAutoFollowDefaultDevice`, default OFF) to follow Windows' default playback device live (never touches ASIO or NOSOUND).

---

## 中文简介

根治《In Falsus》多项核心性能与稳定性缺陷（**100% 保持原版音游判定与成绩合法性，绝不跳过视频**）：

1. **高回报率鼠标 / BongoCat 叠加窗体掉帧（Layer 1–5）**：跳过打歌时无用的全场景 PhysX 同步与射线检测、全局去重 `Cursor.set_visible/lockState`（含焦点切换防脱同步）、缓存 `Display.main` / 分辨率 / 平台查询、仅在菜单合并鼠标移动、并在打歌期间帧内批处理光标 `Transform` / `Material` / `Component.transform`。
2. **长时游玩内存暴涨与 Mac CrossOver 逐局延迟漂移（Layer 6 & 8）**：补全 `GameScene::OnDestroy()` 遗漏的 1000 Hz 音频时钟线程与 FMOD 句柄释放，并回收 `C2DVideoPlayer` / `GenericMeshVideoPlayer` / `JudgementLineMeshEffect` 只 `Release()` 未 `Object.Destroy()` 的原生 `RenderTexture` 泄漏。
3. **魔王曲 2K VP8 过场 CG（Layer 7）与局内魔王曲特效（Layer 10–11）**：为已识别的游玩/魔王曲视频启用 `VideoPlayer.skipOnDrop = true`（启动页与标题背景保留原版设置）并将 2K 视频 `RenderTexture` 无损封顶至屏幕分辨率（绝不跳过视频）；**Layer 10** 无损消除全部 12 首魔王曲 `SpecialScene_*` 每帧最多 22 次的 `Material.DisableKeyword → EnableKeyword` 材质关键字颠簸；另提供默认关闭的 `VideoRtMaxHeight`、降采样模糊及 **Layer 11** 后处理分辨率缩放供低配/CrossOver 按需开启。
4. **FMOD >192 kHz ASIO 高采样率兼容与音频缓冲诊断（Layer 9）**：当 ASIO 设备回报采样率高于 `192000 Hz`（如 384 kHz）时自动限幅为 `192000 Hz`，避免 `ERR_INVALID_PARAM` 导致音频初始化失败或卡死；同时支持可选（默认关闭）DSP 缓冲覆盖与 `INFALSUS_PERFPATCH_FMOD_TRACE=1` 追踪。
5. **Windows 音频设备切换状态同步与自动跟随（Layer 12）**：修复官方 FMOD 封装层吃掉 `DEVICELISTCHANGED`/`DEVICELOST`/`DEVICEREINITIALIZE` 事件及设置页只信 `PlayerPrefs` 导致“显示耳机实际响扬声器，必须先切扬声器再切耳机”的 Bug，并在耳机断连重连后自动恢复（**Layer 12A 默认开**）；另提供可选 **Layer 12B**（`FmodAutoFollowDefaultDevice`，默认关）在 WASAPI 模式下实时跟随 Windows 默认播放设备（ASIO 绝不干扰）。

---

## Pure Native C++ Performance Core

Unlike managed HarmonyX hooks on 8000 Hz input callbacks, this package uses a **~8 KB thin BepInEx 6 loader** (`InFalsusPerfPatch.BepInEx.dll`) to load our **pure native C++ / MinHook core** (`InFalsusPerfPatch.dll`):

- **Zero CoreCLR marshaling or GC overhead** on the 8000 Hz mouse hot path.
- **Zero background threads** once hooks finish initializing.
- **100% vanilla gameplay judgment**: gameplay `MousePosition` packets (`CursorMode.Locked`) are never coalesced, dropped, or altered; Layer 6 runs strictly after scene teardown.
- **Live Config Editor support**: toggle all optimization layers, optional video/audio tuning, master switch, or the hitch profiler live in Gale / r2modman Config Editor or in-game ConfigurationManager.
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
| `VideoAndVfx` | `OptimizeVideoPlayer` | `true` | Layer 7A: enable `skipOnDrop=true` for identified non-startup/title videos & enable video RT cap |
| `VideoAndVfx` | `VideoRtCapToScreen` | `true` | Layer 7A (lossless): cap 2560×1440 video RenderTextures to screen resolution |
| `VideoAndVfx` | `VideoRtMaxHeight` | `0` | Layer 7B (optional): lower video RT height cap (`0` = off, e.g. `720` or `540`) |
| `VideoAndVfx` | `ReducePostProcessBlur` | `false` | Layer 7B (optional): force downsampled blur path instead of full-res HQ blur |
| `VideoAndVfx` | `FixBossVfxKeywordThrash` | `true` | Layer 10 (lossless): eliminate per-frame Boss `SpecialScene_*` `Material` `LocalKeyword` `OFF→ON` thrashing |
| `VideoAndVfx` | `BossVfxRtScalePercent` | `100` | Layer 11 (optional): scale `_SpecialScene_*_TempRT` & HQ Blur RTs (`100` = vanilla; e.g. `75` or `50`) |
| `VideoAndVfx` | `JudgementVfxRtScalePercent` | `100` | Layer 11 (optional): scale `_JudgementLine_*` & `_BackgroundDiamond_*` blur RTs (`100` = vanilla) |
| `Memory` | `FixRenderTextureLeak` | `true` | Layer 8 (lossless): `Object.Destroy()` leaked RenderTextures on teardown |
| `Audio` | `FmodDspBufferLength` | `0` | Layer 9 (optional): override FMOD DSP buffer length (`0` = vanilla `256`) |
| `Audio` | `FmodDspNumBuffers` | `0` | Layer 9 (optional): override FMOD DSP buffer count (`0` = vanilla `3`) |
| `Audio` | `FixFmodAudioDeviceSync` | `true` | Layer 12A (lossless): sync Settings UI with real FMOD WASAPI output & recover reconnected devices |
| `Audio` | `FmodAutoFollowDefaultDevice` | `false` | Layer 12B (optional): auto-follow Windows' default WASAPI playback device live (ASIO untouched) |
| `BepInEx` | `InitTimeoutSec` | `180` | Startup wait timeout (covers first-run Cpp2IL / Il2CppInterop generation) |
| `BepInEx` | `PostWindowGraceMs` | `1500` | Extra grace after `UnityWndClass` appears so sibling HarmonyX plugins load first |
| `Diagnostics` | `LogEnabled` | `true` | Route startup/error logs to `BepInEx/LogOutput.log` |
| `Diagnostics` | `NoisyLogging` | `false` | Opt in to high-frequency HITCH/FOCUS/LOCK & periodic STATS logs (written via bounded async queue) |
| `Diagnostics` | `LogStatsIntervalSec` | `10` | Periodic stats interval in seconds (`0` = startup logs only) |
| `Diagnostics` | `LogHitchMs` | `0` | Optional frame-hitch profiler threshold in ms (`0` = off; requires `NoisyLogging`) |
| `Diagnostics` | `ExcludeLoggingFromTiming` | `false` | Experimental timing-accounting switch for the frame profiler |
| `Diagnostics` | `WriteStandaloneLogFile` | `false` | Also write a separate `infalsus_perf_fix.log` inside the BepInEx profile |

---

## Source Code & Independent Verification

- **GitHub Repository & Standalone (`hid.dll`) Release**: https://github.com/Nanagokyuu/InFalsusPerfPatch
- **Full Disassembly Forensics & Read-Only Verifier (`verify_bugs.py`)**: see `docs/TECHNICAL_ANALYSIS.md` / `docs/TECHNICAL_ANALYSIS.en.md` on GitHub.
- Licensed under the **MIT License** (uses MinHook under BSD-2-Clause).
