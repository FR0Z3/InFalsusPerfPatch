# In Falsus Performance Patch (`winhttp.dll`)

**语言 / Language**: 简体中文 | [English](README.en.md)

> 根治《In Falsus》（Unity 6000 / IL2CPP）两大核心性能缺陷的轻量级运行时性能补丁（Patch）：  
> 1. **一动鼠标帧率暴跌**（高回报率鼠标 / 轻薄本 / 掌机 / Wine 合成器卡顿）  
> 2. **长时间打歌越玩越卡**（每开/重开一局永久泄漏 1 条 1000 Hz 空转后台线程与 FMOD 音频句柄）  
>
> 支持 **Windows**、**Linux / Steam Deck (Proton)**、**macOS (CrossOver / Whisky / Wine)** —— 装上即生效，零修改游戏原文件，**100% 保持原版音游判定与成绩合法性**，免疫后续版本混淆更新。

---

## 症状自检

如果你在游玩《In Falsus》时遇到以下任意一种情况，本补丁正是为此而生：

- **鼠标移动掉帧**：不动鼠标满帧丝滑，只要移动鼠标（尤其是 **1000–8000 Hz 高回报率鼠标**）帧率就断崖式下跌或触发 CPU 功耗墙；
- **长时间连打越玩越卡 / 录屏掉帧**：刚启动游戏时满帧丝滑，连打 1–3 小时（几十到上百次开局/重开）后内存不断上涨、CPU 与系统负载居高不下，开 OBS 录屏时卡顿尤为明显；
- **macOS (CrossOver / Wine) 或 Linux (Proton) 合成器拖慢**：光标 API 轰炸 `WindowServer` 或后台僵尸线程把多核调度器打满。

---

## 官方源码级“鞭尸”现场：六大性能缺陷反汇编实证

通过对 `GameAssembly.dll`（v1.0.7b，Unity `6000.3.9f1` / IL2CPP）中 `Game.Input.dll`、`Game.dll` 与 `Game.Audio.dll` 的反汇编分析，以下六个缺陷直接构成了游戏的主要 CPU 与帧率杀手：

### 罪状一：反转布尔 Bug —— 打歌时每一帧疯狂轰炸系统光标 API
位于 `ifapp.Game.Input.InputManager.Update()` 末尾（`RVA 0x4d8f50 .. 0x4d9019`）：
```csharp
// 本意: if (visible || lockState != CursorLockMode.Locked)
// 实际写成: if (!visible || lockState != CursorLockMode.Locked) !!
// 打歌时 visible 原本就是 false -> !visible 恒为 true -> 100% 每一帧重复重锁光标！
if (!visible || lockState != UnityEngine.CursorLockMode.Locked)
{
    UnityEngine.Cursor.visible = false;
    UnityEngine.Cursor.lockState = UnityEngine.CursorLockMode.Locked;
}
```
更糟的是，队列为空时 `InputManager.Update()` 开头（`RVA 0x4d8a50 .. 0x4d8aed`）会自动回放 `lastMouseMoveEvent`（`IsReplayed = true`），导致即便鼠标完全静止，打歌期间每一帧都会触发系统光标重设与至少一次无用的 PhysX 同步/射线检测。

### 罪状二：每个原始鼠标包都全场景同步 PhysX + 构造 3 次 3D 射线 + 射线检测
位于 `InputManager.Update()` 消费循环（`RVA 0x4d8b90 .. 0x4d8da2`）与 `ProcessEventOnInputReceiver`（`RVA 0x4d77e2`）：
- 每个原始 `MousePosition` 数据包都会执行 `Physics.SyncTransforms()` + **3 次** `Camera.ScreenPointToRay()` + `Physics.RaycastNonAlloc()`——哪怕正在打歌锁光标（`CursorMode.Locked`）、屏幕根本没有 UI 按钮、且打歌处理器完全不读取射线结果。
- 8000 Hz 鼠标在 60 FPS 下单帧积压 ~133 个包 → 单帧串行跑 **133 次全场景 PhysX 同步 + 399 次射线构造 + 133 次物理射线检测**，直接引发帧率死亡螺旋。

