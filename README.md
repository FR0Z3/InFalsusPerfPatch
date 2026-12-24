# In Falsus Performance Patch

[English](README.en.md) | **简体中文** | [通俗原理解析](docs/PLAIN_EXPLAINER.md) | [完整反汇编技术报告](docs/TECHNICAL_ANALYSIS.md)

> 《**In Falsus**》（Unity 6000 / IL2CPP）轻量级运行时性能与稳定性补丁。  
> 支持 **Windows**、**Linux / Steam Deck (Proton)**、**macOS (CrossOver / Whisky / Wine)** —— 零修改游戏原文件、**100% 保持原版音游判定与成绩合法性**、原生兼容 **BepInEx 6 (IL2CPP)** 与其他 Mod 共存、通过公开 IL2CPP 反射免疫后续版本混淆更新。

---

> **官方 `v1.5.0` / `v1.5.0b` 复核结果（BuildID `27464125` / `27494335`，Unity `6000.6.12f1`）**：  
> 对官方 `v1.5.0` 与 `v1.5.0b` 的 `GameAssembly.dll` 逐项反汇编复核后确认：官方在 `v1.5.0+` 中**实质性修复了原缺陷 #4**（`InputManager.Update` 新增连续 `MousePosition` 事件合包，间接大幅缓解了 #2/#5 在高回报率鼠标下的爆发频次），并新增了局内 `GCMode = Manual` 及新 `LayerCanvas` 自身 RT 的正确销毁；但其余核心缺陷（**#1、#3、#6、#7 旧模块、#8–#12**）以及新实证的 **#13（背景菱形/判定线 16-Pass 模糊链）**、**#14（`FMOD-UpdateThread` 120 Hz 无 `Sleep` 单核 100% 空转）**均未修复。  
> 本补丁 **`v1.6.0`** 已全面适配 `v1.5.0b`（Unity `6000.6.12f1`），并新增 **Layer 13–15**，**独立版 `hid.dll` 实测全层生效**。

## 解决的问题

所有**无损修复默认开启**，涉及画质或底层参数的**可选项默认关闭**（按需开启）：

