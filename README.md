# In Falsus Performance Patch (`hid.dll`)

[![Build & Verify](https://github.com/Nanagokyuu/InFalsusPerfPatch/actions/workflows/ci.yml/badge.svg)](https://github.com/Nanagokyuu/InFalsusPerfPatch/actions/workflows/ci.yml)

**语言 / Language**: 简体中文 | [English](README.en.md) | [技术实证与反汇编报告](docs/TECHNICAL_ANALYSIS.md) | [人话吐槽科普版](docs/PLAIN_EXPLAINER.md)

> 根治《In Falsus》（Unity 6000 / IL2CPP）多项核心性能与稳定性缺陷的轻量级运行时补丁（v1.3.0）：  
> 1. **高回报率鼠标 / BongoCat 叠加窗体掉帧**（Layer 1–5：PhysX / 光标 / 分辨率 / 视觉写入批处理）  
> 2. **长时间打歌越玩越卡 / OOM 与 CrossOver 逐局延迟漂移**（Layer 6 & 8：1000 Hz 音频时钟僵尸线程泄漏 + 原生 `RenderTexture` 泄漏）  
> 3. **魔王曲 2K (2560×1440) VP8 过场 CG 与特效卡顿**（Layer 7：启动及标题场景保留原版 `skipOnDrop`，其他已识别场景继续启用滞后丢帧；可按屏幕分辨率封顶视频 `RenderTexture`；可选更低分辨率与降采样模糊）
> 4. **FMOD 高采样率兼容、缓冲诊断与可选调节**（Layer 9：将游戏获得的设备采样率限制在 FMOD 192 kHz 上限内；DSP 缓冲调节仍为可选项）
>
> 支持 **Windows**、**Linux / Steam Deck (Proton)**、**macOS (CrossOver / Whisky / Wine)** —— 装上即生效，零修改游戏原文件，**100% 保持原版音游判定与成绩合法性**，**原生兼容 BepInEx 6 (IL2CPP) 与其他 Mod 共存**，免疫后续版本混淆更新。

---

## 症状自检

如果你在游玩《In Falsus》时遇到以下任意一种情况，本补丁正是为此而生：

- **鼠标移动掉帧 / BongoCat 键鼠可视化掉帧**：不动鼠标满帧丝滑，只要移动鼠标（尤其是 **1000–8000 Hz 高回报率鼠标**，或叠加 BongoCat 透明置顶窗体破坏 DirectFlip 时）幅度越大掉帧越严重甚至卡成 PPT；
- **魔王曲挑战过场 CG / 特效掉帧**：11 首魔王曲的过场动画均为 `145–170 MB` 的 **2560×1440 纯 CPU 软解 VP8** 视频（`libvpx` 无 GPU 硬解），在中低端 CPU、核显或 macOS CrossOver 上掉帧明显；
- **长时间连打越玩越卡 / 10–20 小时内存爆掉（OOM）**：每局/每次重开泄漏 1 条 1000 Hz 空转线程 + ~10 MB 内存，同时判定线与视频播放器 `RenderTexture` 仅 `Release()` 未 `Object.Destroy()`；
- **ASIO 高采样率下 FMOD 初始化失败**：当游戏把设备报告的采样率（例如 384 kHz）用作 FMOD 软件混音采样率，且超过 192 kHz 的上限时，可能在启动或切换输出设备时遇到 `ERR_INVALID_PARAM`。补丁只限制传回游戏的采样率，不直接控制硬件采样率。
- **macOS (CrossOver / Wine) 音乐不卡但画面越来越卡、音画错位不断增大**：`ifapp_fmod_native.dll` 使用独立硬件时钟外推，原版僵尸线程与内存换页导致每打一首歌呈现延迟线性累加（+80~90 ms/局）直到必须重启。

---

## 技术复盘：`GameAssembly.dll` 十大性能与资源缺陷实证

> 完整二进制指纹（Steam BuildID `26151514` / SHA-256）、逐行原始 x86-64 反汇编、全文件 Xref 交叉引用统计与官方修复建议详见 [docs/TECHNICAL_ANALYSIS.md](docs/TECHNICAL_ANALYSIS.md)；如果想看面向普通玩家的通俗解释，请看 [docs/PLAIN_EXPLAINER.md](docs/PLAIN_EXPLAINER.md)。

通过对 `GameAssembly.dll`（`v1.0.7b`，Unity `6000.3.9f1` / IL2CPP，SHA-256 `0314adae...`）中 `Game.Input.dll`、`Game.dll`、`Game.Audio.dll` 与 `Game.Common.Rendering.dll` 的静态反汇编与运行时遥测分析，以下十大二进制缺陷直接构成了游戏的主要 CPU、显存/内存与帧率瓶颈（另附 CrossOver/FMOD 音画同步与 BongoCat 置顶悬浮窗联动分析见技术报告）：

### 缺陷一：反转布尔条件 —— 打歌时每一帧重复调用系统光标 API
位于 `ifapp.Game.Input.InputManager.Update()` 末尾（`RVA 0x4d8f50 .. 0x4d9019`）。对照正常逻辑 `CursorMode == 0` 与打歌态 `CursorMode == 2` 的原始汇编可见明显的复制粘贴反转：
```asm
; CursorMode == 0 (菜单态，逻辑正确): if (!visible || lockState != None) -> 设为 visible=true
1804d8f7a: 84 db 74 04          test bl, bl ; je 0x1804d8f82

; CursorMode == 2 (打歌态，反转 Bug): if (!visible || lockState != Locked) -> 设为 visible=false !
1804d9000: 84 db 74 05          test bl, bl ; je 0x1804d9009   ; 应为 jne (75 05)!
1804d9004: 83 fa 01 74 8b       cmp edx, 1  ; je skip          ; 打歌时 visible==false -> 100% 每帧落入 setter!
1804d900d: e8 2e 23 d1 01       call Cursor::set_visible(false)
1804d9019: e9 71 ff ff ff       jmp  Cursor::set_lockState(Locked)
```
同时，队列为空时 `InputManager.Update()` 开头（`RVA 0x4d8a50 .. 0x4d8ae9`）会自动回放 `lastMouseMoveEvent`（`IsReplayed = true`），导致即便鼠标完全静止，打歌期间每一帧都会触发系统光标重设与至少一次无用的 PhysX 同步/射线检测。

### 缺陷二：每个原始鼠标包执行全场景 `Physics.SyncTransforms` + 3 次 `ScreenPointToRay` + `RaycastNonAlloc`
位于 `InputManager.Update()` 消费循环（`RVA 0x4d8b90 .. 0x4d8da2`）与 `ProcessEventOnInputReceiver`（`RVA 0x4d72e0 .. 0x4d7980`）：
- 全文件 Xref 扫描确认 `0x4d8cab` 与 `0x4d8d9d` 是整个 56 MB `GameAssembly.dll` 中 `Physics.SyncTransforms` 和 `Physics.RaycastNonAlloc` 的**唯一调用点**。
- 每个原始 `MousePosition` 数据包都会执行 `Physics.SyncTransforms()` + **3 次** `Camera.ScreenPointToRay()` + `Physics.RaycastNonAlloc()`——即便正在打歌锁光标（`CursorMode.Locked`）、屏幕没有 3D UI 按钮、且 `Gameplay.OnMouseMove` 完全不读取射线结果。
- 8000 Hz 鼠标在 60 FPS 下单帧积压 ~133 个包 → 单帧串行跑 **133 次全场景 PhysX 同步 + 399 次射线构造 + 133 次物理射线检测**，迅速引发帧率下降循环。

### 缺陷三：高频输入回调内重复查询显示器分辨率与运行平台（含死代码 macOS 滚轮反转）
位于 `InputManager.OnInputSystemEvent()`（`RVA 0x4d65c0 .. 0x4d72d5`）：函数内包含 12 处跨托管/原生边界查询（`Display.main` ×4、`systemWidth/Height` ×4、`Screen.width/height` ×2、以及进程生命周期恒定不变的 `Application.platform` ×2），8000 Hz 下可达 **48,000+ 次/秒**。
- 反汇编 `0x4d6e4e..0x4d6ecc` 进一步证实，这两次 `Application.platform` 查询意在检测 `OSXEditor (0)` / `OSXPlayer (1)` 以反转 macOS 滚轮方向，但未先判 `scroll.y != 0` 且未用编译期宏（本作仅发 Windows 版，所有玩家命中率恒为 `0%`、每次必走完两次查询）；更讽刺的是，即便在开发者自己的 macOS 编辑器命中 `true` 并取负存入 `xmm9`，最终入队写回的仍是未取负的原版 `xmm6`（`scroll.y`），整段逻辑为 100% 空气死代码。

### 缺陷四：菜单界面环形队列不做鼠标移动合包
菜单内每帧堆积的所有原始 `MousePosition`（`RingBuffer<InputEvent>(512)`，单元素 48 字节）逐条派发给 `UIManager`，反复重算 UI 悬停状态。

### 缺陷五：打歌时每个原始鼠标包同步刷写光标 `Transform` 与 `Material` 属性
位于 `Gameplay.OnMouseMove`（`RVA 0x5f6180`）→ `SetGhostCursorPos`（`0x676b50`）与 `UpdateSkyCursorMat`（`0x6740d0`，含 4× `SetTextureOffset(int, Vector2)`、4× `SetFloat(int, float)`、2× `set_color`）：Unity 每帧仅渲染一次画面，但高回报率鼠标同一帧内的前序包全都会同步刷写视觉属性并旋即被末尾包覆盖。

### 缺陷六：`GameScene::OnDestroy()` 遗漏释放 1000 Hz 音频时钟线程与 FMOD 句柄
位于 `Game.dll::ifapp.Game.Scenes.GameScene::OnDestroy()`（`RVA 0x704540 .. 0x7047f1`）与 `Game.Audio.dll::_J._Dg`（`RVA 0x43d590 .. 0x43e033`）：
- 每局歌曲启动时创建一条未命名后台线程，循环执行 `while (this.isRunning)` + `ManualResetEventSlim.Wait(TimeSpan.FromMilliseconds(1.0))`（`RVA 0x2609110` 处 `.rdata` 常量实测为 `double 1.0`）。
- 开发者已实现完整的停止/释放方法 `0x43d590`（`isRunning=false` → `mre.Set()` → `thread.Join()` → 释放 FMOD 句柄），但全文件 Xref 扫描证实其仅在场景内替换对象时被调用 1 次（`0x70960f`）；**`GameScene::OnDestroy()` 清理了其他 7 个音频字段（`+0x170`..`+0x1c0`），唯独遗漏了 `+0x1e8`**。
- 因运行中线程的 `ThreadStart` 委托强引用了 `this`，GC 永远无法回收该对象及底层 FMOD 句柄。连续游玩 2 小时 47 分钟（~140 次开局/重开）后，进程内永久残留 **~140 条僵尸空转线程**，在 14 核 M4 Pro 上实测系统 Load Average 升至 **`112.92`**、内核态 CPU **`38%`**、整机空闲仅 **`0.54%`**，内存由 2.4 GB 增至 3.8 GB。

### 缺陷七（v1.3.0 新增）：`C2DVideoPlayer` / `GenericMeshVideoPlayer` / `JudgementLineMeshEffect` 原生 `RenderTexture` 泄漏
位于 `C2DVideoPlayer::OnDestroy`（`0x6ac40a`）、`GenericMeshVideoPlayer::OnDestroy`（`0x6ad72b`）及 `JudgementLineMeshEffect::OnDisable`（`0x475902` / `0x475937` / `0x47596f`）：三者均仅调用 `RenderTexture.Release()` 并置空引用，**从未调用 `UnityEngine.Object.Destroy(rt)`**，而全游戏 `Resources.UnloadUnusedAssets()` 调用数为 `0`（被 IL2CPP 裁剪），导致原生 `RenderTexture` 对象在长时游玩中持续累积。

### 缺陷八（v1.3.0 新增，魔王曲 CG 视频卡）：魔王曲 2K（2560×1440）VP8 纯 CPU 软解视频与固定原生分辨率 `RenderTexture`
11 个魔王曲过场 Bundle（`145.6–169.9 MB`/个，总计 `1.72 GB`）均为 `2560×1440 V_VP8`，Unity Windows/Wine 走 `libvpx` 纯 CPU 软解（无 GPU 硬件加速），且无视 1080p/720p 显示器固定分配 2560×1440 `RenderTexture`、全程未保护 `VideoPlayer.skipOnDrop = true`。

### 缺陷九（v1.4.0 新增，魔王曲局内特效卡）：全部 12 首魔王曲每帧对同一材质先 `DisableKeyword` 再 `EnableKeyword`
全部 12 套魔王曲演出控制器 `SpecialScene_*::Update()`（`0x5fe40c..0x67b6e6`）每帧无条件调用 `Material.DisableKeyword(in LocalKeyword)` **3–11 次**（全二进制共 **79 处**），5 条指令后只要权重 `> 0` 又立刻调用 `EnableKeyword`（共 **78 处**）——即使特效稳态不变，单帧最高仍执行 **22 次** `ON → OFF → ON` 关键字翻转，反复击穿 Unity 原生 `Material` 关键字缓存与 PSO 查找。

### 缺陷十（v1.4.0 新增，魔王曲局内特效卡）：全游戏 0 次 Shader 预热 + 多套全分辨率 URP RenderGraph 后处理叠加
全二进制 `Shader.WarmupAllShaders()` 与 `ShaderVariantCollection.WarmUp()` 调用数均为 **`0`**（首次命中新 3–11 关键字组合时触发渲染线程同步编译卡顿）；同时高潮段通过 `Hub::AddRenderGraph`（15 处注册点）与 `UniversalRenderer.CreateRenderGraphTexture`（30 处）叠加全分辨率 `_SpecialScene_*_TempRT` 双全屏 Blit、`BlurRenderPass`（6 RT）、`JudgementLineMeshEffect`（8 Pass / 4 RT）与 `BackgroundDiamond`（5 Pass / 4 RT）。完整反汇编与等价代码见 [docs/TECHNICAL_ANALYSIS.md](docs/TECHNICAL_ANALYSIS.md)。

---

## 零信任独立验证（无需安装本补丁）

任何玩家或开发者都可以不运行本项目的任何二进制文件，直接验证上述全部结论：

1. **60 秒原版复现线程泄漏（仅需任务管理器）**：
   - 在 **100% 原版未打补丁**状态下启动游戏，打开 Windows 任务管理器（详细信息 → 添加「线程数」列）或 macOS 活动监视器（显示 → 栏 → 线程），观察 `infalsus.exe`。
   - 进入任意曲目，连续点击 **重开（Retry）10 次** → 线程数将精确且永久地 **`+10`**，即使退回主菜单静置数分钟也不会回落。
2. **2 秒只读机器码核验（纯 Python 3 标准库，绝不修改游戏文件）**：
   ```bash
   python3 scripts/verify_bugs.py "/path/to/In Falsus/GameAssembly.dll"
   ```
   将自动校验 SHA-256、PE 节区、`0x4d9000` 反转指令字节（`84 db 74 05`）、全局 `0xE8` 交叉引用、`GameScene::OnDestroy()` 缺失 `+0x1e8`、`RenderTexture` 销毁遗漏、未封顶视频 RT / FMOD `256×3` 配置、12 首魔王曲材质关键字颠簸（79/78 处）与 0 次 Shader 预热，在 `v1.0.7b` 上输出 `Summary: 10/10 checks verified against binary.`。
3. **真实 `v1.0.1` 实机遥测（10 秒打歌窗口 + 退局回收）**：
   ```text
   [STATS 10s] skipped: SyncTransforms=1812, Raycast=1812, ScreenToRay=5436, CursorVis=1787, CursorLock=1787 | cached: Display/Screen=13450, Platform=2578 | batched Visual=14792 | coalesced menu=0 | reaped AudioThreads=0 (handles=0)
   [OK] Layer 6 active: cleanly stopped leaked GameScene audio clock thread (inner_disposed=1)
   ```
   *(实测 `ScreenToRay / SyncTransforms = 5436 / 1812 = 3.000`，完整日志与更多证据见 [docs/TECHNICAL_ANALYSIS.md](docs/TECHNICAL_ANALYSIS.md#三零信任独立验证方法无需安装本补丁))。*

---

## 十一层修复架构（默认最多 38 个 Hook）

```mermaid
flowchart LR
    OS["OS / Wine 原始鼠标流<br/>(125 ~ 8000 Hz)"] --> OnEv["OnInputSystemEvent<br/>[Layer 3] 缓存 Display.main / Screen / Platform"]
    OnEv --> RB["inputEventRingBuffer"]
    RB --> Coalesce["InputSystem.Update 后置 Hook<br/>[Layer 4] 仅菜单合并 MousePosition<br/>打歌模式 100% 原始流直通"]
    Coalesce --> Loop["InputManager.Update 消费循环"]
    Loop -->|"打歌 (CursorMode.Locked)"| SkipPhys["[Layer 1] 跳过 SyncTransforms / Raycast / ScreenPointToRay<br/>[Layer 5] 缓存 Component.transform + 批处理 Transform & Material 写入<br/>100% 原始包 / StopwatchTime / Flick 反向全部直通判定"]
    Loop -->|"菜单 / 暂停"| MenuPhys["[Layer 1] 每帧至多 1 次 SyncTransforms<br/>+ 精准 UI 悬停射线检测"]
    SkipPhys --> Flush["Update 结束前统一 Flush 最终视觉属性<br/>[Layer 2] 进程级焦点感知 Cursor.set_* 去重（兼容 BongoCat 等置顶悬浮窗）"]
    MenuPhys --> Flush
    Scene["GameScene::OnDestroy()<br/>(歌曲结束 / 重开 / 退出)"] --> Reap["[Layer 6] 补齐遗漏的音频时钟线程停止与 FMOD 句柄释放<br/>(isRunning=false -> mre.Set -> Join(500ms) -> Dispose)"]
    Video["VideoPlayer / Boss CG<br/>& RenderTexture 生命周期"] --> VidFix["[Layer 7] 启动及标题场景保留原值，其他已识别场景启用 skipOnDrop + 可按屏幕分辨率等比封顶视频 RT<br/>[Layer 8] 补全 C2DVideoPlayer / GenericMeshVideoPlayer / JudgementLineMeshEffect 的 Object.Destroy(rt)<br/>[Layer 9] FMOD 高采样率兼容（游戏采样率上限 192 kHz）+ 可选 DSP 缓冲覆盖"]
    BossVfx["GameScene::Update() /<br/>12 套魔王曲 SpecialScene_* 特效"] --> VfxFix["[Layer 10] 无损材质 LocalKeyword 事务差量去重（每帧最多 22 次 OFF->ON 颠簸 -> 0）<br/>[Layer 11] 可选白名单缩放 _SpecialScene_*_TempRT / 判定线模糊 RenderGraph 纹理"]
```

### 为什么 100% 不影响原版判定与成绩合法性？
- **打歌输入流绝对零篡改**：永不合并、丢弃或改写打歌期间（`CursorMode.Locked`）的任何原始 `MousePosition` 数据包，每一个包的 `StopwatchTime`、`DeltaVector2Value`、方向反转触发的 `FlickWindow.Clear()`与逐包 `EvaluateChart()` 均不由输入优化改写。
- **不跳过整段视频**：Layer 7 允许已识别的其他场景在播放滞后时丢帧（`skipOnDrop=true`）；启动、标题场景及标题背景片段 `Main-Title-Bg-V3-Loop` 保留原值；识别不到场景或片段时也不改写。视频 `RenderTexture` 限幅仍由原有配置独立控制。
- **Layer 6 & Layer 8 仅在销毁旧对象/场景时运行**：严格后置执行，**绝不触碰活跃音频线程或正在渲染的 `RenderTexture`**；且具备前向兼容性，若未来官方修复了泄漏会自动无操作。
- **Layer 10 严格保证 0 画面差异**：延迟的 `DisableKeyword` 在 `GameScene::Update()` 退出前 100% 落盘（早于 `LateUpdate` 与渲染），`Unknown` 初始态永不吞掉 `EnableKeyword`，`IsKeywordEnabled` 读前自动定点 Flush，`set_shader` 与 `GameScene::OnDestroy` 自动清缓存。
- **零硬编码偏移、零混淆符号名、零后台线程**：各 Hook 的目标方法、IL2CPP ABI 头尺寸、枚举常量、`InputEvent` / `RingBuffer<T>`、`RenderTextureDescriptor`、`RenderTexture` 字段及 `GameScene` 音频追踪器布局均通过未混淆公开符号在运行时动态结构反射；初始化线程完成后立即退出（**0 常驻后台线程**），不修改任何游戏原文件或存档。

---

## 安装与使用指南

本项目提供**双轨分发**（底层 100% 共享同一套纯原生 C++ / MinHook 优化核心，打歌 8000 Hz 热路径零托管开销）：

### 方式一：Thunderstore / Gale / r2modman 一键安装（BepInEx 玩家推荐）
1. 在 **Thunderstore**（`in-falsus` 社区）或模组管理器（**Gale / r2modman / Thunderstore Mod Manager**）中搜索并安装 **`InFalsusPerfPatch`**（自动依赖 `BepInEx-BepInExPack_IL2CPP` ≥ `6.0.755`）。
   - 也可下载 GitHub Release 中的 `InFalsusPerfPatch-Thunderstore.zip`，在 Gale / r2modman 中选择 **Import local mod** 导入。
2. 直接通过管理器启动游戏即可生效，无需向游戏根目录复制任何文件，Linux/macOS 玩家也无需额外配置 `hid=n,b`（仅需 BepInEx 自身的 `winhttp=n,b`）。
3. 可直接在管理器的 **Config Editor** 中图形化开关全部优化层与可选调优项（`BepInEx/config/com.nanagokyuu.infalsusperfpatch.cfg`），日志默认输出至 `BepInEx/LogOutput.log`。
   - *(内置进程级单例锁：即便同时存在根目录 `hid.dll` 也只会激活一次，绝不冲突。)*

### 方式二：独立 `hid.dll` 安装（纯原版玩家 / 手动安装）

从 Release（或编译生成的 `dist/InFalsusPerfPatch/`）获取 `hid.dll` 与 `infalsus_perf_fix.ini`：

> **为什么使用 `hid.dll`？**《In Falsus》的 `UnityPlayer.dll` 静态导入了 14 个 `HID.DLL` 函数；使用 `hid.dll` 可彻底避免与 **BepInEx 6 (Doorstop `winhttp.dll`)**、第三方 **`version.dll` Mod** 以及 **ReShade / DXVK / D3DMetal (`dxgi.dll` / `d3d11.dll`)** 的入口冲突。
> 若曾安装旧版基于 `winhttp.dll` 的本补丁，请先删除旧版 `winhttp.dll`（**注意：若 `winhttp.dll` 属于 BepInEx，请勿删除！**）。

### Windows（即放即用）
1. Steam 中右键 **In Falsus** → **管理** → **浏览本地文件**（`infalsus.exe` 所在目录）。
2. 复制 `hid.dll` 和 `infalsus_perf_fix.ini` 到游戏根目录（本补丁仍向后兼容读取旧版 `infalsus_mouse_fix.ini`）。
3. 正常启动游戏即可自动生效。

### Linux / Steam Deck（Proton）
1. 将 `hid.dll` 和 `infalsus_perf_fix.ini` 复制到游戏根目录。
2. Steam 启动选项填入：
   - 纯原版：
     ```bash
     WINEDLLOVERRIDES="hid=n,b" %command%
     ```
   - 与 BepInEx 6 (IL2CPP) 共存：
     ```bash
     WINEDLLOVERRIDES="winhttp=n,b;hid=n,b" %command%
     ```

### macOS（CrossOver / Whisky / Wine）
- **一键管理脚本（CrossOver）**：
  - 双击 `scripts/EnablePerfFix.command`（启用）或 `scripts/DisablePerfFix.command`（禁用）；
  - 或在终端执行：
    ```bash
    ./scripts/perfctl.sh enable     # 安装 hid.dll、自动迁移旧版 PerfPatch winhttp.dll（绝不触碰 BepInEx）并注册 hid=native,builtin
    ./scripts/perfctl.sh status     # 查看状态、BepInEx 共存检测与最新日志
    ./scripts/perfctl.sh disable    # 停用并移除 hid Wine 覆盖（保留 BepInEx 不动）
    ./scripts/perfctl.sh uninstall  # 彻底清理 DLL、配置与日志（含旧版文件）
    ```
  - 自定义容器名或路径：`INFALSUS_BOTTLE="MyBottle" ./scripts/perfctl.sh enable` 或 `INFALSUS_GAME_DIR="/path/to/In Falsus" ./scripts/perfctl.sh enable`。
- **手动配置（Whisky / Wine）**：复制两个文件到游戏根目录，并在 `winecfg` → 函数库中为 `infalsus.exe` 添加 `hid` = `native,builtin`（若同时使用 BepInEx，保留 `winhttp` = `native,builtin` 即可）。
- **macOS（CrossOver + OBS 录屏）提示**：若在双屏 MacBook Pro（内置 XDR 屏）上开 OBS 录屏并在切屏回游戏 ~15 秒后出现约 6 秒掉帧，原因是 macOS 全屏录屏紫点淡出时触发内置屏 241 步 `EDR_RAMP`，引发 CrossOver `winemac.so` 连续 241 次 `applicationDidChangeScreenParameters:` 风暴；将 MacBook 内置屏切到非 EDR 预设（`potEDR = 1.0`，如「互联网与网页 (sRGB)」或关闭 HDR 的自定义 P3 预设）或用 OBS 全局快捷键录屏不切出游戏即可彻底消除。

### 与 BepInEx 6 (IL2CPP) 共存说明
- 本游戏基于 **Unity `6000.3.9f1` / IL2CPP（`global-metadata.dat` v39）**，如需搭配 BepInEx，请使用支持 metadata v39 的 **BepInEx 6 Bleeding Edge (IL2CPP x64, build ≥ #755)**。
- 保留 BepInEx 原生的 `winhttp.dll`、`doorstop_config.ini` 与 `BepInEx/` 目录不动，将本补丁的 `hid.dll` 和 `infalsus_perf_fix.ini` 直接放入同一目录即可共存。
- 本补丁会自动探测 `doorstop_config.ini` / `coreclr.dll`，自动延长首次 Cpp2IL/Interop 生成等待超时（默认 `180s`），并在主窗口 `UnityWndClass` 就绪与 `IL2CPPChainloader` 加载完成后再安装原生 Hook，避免与 CoreCLR 启动期产生 `SuspendThread` 竞争，并安全链入已被 HarmonyX/Dobby 修补的重合目标方法。

### 从旧版（`winhttp.dll`）升级与卸载
- **升级**：
  - **Windows / Proton**：删除旧版本补丁的 `winhttp.dll`（**若 `winhttp.dll` 属于 BepInEx，切勿删除！**），放入新版 `hid.dll` 与 `infalsus_perf_fix.ini`；Proton 玩家将启动选项中的 `winhttp=n,b` 更新为 `hid=n,b`（共存 BepInEx 时为 `winhttp=n,b;hid=n,b`）。
  - **macOS (CrossOver)**：直接运行 `./scripts/perfctl.sh enable`（或双击 `scripts/EnablePerfFix.command`），脚本会自动通过二进制指纹识别并清理旧版 `InFalsusPerfPatch` 的 `winhttp.dll` 与旧覆写，同时**严格保留 BepInEx 的 `winhttp.dll` 不动**。
- **卸载**：删除游戏目录中的 `hid.dll`（以及可选的 `infalsus_perf_fix.ini`、`infalsus_perf_fix.log`）；Proton / Wine 玩家同步移除 `hid` 覆写即可（或执行 `./scripts/perfctl.sh uninstall`）。

---

## 验证日志与配置说明

启动游戏并游玩一小段后，检查游戏目录下的 `infalsus_perf_fix.log`，可参考以下启动日志。Hook 数量受配置和符号解析结果影响：

```text
In Falsus Performance Patch v1.4.1 starting (hid.dll proxy)
[INFO] Reflected IL2CPP ABI: objectHeader=0x10, arrayHeader=0x20, unityCachedPtr=0x10
[OK] Reflected enum CursorMode.Locked = 2
[OK] Reflected GameScene audio clock tracker: field=+0x1E8 (thread=+0x18, mre=+0x20, running=+0x28, inner=+0x10/+0x10) -> Layer 6 active
[OK] Reflected enum InputEventType.MousePosition = 6
[READY] Installed and activated 38 optimization hooks. Init thread exiting (0 background threads).
```

*(若与 BepInEx 6 共存，启动日志中还会看到 `[INFO] BepInEx / CoreCLR environment active: ...` 与 `[INFO] BepInEx compat: UnityWndClass detected; ...`，表示已自动启用 BepInEx 协同启动等待。)*

每结束或重开一局歌曲后，日志中还会确认回收了泄漏线程：`[OK] Layer 6 active: cleanly stopped leaked GameScene audio clock thread (inner_disposed=1)`，并在 `[STATS 10s]` 中持续统计 `reaped AudioThreads`。

### FMOD 高采样率兼容

当 `FMOD.System.getDriverInfo` 成功返回的采样率高于 `192000 Hz` 时，Layer 9 会将**游戏收到的采样率**限制为 `192000 Hz`，供游戏后续设置 FMOD 软件混音格式及初始化音频时钟；查询失败或采样率不超过 `192000 Hz` 时不改写。此兼容逻辑随总开关 `enabled` 生效，不另增配置项。

补丁只调整游戏传入 FMOD 的采样率参数，不直接调用 ASIO 驱动控制接口；但 FMOD 初始化输出时可能据此请求或协商设备采样率。实机切换到 Fosi Audio USB Audio Device 时，FMOD 报告以 `192 kHz` 初始化成功，设备屏幕也显示 `192 kHz`。其他驱动的行为仍需分别验证。可分别在 BepInEx 插件日志和游戏 `Player.log` 中查看限幅和初始化结果，示例如下：

```text
[FMOD compatibility] driver_index=0 reported_rate_hz=384000 game_rate_hz=192000 (capped at FMOD 192 kHz limit)
[FMOD] InitCore successful with device Fosi Audio USB Audio Device (...). dspBlock:256 dspNumBlocks:3 sampleRate:192000
```

如需排查 FMOD 初始化，可在启动游戏前设置环境变量 `INFALSUS_PERFPATCH_FMOD_TRACE=1`。详细追踪默认关闭，不影响采样率兼容逻辑。

### `infalsus_perf_fix.ini` 配置项

| 配置项 | 默认值 | 说明 |
| --- | --- | --- |
| `enabled` | `1` | 总开关（`0` = 临时停用全部优化，便于 A/B 对比测试） |
| `target_process` | *(留空)* | 可选进程名过滤；留空则自动检测同目录存在 `GameAssembly.dll` 的 Unity IL2CPP 进程 |
| `fix_physics_raycast` | `1` | Layer 1：打歌跳过 `SyncTransforms`、`RaycastNonAlloc`、`Camera.ScreenPointToRay`；菜单每帧最多 1 次同步 |
| `fix_cursor_spam` | `1` | Layer 2：全进程去重 `Cursor.set_visible` / `Cursor.set_lockState`（修复反转布尔 Bug，并在窗口焦点切换时自动穿透一次防止与 BongoCat 等叠加窗体脱同步） |
| `cache_display_metrics` | `1` | Layer 3：缓存 `Display.main`、`Display.systemWidth/Height`、`Screen.width/height` 与 `Application.platform` |
| `display_cache_refresh_ms` | `500` | `Display` 缓存定时刷新间隔（ms，窗口缩放时立即刷新） |
| `coalesce_menu_mouse` | `1` | Layer 4：仅在非锁光标菜单内合并单帧连续 `MousePosition`（打歌永不合并） |
| `batch_gameplay_visuals` | `1` | Layer 5：打歌期间对单帧内重复触发的光标 `Transform`（含 `get_position` 读前局部同步）、`Component.transform` 与 `Material`（`SetFloat` / `SetTextureOffset` / `set_color`）属性批处理去重 |
| `fix_audio_thread_leak` | `1` | Layer 6：修复 `GameScene::OnDestroy()` 泄漏 1000 Hz 音频时钟线程与 FMOD 句柄的官方 Bug |
| `optimize_video_player` | `1` | Layer 7A（默认开启）：只对已识别的其他场景和片段启用 `skipOnDrop`（不改标题背景片段），并允许按下列选项限制视频 `RenderTexture` 尺寸 |
| `video_rt_cap_to_screen` | `1` | Layer 7A（默认开启）：启用 `optimize_video_player` 时，将经 `VideoPlayer.targetTexture` 赋值且超出当前画面尺寸的视频 `RenderTexture` 等比缩小。不限于魔王曲；`skipOnDrop` 的场景和片段豁免不适用于此选项。 |
| `video_rt_max_height` | `0` | Layer 7B（默认关闭，低配/CrossOver 可选）：视频 `RenderTexture` 的额外高度上限（如 `720` 或 `540`），可与按屏幕限幅同时启用；`0` 仅关闭额外高度上限。 |
| `reduce_post_process_blur` | `0` | Layer 7B（默认关闭，可选）：设为 `1` 时强制 `BlurRendererFeature` 改走游戏自带的降采样模糊路径而非全分辨率高质模糊 |
| `fix_rt_leak` | `1` | Layer 8（默认开启，无损）：在 `C2DVideoPlayer.OnDestroy`、`GenericMeshVideoPlayer.OnDestroy`、`JudgementLineMeshEffect.OnDisable` 后补调 `Object.Destroy()` 回收泄漏的原生 `RenderTexture` |
| `fmod_dsp_buffer_length` | `0` | Layer 9（默认关闭，可选）：覆盖 FMOD DSP Buffer 采样数（`0` = 保持原版 `256`；CrossOver 音频抖动时可尝试 `512`） |
| `fmod_dsp_num_buffers` | `0` | Layer 9（默认关闭，可选）：覆盖 FMOD DSP Buffer 数量（`0` = 保持原版 `3`；CrossOver 可尝试 `4`；注：根治每局 +80~90ms 错位靠 Layer 6–8） |
| `fix_boss_vfx_keyword_thrash` | `1` | Layer 10（默认开启，100% 无损）：消除全部 12 首魔王曲 `SpecialScene_*::Update()` 每帧最多 22 次的 `Material.DisableKeyword → EnableKeyword` 材质关键字颠簸 |
| `boss_vfx_rt_scale` | `100` | Layer 11（默认关闭 = `100`，核显 / CrossOver 可选）：按百分比缩放 `_SpecialScene_*_TempRT` 与 `_BlurHighQualityTemp` 离屏后处理分辨率（`50`–`100`，如设为 `75` 或 `50` 可大幅降低魔王曲高潮段 GPU 像素填充率） |
| `judgement_vfx_rt_scale` | `100` | Layer 11（默认关闭 = `100`，可选）：按百分比缩放 `JudgementLineMeshEffect`（8 Pass）与 `BackgroundDiamond`（5 Pass）模糊 RT 分辨率（`50`–`100`） |
| `il2cpp_init_grace_ms` | `300` | 纯原版模式下 IL2CPP 运行时就绪后的启动宽限时间（ms） |
| `init_timeout_sec` | `60` | 纯原版模式下等待 `GameAssembly.dll` 与程序集就绪的最大超时（秒） |
| `bepinex_compat_mode` | `auto` | BepInEx 协同模式（`auto` = 自动探测 `doorstop_config.ini`/`coreclr.dll`，`1` = 强制等待主窗口就绪，`0` = 关闭） |
| `bepinex_init_timeout_sec` | `180` | 检测到 BepInEx 时的扩展启动超时（秒，覆盖首次 Cpp2IL / Il2CppInterop 生成耗时） |
| `bepinex_post_window_grace_ms` | `1500` | 检测到 BepInEx 且 `UnityWndClass` 创建后等待 `IL2CPPChainloader` 与 HarmonyX 插件完成加载的毫秒数 |
| `log_enabled` | `1` | 是否输出诊断日志 `infalsus_perf_fix.log` |
| `log_stats_interval_sec` | `10` | 周期统计日志间隔（秒），设为 `0` 仅保留启动日志 |
| `log_hitch_ms` | `0` | 可选单帧卡顿诊断阈值（ms，`0` = 关闭零开销）；设为 `20` 可逐帧记录耗时 ≥ 20ms 的内部/外部耗时拆分及焦点/锁光标切换事件 |

---

## 从源码编译与单元测试

### 依赖
- `CMake` >= 3.18
- `MinGW-w64` x86_64 交叉工具链（macOS: `brew install cmake mingw-w64`；Ubuntu/Debian: `sudo apt install cmake mingw-w64`）

### 编译并打包

```bash
./scripts/build.sh                # 编译独立版 hid.dll 与 dist/InFalsusPerfPatch.zip
./scripts/build_thunderstore.sh   # 编译并打包 Thunderstore 版 (BepInEx 6 引导壳 + 原生核心) dist/InFalsusPerfPatch-Thunderstore.zip
```

输出产物：`build/hid.dll`（静态链接 PE32+ x86-64，完整导出 46 个系统 `hid.dll` 符号）、`dist/InFalsusPerfPatch/` 与 `dist/InFalsusPerfPatch.zip`。如需编译其他形态，可通过 `INFALSUS_PROXY_DLL=winhttp ./scripts/build.sh`（旧版 `winhttp.dll`）或 `INFALSUS_PROXY_DLL=none ./scripts/build.sh`（纯核心 `InFalsusPerfPatch.dll`，导出 `PerfFix_Initialize` / `PerfFix_Shutdown`）切换。

### 运行全部宿主端单元测试

```bash
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/test_ring_coalesce.cpp -o /tmp/test_ring_coalesce && /tmp/test_ring_coalesce && rm -f /tmp/test_ring_coalesce
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/test_visual_batch.cpp -o /tmp/test_visual_batch && /tmp/test_visual_batch && rm -f /tmp/test_visual_batch
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/test_audio_leak_fix.cpp -o /tmp/test_audio_leak_fix && /tmp/test_audio_leak_fix && rm -f /tmp/test_audio_leak_fix
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/test_bepinex_compat.cpp -o /tmp/test_bepinex_compat && /tmp/test_bepinex_compat && rm -f /tmp/test_bepinex_compat
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/test_v13_features.cpp -o /tmp/test_v13_features && /tmp/test_v13_features && rm -f /tmp/test_v13_features
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/test_v14_boss_vfx.cpp -o /tmp/test_v14_boss_vfx && /tmp/test_v14_boss_vfx && rm -f /tmp/test_v14_boss_vfx
```

---

## 致谢与许可

- 本项目源码以 **MIT License** 开源（见 [LICENSE](LICENSE)）。
- 内嵌的 x64 inline hook 引擎使用 [MinHook](https://github.com/TsudaKageyu/minhook)（BSD-2-Clause License）。
- 本补丁仅修复引擎输入管线与场景生命周期性能缺陷，不修改任何玩法数值、判定窗口、存档或 DLC 校验逻辑。