### 罪状三：1000–8000 Hz 底层输入回调里疯狂查询显示器分辨率与运行平台
位于 `InputManager.OnInputSystemEvent()`（`RVA 0x4d6a86 .. 0x4d6e80`）：每个原始鼠标包跨托管/原生边界重复查询 `Display.main.systemWidth/Height`、`Screen.width/height` 以及进程生命周期内恒定不变的 `Application.platform`（每包 6–8 次，8000 Hz 下高达 48,000+ 次/秒）。

### 罪状四：菜单界面环形队列不做鼠标移动合包
菜单内每帧堆积的所有原始 `MousePosition` 逐条派发给 `UIManager`，反复重算 UI 悬停状态。

### 罪状五：打歌时每个原始鼠标包同步刷爆 ~30 次轨道光标 `Transform` / `Material` 属性
位于 `Gameplay.OnMouseMove`（`RVA 0x5f6180`）→ `SetGhostCursorPos` / `SetSkyCursorPos` / `UpdateSkyCursorMaterial`：一帧只渲染一次画面，但高回报率鼠标同一帧内的前 132 个包全都会同步刷写光标 `Transform.localPosition` 与十余个 `Material` Float / TextureOffset 属性，旋即被第 133 个包覆盖。

### 罪状六：史诗级线程与音频资源泄漏 —— `GameScene::OnDestroy()` 忘记停止 1000 Hz 音频时钟线程！
位于 `Game.dll::ifapp.Game.Scenes.GameScene::OnDestroy()`（`RVA 0x704540 .. 0x7047f1`）与 `Game.Audio.dll::_J._Dg`（`RVA 0x43d590 .. 0x43e033`）：
```csharp
// 每局歌曲开始时 (RVA 0x7095d0 -> 0x43d610)，创建一条未命名后台线程无限循环：
while (this.isRunning) // 字段 +0x28
{
    UpdateAudioClock();
    if (!this.mre.IsSet)
        this.mre.Wait(TimeSpan.FromMilliseconds(1.0)); // 1000 Hz 自旋 + 超时等待！
    this.mre.Reset();
}

// 但 GameScene::OnDestroy() (RVA 0x704720 .. 0x7047b1) 清理了其他 7 个音频对象，
// 唯独漏掉了 this.audioClockTracker (+0x1e8) 的停止/释放调用 (RVA 0x43d590)！
// 由于运行中的 ThreadStart 委托强引用了 this，GC 永远无法回收该对象及其内部 FMOD 句柄！
```
**实机后果**：连续打 2 小时 47 分钟（~140 次开局/重开）后，进程内永久残留 **~140 条 `0T` 僵尸空转线程**，每秒疯狂触发上百万次 `SpinWait` / `NtYieldExecution` 调度争抢，在 14 核 M4 Pro 上直接把系统 **Load Average 顶到 `112.92`**、内核态 CPU 顶到 **`38%`**、整机 CPU 空闲只剩 **`0.54%`**，内存从 2.4 GB 涨到 3.8 GB，开 OBS 录屏时帧率从 178 FPS 跌至 59–143 FPS。

---

## 六层修复架构（20 个 Hook，100% 零判定改变）

```mermaid
flowchart LR
    OS["OS / Wine 原始鼠标流<br/>(125 ~ 8000 Hz)"] --> OnEv["OnInputSystemEvent<br/>[Layer 3] 缓存 Display / Screen / Platform"]
    OnEv --> RB["inputEventRingBuffer"]
    RB --> Coalesce["InputSystem.Update 后置 Hook<br/>[Layer 4] 仅菜单合并 MousePosition<br/>打歌模式 100% 原始流直通"]
    Coalesce --> Loop["InputManager.Update 消费循环"]
    Loop -->|"打歌 (CursorMode.Locked)"| SkipPhys["[Layer 1] 跳过 SyncTransforms / Raycast / ScreenPointToRay<br/>[Layer 5] 批处理去重 Transform & Material 视觉写入<br/>100% 原始包 / StopwatchTime / Flick 反向全部直通判定"]
    Loop -->|"菜单 / 暂停"| MenuPhys["[Layer 1] 每帧至多 1 次 SyncTransforms<br/>+ 精准 UI 悬停射线检测"]
    SkipPhys --> Flush["Update 结束前统一 Flush 最终视觉属性<br/>[Layer 2] 修复反转布尔 Bug，跳过重复 Cursor.set_*"]
    MenuPhys --> Flush
    Scene["GameScene::OnDestroy()<br/>(歌曲结束 / 重开 / 退出)"] --> Reap["[Layer 6] 补齐遗漏的音频时钟线程停止与 FMOD 句柄释放<br/>(isRunning=false -> mre.Set -> Join(500ms) -> Dispose)"]
```