| 常见症状 | 根因（`GameAssembly.dll` 反汇编实锤） | 补丁方案 |
| :--- | :--- | :--- |
| **移动鼠标 / 开 BongoCat 严重掉帧** | 高回报率鼠标每包触发全场景 PhysX `SyncTransforms` + 射线检测 + `Cursor` API 死循环刷屏 + 重复分辨率/光标材质写入 | **Layer 1–5（默认开）**：打歌期跳过无用物理/射线调用、进程级焦点感知光标去重、缓存分辨率/平台查询、仅在菜单合并鼠标、帧内批处理光标视觉写入（**打歌输入流零改动**） |
| **连打几小时越玩越卡 / OOM / CrossOver 逐局延迟漂移** | `GameScene::OnDestroy()` 漏停 1000 Hz 音频时钟线程与 FMOD 句柄；视频播放器与判定线 `RenderTexture` 仅 `Release()` 未 `Object.Destroy()` | **Layer 6 & 8（默认开）**：场景销毁后安全停止泄漏线程并释放 FMOD 句柄；自动 `Object.Destroy()` 泄漏的原生 `RenderTexture` |
| **魔王曲 2K 过场 CG 卡顿** | 魔王曲 CG 为 2560×1440 纯 CPU 软解 VP8 视频，且未按屏幕分辨率限制离屏 RT | **Layer 7A（默认开）**：为已识别的游玩/魔王曲视频开启 `skipOnDrop`（保留启动页、`TitleScene` 及标题背景 `Main-Title-Bg-V3-Loop` 原值），并将超分 RT 等比封顶至屏幕尺寸（**绝不跳过视频**） |
| **魔王曲局内特效掉帧** | 全部 12 首魔王曲每帧对同一材质先 `DisableKeyword` 再 `EnableKeyword`（最多 22 次/帧）；全游戏 0 次 Shader 预热 + 多层全分辨率 URP RenderGraph 后处理叠加 | **Layer 10（默认开，无损）**：`GameScene::Update()` 作用域内差量去重，稳态切换归零；**Layer 11（默认关，可选）**：白名单缩放魔王曲/判定线后处理 RT |
| **ASIO 高采样率（>192 kHz）音频初始化失败 / 卡死** | `FMOD.System.getDriverInfo` 回报的采样率（如 384 kHz）未经 192 kHz 限幅直接传入音频时钟与 `setSoftwareFormat`，触发 `ERR_INVALID_PARAM` | **Layer 9（192 kHz 兼容默认开）**：成功查询且采样率 >192 kHz 时为游戏限幅至 `192000 Hz`（保证混音与时钟同步，不直接改硬件采样率）；另提供可选 DSP 缓冲调节 |
| **切耳机/扬声器后设置与实际播放不一致（或需先切扬声器再切耳机）** | FMOD 原生回调虽收到 `0x2003` 设备变更事件，但托管层 `_MGA` 吃掉事件只置脏标志；全库仅 1 处 `setDriver`；设置 UI 与点击判断只信 `PlayerPrefs` 不查 FMOD 实际输出 | **Layer 12A（默认开，无损）**：同步 FMOD 实际输出到设置 UI（彻底消除“显示耳机实际响扬声器，点耳机没反应”）并支持耳机断连重连恢复；**Layer 12B（默认关，可选）**：WASAPI 模式下实时自动跟随 Windows 默认播放设备（ASIO 绝不干扰） |
| **音频后台线程永久吃满 1 颗 CPU 核心（发热/掉电/转译调度抖动）** | `FMOD-UpdateThread`（`Game.Audio.dll!_k._jG::_dtA`）以 `1/120 s` 轮询 `ifapp_time_native_now_ticks()` 但全程 **0 次 `Thread.Sleep`**，导致游戏启动后常年 100% 空转 | **Layer 13（默认开，无损）**：仅对 `FMOD-UpdateThread` 线程在两次 120 Hz 节拍间隙以 1 ms 微睡让出 CPU（距节拍最后 1.5 ms 退出休眠保准时），线程 CPU `~100% → < 2%`，零音频延迟影响 |
| **高刷 / 核显 / CrossOver D3DMetal 打歌 GPU 掉帧与顿挫** | 打歌时 `BackgroundDiamond`（1+7）与 `JudgementLineMeshEffect`（1+7）每帧硬跑 **16 个 RenderGraph Pass + 8 张临时 RT**；另有 26 个强度为 0 的空闲 URP 后处理 Pass 每帧无条件入队 | **Layer 14（默认关，可选）**：防混淆结构反射保留 Pass #0 基础绘制（读谱完全正常），折叠中间 13 个模糊 Pass（`16 → 3 Pass`）并跳过 8 张无用临时 RT，支持可选隔帧更新；**Layer 15（默认开，无损）**：强度为 0 时自动剪枝 5 类空闲 URP 后处理入队 |

> 想自行验证全部 14 项官方缺陷（已同时支持官方 **`v1.0.7b`**、**`v1.5.0`** 与 **`v1.5.0b`** 自动识别）？可在本地对未修改的 `GameAssembly.dll` 运行零依赖只读校验脚本：
> ```bash
> python3 scripts/verify_bugs.py "/path/to/In Falsus/GameAssembly.dll"
> ```

---

## 安装指南（两种方式二选一）

> 若同时装了独立版和 BepInEx 版，进程级单实例保护会自动只激活一份，但仍建议只保留一种。

### 方式 A：独立版（`hid.dll`，推荐单装 / 跨平台）