### 为什么 100% 不影响原版判定与成绩合法性？
- **打歌输入流绝对零篡改**：永不合并、丢弃或改写打歌期间（`CursorMode.Locked`）的任何原始 `MousePosition` 数据包，每一个包的 `StopwatchTime`、`DeltaVector2Value`、方向反转触发的 `FlickWindow.Clear()`、音频时钟同步与逐包 `EvaluateChart()` 均与原版 **bit-for-bit 完全一致**。
- **Layer 6 仅在销毁旧场景时运行**：`GameScene::OnDestroy()` 只在歌曲结束/退出/重开卸载场景后执行，**绝不触碰当前正在游玩曲目的活跃音频时钟线程**；且后置执行，若未来官方修复了该泄漏，本 Hook 会自动识别并静默无操作。
- **零硬编码偏移、零混淆符号名、零后台线程**：全部 20 个 Hook、IL2CPP ABI 头尺寸、枚举常量、`InputEvent` / `RingBuffer<T>` 及 `GameScene` 音频追踪器布局均通过未混淆公开符号在运行时动态结构反射；初始化线程完成后立即退出（**0 常驻后台线程**），不修改任何游戏原文件或存档。

---

## 安装与使用指南

从 Release（或编译生成的 `dist/InFalsusPerfPatch/`）获取 `winhttp.dll` 与 `infalsus_perf_fix.ini`：

### Windows（即放即用）
1. Steam 中右键 **In Falsus** → **管理** → **浏览本地文件**（`infalsus.exe` 所在目录）。
2. 复制 `winhttp.dll` 和 `infalsus_perf_fix.ini` 到游戏根目录（若曾安装旧版 `InFalsusMouseFix`，直接覆盖 `winhttp.dll` 即可，本补丁也向后兼容读取旧版 `infalsus_mouse_fix.ini`）。
3. 正常启动游戏即可自动生效。

### Linux / Steam Deck（Proton）
1. 将 `winhttp.dll` 和 `infalsus_perf_fix.ini` 复制到游戏根目录。
2. Steam 启动选项填入：
   ```bash
   WINEDLLOVERRIDES="winhttp=n,b" %command%
   ```

### macOS（CrossOver / Whisky / Wine）
- **一键管理脚本（CrossOver）**：
  - 双击 `scripts/EnablePerfFix.command`（启用）或 `scripts/DisablePerfFix.command`（禁用）；
  - 或在终端执行：
    ```bash
    ./scripts/perfctl.sh enable     # 安装 winhttp.dll、自动迁移配置并注册 winhttp=native,builtin
    ./scripts/perfctl.sh status     # 查看状态与最新日志
    ./scripts/perfctl.sh disable    # 停用并移除 Wine 覆盖
    ./scripts/perfctl.sh uninstall  # 彻底清理 DLL、配置与日志（含旧版文件）
    ```
  - 自定义容器名或路径：`INFALSUS_BOTTLE="MyBottle" ./scripts/perfctl.sh enable` 或 `INFALSUS_GAME_DIR="/path/to/In Falsus" ./scripts/perfctl.sh enable`。
- **手动配置（Whisky / Wine）**：复制两个文件到游戏根目录，并在 `winecfg` → 函数库中为 `infalsus.exe` 添加 `winhttp` = `native,builtin`。
- **macOS（CrossOver + OBS 录屏）提示**：若在双屏 MacBook Pro（内置 XDR 屏）上开 OBS 录屏并在切屏回游戏 ~15 秒后出现约 6 秒掉帧，原因是 macOS 全屏录屏紫点淡出时触发内置屏 241 步 `EDR_RAMP`，引发 CrossOver `winemac.so` 连续 241 次 `applicationDidChangeScreenParameters:` 风暴；将 MacBook 内置屏切到非 EDR 预设（`potEDR = 1.0`，如「互联网与网页 (sRGB)」或关闭 HDR 的自定义 P3 预设）或用 OBS 全局快捷键录屏不切出游戏即可彻底消除。