从 [GitHub Releases](https://github.com/Nanagokyuu/InFalsusPerfPatch/releases/latest) 下载 **`InFalsusPerfPatch.zip`**，解压出 `hid.dll`、`infalsus_perf_fix.ini` 与图形化设置工具 `补丁设置.exe`（英文版为 `Config.exe`）放到游戏根目录（`infalsus.exe` 同级目录）。

- **Windows**：复制进去直接启动游戏即可，无需额外设置。
- **Linux / Steam Deck (Proton)**：在 Steam 启动选项中添加：
  - 仅装本补丁：`WINEDLLOVERRIDES="hid=n,b" %command%`
  - 与 BepInEx 6 共存：`WINEDLLOVERRIDES="winhttp=n,b;hid=n,b" %command%`
- **macOS (CrossOver / Whisky / Wine)**：为 `infalsus.exe` 添加 DLL 覆盖 `hid = native,builtin`；CrossOver 用户也可以直接在本仓库运行 `./scripts/perfctl.sh enable` 一键部署并自动迁移旧版 `winhttp.dll`。

> **多 Mod 共存**：本补丁使用冲突率极低的 `hid.dll` 代理，与 BepInEx 6（`winhttp.dll`）及 `version.dll` 类 Mod 天然零冲突。若从早期 `winhttp.dll` 版升级，请先删掉旧版补丁的 `winhttp.dll`（**切勿误删 BepInEx 的 `winhttp.dll`**）。

### 方式 B：Thunderstore / BepInEx 6 (IL2CPP) 插件版

> **游戏 `v1.5.0` 兼容性提醒**：官方 `v1.5.0` 将引擎升至 Unity `6000.6.12f1`、`global-metadata.dat` 跳升至 **`v108`**。在 `BepInExPack_IL2CPP` / Cpp2IL 尚未更新支持 Metadata `v108` 前，旧版 BepInEx 6 可能无法正常启动游戏；若遇启动失败，请直接改用上方 **方式 A 独立版 `hid.dll`**（不依赖 Cpp2IL，已在官方 `v1.5.0` 实机验证通过）。

适用于使用 **Gale** / **r2modman** 管理 Mod 的玩家（要求 `BepInExPack_IL2CPP >= 6.0.755`）：

1. 在 Thunderstore / Mod 管理器搜索 **`InFalsusPerfPatch`** 安装，或从 Releases 下载 `InFalsusPerfPatch-Thunderstore.zip` 本地导入。
2. 插件通过极轻量的 C# 壳（`InFalsusPerfPatch.BepInEx.dll`）加载纯原生 C++ 核心（`InFalsusPerfPatch.dll`），**热路径零 GC / 零托管封送开销**，并支持在配置编辑器中实时开关各项优化。

---

## 零门槛可视化配置 & 常用可选调优

默认配置下所有无损优化已自动生效；**不需要懂代码或手改配置文件**即可调整可选项：

- **独立版（GitHub）**：直接双击游戏目录下的 **`补丁设置.exe`**（英文系统可点 `Config.exe`，纯原生轻量 Win32 工具，支持 Windows / Mac CrossOver / Proton），左侧可切「推荐方案 / 音频 / 画面 / 高级与排错」，选完点保存即可。
- **Thunderstore / BepInEx 版**：在 **r2modman / Gale** 左侧点击 **Config editor → `com.nanagokyuu.infalsusperfpatch.cfg`**，每个选项均附带中文/英文说明，勾选保存即可。

| 场景 | 独立版 INI 配置 | BepInEx 配置项 | 建议值 |
| :--- | :--- | :--- | :--- |
| 经常切耳机/扬声器（希望自动跟 Windows 走） | `fmod_auto_follow_default_device` | `Audio.FmodAutoFollowDefaultDevice` | `1` / `true`（仅 WASAPI，ASIO 不受影响） |
| 高刷 / 核显 / CrossOver 打歌掉帧 | `vfx_blur_mode` | `VideoAndVfx.VfxBlurMode` | `1`（折叠模糊 `16→3`）或 `2`（折叠+隔帧，音符轨道仍满帧） |
| 魔王曲 2K CG 仍掉帧 | `video_rt_max_height` | `VideoAndVfx.VideoRtMaxHeight` | `720` 或 `540`（`0`=仅按屏幕封顶） |
| 魔王曲特效 GPU 吃紧 | `boss_vfx_rt_scale` | `VideoAndVfx.BossVfxRtScalePercent` | `75` 或 `50`（`100`=原版） |
| 判定线/背景菱形模糊吃紧 | `judgement_vfx_rt_scale` | `VideoAndVfx.JudgementVfxRtScalePercent` | `75` 或 `50`（`100`=原版） |
| 后处理全分辨率模糊吃紧 | `reduce_post_process_blur` | `VideoAndVfx.ReducePostProcessBlur` | `1` / `true`（走游戏自带降采样模糊） |
| Wine / CrossOver 音频爆音 | `fmod_dsp_buffer_length` / `fmod_dsp_num_buffers` | `Audio.FmodDspBufferLength` / `FmodDspNumBuffers` | `512` 与 `4`（`0`=保持原版 `256×3`） |

<details>
<summary>展开查看完整 <code>infalsus_perf_fix.ini</code> 配置项清单</summary>

| 配置项 | 默认值 | 说明 |
| :--- | :---: | :--- |
| `enabled` | `1` | 总开关（`0` = 旁路全部优化，便于 A/B 对比） |
| `target_process` | *(空)* | 可选进程名过滤（留空自动识别 `GameAssembly.dll` 宿主） |
| `fix_physics_raycast` | `1` | Layer 1：跳过打歌物理同步与射线检测；菜单每帧最多同步 1 次 |
| `fix_cursor_spam` | `1` | Layer 2：全局焦点感知 `Cursor.set_visible/lockState` 去重（兼容 BongoCat） |
| `cache_display_metrics` | `1` | Layer 3：缓存 `Display.main` / 分辨率 / `Application.platform` |
| `display_cache_refresh_ms` | `500` | 分辨率缓存刷新间隔（窗口缩放时立即刷新） |
| `coalesce_menu_mouse` | `1` | Layer 4：仅在非锁光标菜单合并连续 `MousePosition`（打歌永不合并） |
| `batch_gameplay_visuals` | `1` | Layer 5：打歌期帧内去重光标 `Transform`、`Component.transform`、`Material` 写入 |
| `fix_audio_thread_leak` | `1` | Layer 6：清理 `GameScene::OnDestroy()` 泄漏的 1000 Hz 线程与 FMOD 句柄 |
| `optimize_video_player` | `1` | Layer 7A：对启动/标题外的已识别视频启用 `skipOnDrop`，并允许下方视频 RT 限幅 |
| `video_rt_cap_to_screen` | `1` | Layer 7A：将超出屏幕的视频 `RenderTexture` 等比封顶至当前屏幕尺寸 |
| `video_rt_max_height` | `0` | Layer 7B（可选）：额外视频 RT 高度上限（`240..2160`，`0`=关闭） |
| `reduce_post_process_blur` | `0` | Layer 7B（可选）：强制 `BlurRendererFeature` 使用自带降采样模糊 |
| `fix_rt_leak` | `1` | Layer 8：销毁 `C2DVideoPlayer` / `GenericMeshVideoPlayer` / `JudgementLineMeshEffect` 泄漏的 RT |
| `fmod_dsp_buffer_length` | `0` | Layer 9（可选）：覆盖 FMOD DSP 缓冲采样数（`256..2048`，`0`=原版 `256`） |
| `fmod_dsp_num_buffers` | `0` | Layer 9（可选）：覆盖 FMOD DSP 缓冲段数（`2..8`，`0`=原版 `3`） |
| `fix_boss_vfx_keyword_thrash` | `1` | Layer 10：无损消除 12 首魔王曲材质 `LocalKeyword` 帧内 `OFF→ON` 颠簸 |
| `boss_vfx_rt_scale` | `100` | Layer 11（可选）：魔王曲后处理 RT 缩放百分比（`50..100`） |
| `judgement_vfx_rt_scale` | `100` | Layer 11（可选）：判定线/背景菱形模糊 RT 缩放百分比（`50..100`） |
| `fix_fmod_audio_device_sync` | `1` | Layer 12A（默认开，无损）：同步 FMOD 实际输出与设置 UI + 耳机断连重连恢复（仅 WASAPI） |
| `fmod_auto_follow_default_device` | `0` | Layer 12B（可选）：WASAPI 模式下自动跟随 Windows 默认播放设备（ASIO 不受影响） |
| `fix_fmod_spin_thread` | `1` | Layer 13（默认开，无损）：修复 `FMOD-UpdateThread` 120 Hz 无 `Sleep` 单核 100% 空转 |
| `vfx_blur_mode` | `0` | Layer 14（可选）：背景菱形/判定线 16-Pass 模糊链减负（`0`=原画，`1`=折叠 `16→3`，`2`=折叠+隔帧） |
| `skip_idle_postprocess` | `1` | Layer 15（默认开，无损）：跳过强度为 0 的 5 类空闲 URP 后处理 Feature 入队 |
| `bepinex_compat_mode` | `auto` | BepInEx 协同模式（`auto` / `1` / `0`） |
| `bepinex_init_timeout_sec` | `180` | BepInEx 首次启动等待超时（秒） |
| `bepinex_post_window_grace_ms` | `1500` | 检测到 `UnityWndClass` 后的额外等待时间（ms） |
| `log_enabled` / `log_stats_interval_sec` | `1` / `10` | 启动与周期统计日志开关及输出间隔（秒） |
| `log_hitch_ms` | `0` | 可选单帧卡顿诊断阈值（ms，`0`=关闭，如 `20`） |

</details>

---

## 验证生效与日志排查

启动游戏并游玩一小段后，检查游戏目录下的 `infalsus_perf_fix.log`（BepInEx 版见 `BepInEx/LogOutput.log`），看到类似输出即表示全部生效：

```text
In Falsus Performance Patch v1.6.0 starting (hid.dll proxy)
[OK] Layer 7: reflected Scene handle layout (size=8 bytes)
[OK] Reflected enum CursorMode.Locked = 2
[OK] Reflected GameScene audio clock tracker: field=+0x1E8 (...) -> Layer 6 active
[OK] Reflected enum InputEventType.MousePosition = 6
[INFO] Layer 12: FMOD WASAPI audio device sync registered ... hooks (12A_sync=1, 12B_auto_follow=0, ...)
[READY] Installed and activated 44 optimization hooks. Init thread exiting (no init thread remains; async log worker is created only when logging is used).
```

*（默认独立版安装 44 个 Hook，全开可选层或 BepInEx 托管模式下最多 47 个；初始化线程会退出。启用日志后最多有 1 个受控异步日志线程，关闭时会等待它排空并停止。）*

- **FMOD >192 kHz 兼容日志**：当 ASIO 设备回报采样率高于 `192000 Hz` 时，日志会自动输出：
  `[FMOD compatibility] driver_index=0 reported_rate_hz=384000 game_rate_hz=192000 (capped at FMOD 192 kHz limit)`
- **可选 FMOD 初始化追踪**：排查音频驱动问题时，可在启动前设置环境变量 `INFALSUS_PERFPATCH_FMOD_TRACE=1`（默认关闭）。

---

## 为什么 100% 不影响原版判定？

1. **打歌输入流零篡改**：绝不合并、丢弃或延迟 `CursorMode.Locked` 下的任何 `MousePosition` 数据包，原始时间戳、位移、`FlickWindow.Clear()` 与 `EvaluateChart()` 与原版完全一致。
2. **绝不跳过整段视频**：Layer 7 仅在已识别的非启动/非标题视频中启用滞后丢帧并缩放超分 RT，所有过场与魔王曲 BGA 完整播放。
3. **销毁期清理严格后置**：Layer 6 与 Layer 8 仅在原版 `OnDestroy()` / `OnDisable()` 之后运行，绝不触碰活跃线程或正在渲染的纹理；若未来官方修复泄漏会自动变为无操作。
4. **材质关键字去重零画质差**：Layer 10 严格限定在 `GameScene::Update()` 内，所有未抵消的 `DisableKeyword` 在退出前 100% 落盘，并处理 `IsKeywordEnabled` 读一致、`set_shader` 与场景销毁清缓存。

---

## 技术文档、构建与卸载

- **通俗原理解析**：[docs/PLAIN_EXPLAINER.md](docs/PLAIN_EXPLAINER.md)
- **完整反汇编分析与架构文档**：[docs/TECHNICAL_ANALYSIS.md](docs/TECHNICAL_ANALYSIS.md)（[English](docs/TECHNICAL_ANALYSIS.en.md)）
- **更新日志**：[thunderstore/CHANGELOG.md](thunderstore/CHANGELOG.md)

<details>
<summary>展开查看：从源码构建 & 卸载方法</summary>

### 从源码构建（macOS / Linux，需 MinGW-w64 + CMake；BepInEx 版另需 .NET SDK）

```bash
# 1. 构建独立代理版（输出 build/hid.dll 与 dist/InFalsusPerfPatch.zip）
./scripts/build.sh

# 2. 构建 Thunderstore / BepInEx 6 包（输出 dist/InFalsusPerfPatch-Thunderstore.zip）
./scripts/build_thunderstore.sh

# 3. 运行全部 7 组主机 C++ 单元测试
for t in tests/test_*.cpp; do
  clang++ -std=c++17 -O2 -Wall -Wextra -Isrc "$t" -o "/tmp/$(basename "$t" .cpp)" && "/tmp/$(basename "$t" .cpp)"
done
```

### 卸载

- **独立版**：删除游戏目录下的 `hid.dll`（可选删除 `infalsus_perf_fix.ini` 与 `infalsus_perf_fix.log`）；Proton / CrossOver 用户移除 `hid` 的 DLL 覆盖（CrossOver 可直接运行 `./scripts/perfctl.sh disable`）。
- **BepInEx 版**：在 Gale / r2modman 中禁用或卸载 `InFalsusPerfPatch` 即可。

</details>

---

## 致谢与许可

- 本项目基于 **MIT License** 开源；Hook 引擎使用 [MinHook](https://github.com/TsudaKageyu/minhook)（BSD-2-Clause）。
- 感谢社区贡献者 **[@FR0Z3](https://github.com/FR0Z3)**（[PR #1](https://github.com/Nanagokyuu/InFalsusPerfPatch/pull/1)：FMOD >192 kHz ASIO 高采样率兼容与启动/标题视频 `skipOnDrop` 收窄）以及所有参与反馈与测试的玩家。