---

## 验证日志与配置说明

启动游戏并游玩一小段后，检查游戏目录下的 `infalsus_perf_fix.log`，看到以下关键行即表示全部 6 层修复与动态反射均已激活：

```text
[INFO] Reflected IL2CPP ABI: objectHeader=0x10, arrayHeader=0x20, unityCachedPtr=0x10
[OK] Reflected enum CursorMode.Locked = 2
[OK] Reflected GameScene audio clock tracker: field=+0x1E8 (thread=+0x18, mre=+0x20, running=+0x28, inner=+0x10/+0x10) -> Layer 6 active
[OK] Reflected enum InputEventType.MousePosition = 6
[READY] Installed and activated 20 optimization hooks. Init thread exiting (0 background threads).
```

每结束或重开一局歌曲后，日志中还会确认回收了泄漏线程：`[OK] Layer 6 active: cleanly stopped leaked GameScene audio clock thread (inner_disposed=1)`，并在 `[STATS 10s]` 中持续统计 `reaped AudioThreads`。

### `infalsus_perf_fix.ini` 配置项

| 配置项 | 默认值 | 说明 |
| --- | --- | --- |
| `enabled` | `1` | 总开关（`0` = 临时停用全部优化，便于 A/B 对比测试） |
| `target_process` | *(留空)* | 可选进程名过滤；留空则自动检测同目录存在 `GameAssembly.dll` 的 Unity IL2CPP 进程 |
| `fix_physics_raycast` | `1` | Layer 1：打歌跳过 `SyncTransforms`、`RaycastNonAlloc`、`Camera.ScreenPointToRay`；菜单每帧最多 1 次同步 |
| `fix_cursor_spam` | `1` | Layer 2：修复反转布尔 Bug，跳过重复的 `Cursor.set_visible` / `Cursor.set_lockState` |
| `cache_display_metrics` | `1` | Layer 3：缓存 `Display.systemWidth/Height`、`Screen.width/height` 与 `Application.platform` |
| `display_cache_refresh_ms` | `500` | `Display` 缓存定时刷新间隔（ms，窗口缩放时立即刷新） |
| `coalesce_menu_mouse` | `1` | Layer 4：仅在非锁光标菜单内合并单帧连续 `MousePosition`（打歌永不合并） |
| `batch_gameplay_visuals` | `1` | Layer 5：打歌期间对单帧内重复触发的光标 `Transform`（含 `get_position` 读前局部同步）与 `Material`（`SetFloat` / `SetTextureOffset` / `set_color`）属性写入批处理去重 |
| `fix_audio_thread_leak` | `1` | Layer 6：修复 `GameScene::OnDestroy()` 泄漏 1000 Hz 音频时钟线程与 FMOD 句柄的官方 Bug |
| `il2cpp_init_grace_ms` | `300` | IL2CPP 运行时就绪后的启动宽限时间（ms） |
| `init_timeout_sec` | `60` | 等待 `GameAssembly.dll` 与程序集就绪的最大超时（秒） |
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
./scripts/build.sh
```

输出产物：`build/winhttp.dll`（静态链接 PE32+ x86-64，完整导出 49 个系统 `winhttp.dll` 符号）、`dist/InFalsusPerfPatch/` 与 `dist/InFalsusPerfPatch.zip`。

### 运行全部宿主端单元测试

```bash
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/test_ring_coalesce.cpp -o /tmp/test_ring_coalesce && /tmp/test_ring_coalesce && rm -f /tmp/test_ring_coalesce
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/test_visual_batch.cpp -o /tmp/test_visual_batch && /tmp/test_visual_batch && rm -f /tmp/test_visual_batch
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/test_audio_leak_fix.cpp -o /tmp/test_audio_leak_fix && /tmp/test_audio_leak_fix && rm -f /tmp/test_audio_leak_fix
```

---

## 致谢与许可

- 本项目源码以 **MIT License** 开源（见 [LICENSE](LICENSE)）。
- 内嵌的 x64 inline hook 引擎使用 [MinHook](https://github.com/TsudaKageyu/minhook)（BSD-2-Clause License）。
- 本补丁仅修复引擎输入管线与场景生命周期性能缺陷，不修改任何玩法数值、判定窗口、存档或 DLC 校验逻辑。
