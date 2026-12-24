# 《In Falsus》性能缺陷技术实证与反汇编分析报告

**语言 / Language**: 简体中文 | [English](TECHNICAL_ANALYSIS.en.md) | [通俗科普版（人话吐槽版）](PLAIN_EXPLAINER.md) | [返回 README](../README.md)

> 本文档提供对《In Falsus》（`v1.0.7b` / BuildID `26151514` 及 **`v1.5.0` / BuildID `27464125` 全量复核**）**十二项二进制性能与稳定性缺陷**（及 BongoCat / CrossOver 联动放大机制）的完整静态反汇编实证、等价 C#/C++ 语义还原、全二进制交叉引用（Xref）统计、零工具复现步骤与实机运行遥测。
>
> 为遵守合规边界，本文档不分发任何游戏二进制文件或完整反编译代码，仅摘录用于定位缺陷的最小诊断性 x86-64 汇编片段，并提供完全只读、零依赖的本地校验脚本 [`scripts/verify_bugs.py`](../scripts/verify_bugs.py)（支持自动识别 `v1.0.7b` 与 `v1.5.0`，双版本均 `12/12` 项一键核验），供任何人直接对照自己的正版 Steam 文件独立复核。

### 文档目录与十二大缺陷总览

| 编号 | 所属模块 | 缺陷摘要 | 核心定位（`GameAssembly.dll` RVA） | 对应补丁层 |
| :---: | :--- | :--- | :--- | :--- |
| **1** | 2.1 鼠标输入 | `InputManager.Update()` 反转 `!visible` 判断 + 空队列每帧回放（叠加 BongoCat 放大） | `0x4d8f7a` / `0x4d9000` / `0x4d8ae9` | Layer 2（默认开） |
| **2** | 2.1 鼠标输入 | 逐包执行 `Physics.SyncTransforms` + 3× `ScreenPointToRay` + `RaycastNonAlloc` | `0x4d8cab` / `0x4d8cdf` / `0x4d8d9d` | Layer 1（默认开） |
| **3** | 2.1 鼠标输入 | `OnInputSystemEvent` 逐包查 `Display` / `Screen` / 2× `Application.platform`（含死代码） | `0x4d6a86..0x4d70e6` | Layer 3（默认开） |
| **4** | 2.1 鼠标输入 | 菜单态 512 格 `RingBuffer<InputEvent>` 未合并连续 `MousePosition` | `0x4d911a` / `0x4d8b98` | Layer 4（默认开） |
| **5** | 2.1 鼠标输入 | 打歌态逐包刷写光标 `Transform` / `Component.transform` / `Material` 属性 | `0x676c21..0x676c76` / `0x6740d0` | Layer 5（默认开） |
| **6** | 2.2 线程/显存 | `GameScene::OnDestroy()` 遗漏停止 `+0x1e8` 1000 Hz 音频时钟线程与 FMOD 句柄 | `0x704540` / `0x43d590` / `0x43da50` | Layer 6（默认开） |
| **7** | 2.2 线程/显存 | 视频播放器与判定线 `RenderTexture` 仅 `Release()` 未 `Object.Destroy()`（0 处 `UnloadUnusedAssets`） | `0x6ac40a` / `0x6ad72b` / `0x475902` | Layer 8（默认开） |
| **8** | 2.3 视频/特效 | 魔王曲 2K (2560×1440) VP8 纯 CPU 软解视频 + 固定原尺寸 RT + 0 处 `skipOnDrop` | `0x6ad22a` / `0x6ad25f` / `0x46bc80` | Layer 7（A开 / B可选） |
| **9** | 2.3 视频/特效 | 全部 12 首魔王曲 `SpecialScene_*::Update()` 每帧先 `DisableKeyword` 再 `EnableKeyword`（最多 22 次/帧） | `0x5fe40c..0x67b6e6`（79 / 78 处） | Layer 10（默认开，无损） |
| **10** | 2.3 视频/特效 | 全游戏 0 次 Shader 预热 + 15 处自定义 RenderGraph Pass / 30 处全分辨率后处理纹理 | `0x21bdcd0` / `0x468e50` / `0x20708b0` | Layer 11（默认关，可选） |
| **11** | 2.4 音频系统 | `FMOD.System.getDriverInfo` 采样率未经 192 kHz 限幅直传音频时钟与 `setSoftwareFormat`（ASIO 罢工） | `0x442eec` → `0x442f08` → `0x442f8b` | Layer 9（192k 兼容默认开） |
| **12** | 2.4 音频系统 | FMOD 设备变更事件（`0x2003`）在 `_MGA` 被吞丢 + `setDriver` 全库单调用点 + 设置 UI 盲信 `PlayerPrefs` 脱节 | `0x443848` / `0x43fd97` / `0x6c3da0` | Layer 12（A默认开 / B可选） |

- [一、目标文件与二进制指纹](#一目标文件与二进制指纹chain-of-custody)
- [二、十二大二进制缺陷与平台机制反汇编实证](#二十二大二进制缺陷与平台机制反汇编实证)（[2.1 鼠标输入](#21-鼠标输入与桌面合成器链路缺陷-15--bongocat-叠加机制) · [2.2 线程与显存泄漏](#22-长时游玩线程与显存泄漏缺陷-67) · [2.3 魔王曲视频与特效](#23-魔王曲-2k-视频与局内特效管线缺陷-810) · [2.4 音频子系统](#24-音频子系统asio-192-khz-与-wasapi-播放设备切换缺陷缺陷-1112)）
- [三、零信任独立验证方法](#三零信任独立验证方法无需安装本补丁)
- [四、判定零改动边界说明](#四判定零改动边界说明)
- [五、代理入口选型（`hid.dll`）与 BepInEx 6 共存实证](#五代理入口选型hiddll与-bepinex-6-il2cpp-共存实证)
- [六、官方游戏 `v1.5.0`（Unity `6000.6.12f1` / Metadata `v108`）全量复核实证：`0 / 12` 修复](#六官方游戏-v150unity-6000612f1--metadata-v108全量复核实证0--12-修复)

---

## 一、目标文件与二进制指纹（Chain of Custody）

所有虚拟地址（VA）、相对虚拟地址（RVA）、机器码字节与交叉引用均基于以下未修改的官方 Steam 正版文件：

| 项目 | 值 |
| --- | --- |
| 游戏名称 / 版本 | **In Falsus** `v1.0.7b` |
| Steam App ID / Depot / BuildID | App `3971950` / Depot `3971951` / BuildID `26151514` |
| Depot Manifest ID | `5701068522419632017` |
| 引擎与后端 | Unity `6000.3.9f1`（IL2CPP x86-64 / PE32+） |
| `GameAssembly.dll` 大小 | `56,802,816` bytes |
| `GameAssembly.dll` SHA-256 | `0314adaedf482bb9c3d8d300b69e1fa47235aaf618033c03bd631ade567ab98f` |
| `UnityPlayer.dll` SHA-256 | `e957f46a61b444f8a6f9bc11b1fbcda5d0c81aaf24206b23f73093cf44a7d528` |
| `global-metadata.dat` SHA-256 | `6232b6f50ed7fa3962bb2f69203f05e4ac919aed1441a0c5c412b69a3749bbb0` |

### PE 节区地址换算（`ImageBase = 0x180000000`）

| 节区 | 虚拟地址 (RVA) | 虚拟大小 | 文件偏移 (Raw Offset) | 换算公式（RVA → 文件偏移） |
| --- | --- | --- | --- | --- |
| `.text` | `0x00001000` | `0x0040b3ac` | `0x00000400` | `file_off = rva - 0xC00` |
| `il2cpp` | `0x0040d000` | `0x021f992e` | `0x0040b800` | `file_off = rva - 0x1800` |

可使用任意反汇编器（IDA Pro / Ghidra / Binary Ninja / `x86_64-w64-mingw32-objdump -d -M intel`）直接跳转到下文列出的地址核对每一条指令。

---

## 二、十二大二进制缺陷与平台机制反汇编实证

### 2.1 鼠标输入与桌面合成器链路（缺陷 1–5 + BongoCat 叠加机制）

#### 缺陷 1：`InputManager.Update()` 末尾反转布尔条件 + 空队列每帧回放

- **函数**：`Game.Input.dll::ifapp.Game.Input.InputManager::Update()`
- **位置**：入口 `RVA 0x4d88f0`；空队列回放 `RVA 0x4d8a49..0x4d8ae9`；光标状态同步 `RVA 0x4d8f50..0x4d9019`
- **涉及原生目标**：
  - `UnityEngine.Cursor::get_visible` = `RVA 0x21eb2d0`
  - `UnityEngine.Cursor::get_lockState` = `RVA 0x21eb2a0`
  - `UnityEngine.Cursor::set_visible` = `RVA 0x21eb340`
  - `UnityEngine.Cursor::set_lockState` = `RVA 0x21eb300`

#### 原始 x86-64 汇编对照（Mode 0 正常逻辑 vs Mode 2 反转 Bug）

```asm
; 读取当前系统光标状态：bl = Cursor.visible, eax/edx = Cursor.lockState
1804d8f50: 33 c9                xor    ecx, ecx
1804d8f52: e8 79 23 d1 01       call   0x1821eb2d0          ; Cursor::get_visible() -> al
1804d8f57: 33 c9                xor    ecx, ecx
1804d8f59: 0f b6 d8             movzx  ebx, al              ; bl = visible (bool)
1804d8f5c: e8 3f 23 d1 01       call   0x1821eb2a0          ; Cursor::get_lockState() -> eax
1804d8f68: 8b d0                mov    edx, eax             ; edx = lockState (0=None, 1=Locked)

; --- 分支 A: CursorMode == 0 (Unlocked / 菜单态，逻辑正确) ---
1804d8f71: 83 39 00             cmp    DWORD PTR [rcx], 0x0
1804d8f74: 0f 85 76 00 00 00    jne    0x1804d8ff0
1804d8f7a: 84 db                test   bl, bl               ; if (!visible) -> 需要设为 visible=true
1804d8f7c: 74 04                je     0x1804d8f82          ; 机器码: 84 db 74 04
1804d8f7e: 85 c0                test   eax, eax             ; if (lockState != None)
1804d8f80: 74 6e                je     0x1804d8ff0          ; 均已满足 -> 跳过 setter
1804d8f82: 33 d2                xor    edx, edx
1804d8f84: b1 01                mov    cl, 0x1              ; visible = true
1804d8f86: e8 b5 23 d1 01       call   0x1821eb340          ; Cursor::set_visible(true)
1804d8f8b: 33 d2                xor    edx, edx
1804d8f8d: 33 c9                xor    ecx, ecx             ; lockState = None (0)
1804d8f8f: e8 6c 23 d1 01       call   0x1821eb300          ; Cursor::set_lockState(None)

; --- 分支 C: CursorMode == 2 (Locked / 打歌态，存在复制粘贴反转 Bug) ---
1804d8ffb: 83 39 02             cmp    DWORD PTR [rcx], 0x2
1804d8ffe: 75 94                jne    0x1804d8f94
1804d9000: 84 db                test   bl, bl               ; [BUG] 检查的是 visible == false !
1804d9002: 74 05                je     0x1804d9009          ; 机器码: 84 db 74 05 (应为 jne / 75 05)
1804d9004: 83 fa 01             cmp    edx, 0x1             ; 仅当 visible==true 且 lockState==Locked 时才跳过!
1804d9007: 74 8b                je     0x1804d8f94          ; return (skip)
1804d9009: 33 d2                xor    edx, edx
1804d900b: 33 c9                xor    ecx, ecx             ; visible = false
1804d900d: e8 2e 23 d1 01       call   0x1821eb340          ; Cursor::set_visible(false)
1804d9012: 33 d2                xor    edx, edx
1804d9014: b9 01 00 00 00       mov    ecx, 0x1             ; lockState = Locked (1)
1804d9019: e9 71 ff ff ff       jmp    0x1804d8f8f          ; -> Cursor::set_lockState(Locked)
```

同时，在 `InputManager.Update()` 开头（`0x4d8a49..0x4d8ae9`），当环形队列为空时，代码会自动复制一份 `lastMouseMoveEvent` 并置 `IsReplayed = true`（`1804d8ae9: c6 40 28 01` → `mov BYTE PTR [rax+0x28], 0x1`）压回队列，这导致 `[rbp+0x30]`（本帧是否处理过鼠标事件标志）恒为 `1`。因此**即便鼠标一动不动**，打歌期间每一帧都会进入 `0x4d9000` 并 100% 触发 `Cursor.set_visible(false)` 与 `Cursor.set_lockState(Locked)`。

#### C# 语义还原与建议修复

```csharp
// 当前二进制实际逻辑 (0x4d8ffb .. 0x4d9019)
if (cursorMode == CursorMode.Locked)
{
    if (!visible || lockState != CursorLockMode.Locked) // BUG: 应为 visible（不带 !）
    {
        Cursor.visible = false;
        Cursor.lockState = CursorLockMode.Locked;
    }
}

// 建议官方修复（仅删去 1 个字符 '!'）：
if (visible || lockState != CursorLockMode.Locked)
```

---

#### 缺陷 2：每个原始鼠标包串行执行 `Physics.SyncTransforms()` + 3 次 `ScreenPointToRay()` + `RaycastNonAlloc()`

- **函数**：`InputManager::Update()` 消费循环（`RVA 0x4d8c3f..0x4d8da2`）及 `InputManager::ProcessEventOnInputReceiver()`（`RVA 0x4d72e0..0x4d7980`）
- **全二进制 Xref 统计**：
  - `Physics::SyncTransforms` (`RVA 0x22ad300`)：整个 56 MB `GameAssembly.dll` 仅有 **1 处**直接调用 —— `RVA 0x4d8cab`。
  - `Physics::RaycastNonAlloc` (`RVA 0x22aba60`)：整个 `GameAssembly.dll` 仅有 **1 处**直接调用 —— `RVA 0x4d8d9d`。
  - `Camera::ScreenPointToRay` (`RVA 0x217f4f0`)：在 `Update` 消费循环中调用 1 次（`0x4d8cdf`），在 `ProcessEventOnInputReceiver` 的 4 个事件分支中各有 1 处（`0x4d7476`、`0x4d75ac`、`0x4d76a6`、`0x4d77e2`）；打歌期间 2 个注册接收器各触发 1 次，合计**每包精确 3 次**（实机日志中 `ScreenToRay / SyncTransforms = 5436 / 1812 = 3.000` 精确吻合）。

#### 原始 x86-64 汇编片段（`InputManager::Update` 的 `MousePosition` 分支）

```asm
; 外层 while (ringBuffer.HasData) 内层 for (i = 0; i < count; i++) 的 MousePosition 分支:
1804d8c5c: e8 df e2 cd 01       call   0x1821b6f40          ; Screen::get_width()
1804d8c71: e8 9a e1 cd 01       call   0x1821b6e10          ; Screen::get_height()
1804d8ca9: 33 c9                xor    ecx, ecx
1804d8cab: e8 50 46 dd 01       call   0x1822ad300          ; Physics::SyncTransforms()   <-- 全文件唯一调用点!
1804d8cb0: 48 8b 53 28          mov    rdx, QWORD PTR [rbx+0x28] ; mainCamera
...
1804d8cdf: e8 0c 68 ca 01       call   0x18217f4f0          ; Camera::ScreenPointToRay(pos)
...
1804d8d9d: e8 be 2c dd 01       call   0x1822aba60          ; Physics::RaycastNonAlloc(ray, hits, ...) <-- 全文件唯一调用点!
1804d8da2: 89 83 a8 00 00 00    mov    DWORD PTR [rbx+0xa8], eax ; this.raycastHitCount = count
```

**量化后果**：当使用 8000 Hz 鼠标、帧率 60 FPS 时，单帧队列内积压约 133 个原始 `MousePosition` 事件。循环会串行执行 **133 次全场景 PhysX Transform 同步 + 399 次射线构造 + 133 次物理射线检测**，迅速拉长单帧耗时，导致下一帧积压更多鼠标包，触发典型的帧率死亡螺旋。而打歌模式处于 `CursorMode.Locked`，界面没有可悬停 3D 按钮，且 `Gameplay.OnMouseMove`（`RVA 0x5f6180`）只读取 `MouseDelta` 与 `StopwatchTime`，完全不读取 `[rbx+0xa8]` 射线结果。

#### 建议官方修复

1. 菜单态下，`Physics.SyncTransforms()` 在一帧内只需执行 1 次（在消费循环外或脏标志控制），而非每包执行。
2. 当 `CursorLockMode == CursorMode.Locked`（打歌态）时，跳过 3D UI 射线检测与 `ScreenPointToRay` 构造。

---

#### 缺陷 3：`OnInputSystemEvent()` 高频回调中反复跨边界查询 Display / Screen / Platform

- **函数**：`InputManager::OnInputSystemEvent(InputEventPtr, InputDevice)`（`RVA 0x4d65c0..0x4d72d5`）
- **特征**：该函数挂接在 `UnityEngine.InputSystem` 的底层事件回调上，随 OS 原始鼠标回报率（125–8000 Hz）触发。

静态扫描该函数内部的直接调用点，确认包含 **12 处**跨托管/原生边界的查询：

| 调用指令 RVA | 目标方法 | 目标 RVA | 调用次数（方法内） | 性质 |
| --- | --- | --- | --- | --- |
| `0x4d6a86`, `0x4d6aa2`, `0x4d70b1`, `0x4d70cd` | `Display::get_main` | `0x21998e0` | 4 | 仅在显示器变化时改变 |
| `0x4d6a99`, `0x4d70c4` | `Display::get_systemWidth` | `0x2199b20` | 2 | 仅在分辨率变化时改变 |
| `0x4d6acb`, `0x4d70e6` | `Display::get_systemHeight` | `0x2199aa0` | 2 | 仅在分辨率变化时改变 |
| `0x4d6c0b` / `0x4d6c1e` | `Screen::get_width` / `get_height` | `0x21b6f40` / `0x21b6e10` | 2 | 仅在窗口尺寸变化时改变 |
| `0x4d6e4e`, `0x4d6e72` | `Application::get_platform` | `0x2178d70` | 2 | **整个进程生命周期恒定不变** |

在实机 10 秒游玩统计中（见第三节实测日志），仅这几个查询就被触发了 **13,450 次 `Display/Screen` + 2,578 次 `Application.platform`**（8000 Hz 下可达 **48,000+ 次/秒**）。

#### 为什么每包要查两次 `Application.platform`？（附：实锤死代码 macOS 滚轮反转 Bug）

反汇编 `0x4d6e25..0x4d6f12` 可以看到，这两次 `Application::get_platform` 位于所有鼠标事件都会经过的滚轮读取路径末尾——代码原本打算在 macOS 上反转自然滚轮方向，却同时踩了三个坑：

```asm
; 读取 Mouse.scroll 并归一化 (0x1821f4510 = Vector2::get_normalized)，将 scroll.y 拆到 xmm6
1804d6e31: 66 4c 0f 6e d0          movq   xmm10, rax
1804d6e3d: 41 0f 28 f2             movaps xmm6, xmm10
1804d6e41: 0f c6 f6 55             shufps xmm6, xmm6, 0x55              ; xmm6 = scroll.y

; 第 1 次查平台: RuntimePlatform.OSXEditor == 0
1804d6e4e: e8 1d 1f ca 01          call   0x182178d70                   ; Application::get_platform()
1804d6e53: 85 c0                   test   eax, eax                      ; 字节: 85 c0 74 25
1804d6e55: 74 25                   je     0x1804d6e7c                   ; if (platform == OSXEditor) -> 取反

; 第 2 次查平台: RuntimePlatform.OSXPlayer == 1（WindowsPlayer == 2 永远走完两次查询）
1804d6e72: e8 f9 1e ca 01          call   0x182178d70                   ; Application::get_platform()
1804d6e77: 83 f8 01                cmp    eax, 0x1                      ; 字节: 83 f8 01 75 0c
1804d6e7a: 75 0c                   jne    0x1804d6e88

; macOS 分支：将 scroll.y 取负存入 xmm9 (.rdata 0x2608470 = 0x80000000 符号位掩码)
1804d6e7c: 44 0f 28 ce             movaps xmm9, xmm6
1804d6e80: 44 0f 57 0d e8 15 13 02 xorps  xmm9, XMMWORD PTR [0x182608470] ; xmm9 = -scroll.y

; 用取负后的 xmm9 与 0.0f (.rdata 0x26093c0) 比较（-y != 0 与 y != 0 数学等价）
1804d6e88: 44 0f 2e 0d 30 25 13 02 ucomiss xmm9, DWORD PTR [0x1826093c0]
1804d6e92: 74 51                   je     0x1804d6ee5                   ; == 0 则直接跳转退栈

; 不为 0 时写入 RingBuffer (MouseScroll, type = 5)
1804d6ec6: f3 44 0f 11 53 18       movss  DWORD PTR [rbx+0x18], xmm10   ; event.x = scroll.x
1804d6ecc: f3 0f 11 73 1c          movss  DWORD PTR [rbx+0x1c], xmm6    ; [BUG] 写入的是未取负的 xmm6，而非 xmm9！
1804d6ed1: c7 43 10 05 00 00 00    mov    DWORD PTR [rbx+0x10], 0x5     ; event.type = 5 (MouseScroll)
...
; 函数尾声直接恢复被调用者保存的 xmm9，计算出的 -scroll.y 从头到尾未被写入任何地方
1804d6f12: 44 0f 28 8c 24 30 01 00 00 movaps xmm9, XMMWORD PTR [rsp+0x130]
```

还原为等价 C#：

```csharp
Vector2 scroll = mouse.scroll.ReadValueFromEvent(eventPtr).normalized;
float scrollY = (Application.platform == RuntimePlatform.OSXEditor ||
                 Application.platform == RuntimePlatform.OSXPlayer)
                ? -scroll.y
                : scroll.y;
if (scrollY != 0f)
{
    EnqueueScroll(scroll.x, scroll.y); // BUG: 传入了原始 scroll.y，未传入取负后的 scrollY
}
```

1. **未先判 `scroll.y != 0f`**：即使纯移动鼠标没有滚动滚轮，每个鼠标包仍会进入该分支；
2. **未用编译期宏**（`#if UNITY_EDITOR_OSX || UNITY_STANDALONE_OSX`），且本作仅发售 Windows 版（无论原生 Windows、Proton 还是 macOS CrossOver/虚拟机，运行时均返回 `WindowsPlayer == 2`），导致所有玩家命中率恒为 `0%`、每次都无法短路并必调两遍 `Application::get_platform()`——该 `true` 分支在现实中仅能在开发者的 macOS Unity 编辑器（`OSXEditor == 0`）中被触达；
3. **入队传错变量**：即便真在 `OSXEditor` 命中 `true`，取反结果 `xmm9` 也仅参与了与 `0.0f` 的比较，真正入队的是未取反的 `xmm6`（`scroll.y`），使整段平台判断与取反逻辑连在开发者本机上都是 100% 无效的死代码。

#### 建议官方修复

使用 `#if UNITY_EDITOR_OSX || UNITY_STANDALONE_OSX` 替换运行期平台检查（并修正入队参数为取反后的 `scrollY`，且先判断 `scroll.y != 0f`）；同时在窗口分辨率变化或每帧首部缓存 `Screen` / `Display` 尺寸，避免在 `OnInputSystemEvent` 内逐包查询。

---

#### 缺陷 4：菜单态未合包 + `RingBuffer<InputEvent>` 布局

- **位置**：`InputManager::.ctor`（`RVA 0x4d9090`）与 `InputManager::Update` 消费循环（`RVA 0x4d8b90`）

```asm
; InputManager::.ctor: 创建容量为 512 (0x200) 的 RingBuffer<InputEvent>
1804d911a: ba 00 02 00 00       mov    edx, 0x200           ; capacity = 512 (字节: ba 00 02 00 00)
1804d9125: e8 d6 73 ca 00       call   0x181180500          ; RingBuffer<InputEvent>::.ctor(512)
1804d912a: 48 89 5f 48          mov    QWORD PTR [rdi+0x48], rbx ; this.inputEventRingBuffer

; InputManager::Update: 按 48 字节步长遍历 InputEvent 数组 (i * 3 * 16 = i * 48)
1804d8b98: 4c 8d 3c 40          lea    r15, [rax+rax*2]     ; r15 = i * 3 (字节: 4c 8d 3c 40)
1804d8b9c: 49 c1 e7 04          shl    r15, 0x4             ; r15 = i * 48 (字节: 49 c1 e7 04)
```

在非锁光标的菜单界面，一帧内积压的所有 `MousePosition` 都会逐条派发给 `UIManager`，而 UI 悬停态在一帧中只需最终坐标。同时需要注意：`UIManager` 在点击/切页时会主动调用 `InputManager::ReplayLastMouseMove`（`RVA 0x4d80f0`，标志 `IsReplayed = 1`），因此在仅移动鼠标不多的菜单停留期，`coalesced menu` 统计为 `0` 而 `SyncTransforms` 仍有少量跳过属于正常现象。

---

#### 缺陷 5：打歌态逐包同步刷写光标 `Transform` 与 `Material` 属性

- **调用链**：`Gameplay::OnMouseMove`（`RVA 0x5f6180`）→ `SetGhostCursorPos`（`RVA 0x676b50`）与 `UpdateSkyCursorMat`（`RVA 0x6740d0`）

静态分析这两个热路径方法，确认单个原始鼠标包就会同步触发大量视觉属性写入：

1. **`SetGhostCursorPos`（`RVA 0x676b50..0x676ce0`）**：
   - `0x676bb7`、`0x676be0`：`Transform::get_localPosition`（`RVA 0x2236d50`）
   - `0x676c21`：`Transform::set_localPosition`（`RVA 0x2237ba0`，写入 `this+0x170`）
   - `0x676c41`：**紧接着调用** `Transform::get_position`（`RVA 0x22371f0`，读取刚刚写入的 `this+0x170` 世界坐标，用以计算 `this+0x1a8` 的局部坐标！）
   - `0x676c76`：`Transform::set_localPosition`（`RVA 0x2237ba0`，写入 `this+0x1a8`）
   > 注：此处 `0x676c21` → `0x676c41` 构成严格的**写后读（Read-After-Write）依赖**。这也是本补丁在 `v1.0.1` 中专门挂钩 `Transform::get_position` 并在存在挂起写入时执行单对象局部 Flush 的原因，确保次级光标零帧延迟。

2. **`UpdateSkyCursorMat`（`RVA 0x6740d0..0x674ee0`）**：
   - **4 次** `Material::SetTextureOffset(int, Vector2)`（`RVA 0x21b0f50`）：调用点 `0x6745ff`、`0x674634`、`0x674669`、`0x67469e`
     *(注：私有方法 `Material::SetTextureOffsetImpl` `RVA 0x21b0dd0` 已被 MSVC/IL2CPP 内联，全二进制 `0xE8` 调用数为 `0`)*
   - **4 次** `Material::SetFloat(int, float)`（`RVA 0x21af3c0`）：调用点 `0x6746de`、`0x67470a`、`0x674996`、`0x6749e0`
   - **2 次** `Material::set_color(Color)`（`RVA 0x21b27f0`）：调用点 `0x674c5b`、`0x674db9`（每次内部含 2 次原生 icall）

Unity 每帧只提交渲染一次画面。在单帧包含数十至上百个鼠标包时，除最后一个包之外的所有视觉写入都会立刻被后续包覆盖，纯属无效开销。实机 10 秒统计显示，批处理去重后可消除 **~15,500 次/10秒**（超过 **1,550 次/秒**）的冗余 Transform / Material 写入。

#### 建议官方修复

将光标位置与材质参数的视觉更新从逐包事件回调 `OnMouseMove` 移至 `LateUpdate()`（每帧执行一次），保留逐包逻辑仅用于输入采样与判定。

#### 补充说明：BongoCat 置顶悬浮窗放大机制
- BongoCat 挂全局 `WH_MOUSE_LL` 低级鼠标钩子并在游戏上方叠加透明置顶窗体（`WS_EX_TOPMOST | WS_EX_LAYERED`）实时重绘，会强制 Windows DWM 退出 Independent Flip / DirectFlip，使桌面合成器对高频光标/渲染提交更敏感。
- 移动幅度越大、速度越快 → 单帧内产生更多原始鼠标包 → 直接放大上述缺陷 1–5；同时 `InputManager` 外部仍存在额外 `Cursor::set_visible` 调用点（`StoryScene::_OvA` `0x542b67`、`StoryScene::_hP` `0x543fb4`、协程 `0x5676e5`），且 `Track::_BBA`（`0x673013`/`0x673047`）在打歌态每包仍调用 2 次 `Component::get_transform`（`0x21fa4f0`）。
- 因此补丁将 Layer 2 扩展为**全进程焦点感知去重**（`Application.isFocused` 切换时自动穿透 1 次防止光标脱同步），在 Layer 3 补充缓存 `Display.get_main()`（每包 4 次），并在 Layer 5 增加打歌帧内 `Component.get_transform()` 只读缓存。

---

### 2.2 长时游玩线程与显存泄漏（缺陷 6–7）

#### 缺陷 6：`GameScene::OnDestroy()` 遗漏释放 1000 Hz 音频时钟线程与 FMOD 句柄

这是导致**长时间游玩（1–3 小时）后整机越来越卡、录屏掉帧、内存持续上涨**的根本原因。反汇编证据由三段相互咬合的铁证构成：

#### 铁证 A：`GameScene::OnDestroy()` 清理了 7 个音频字段，唯独遗漏 `+0x1e8`

`Game.dll::ifapp.Game.Scenes.GameScene::OnDestroy()`（`RVA 0x704540..0x7047f1`）末尾的资源释放段完整如下：

```asm
; 释放 3 个托管音频组件 (调用 0x180447500)
180704720: 48 8b 8b 70 01 00 00 mov    rcx, QWORD PTR [rbx+0x170]
180704732: e8 c9 2d d4 ff       call   0x180447500
180704737: 48 8b 8b 80 01 00 00 mov    rcx, QWORD PTR [rbx+0x180]
180704749: e8 b2 2d d4 ff       call   0x180447500
18070474e: 48 8b 8b 78 01 00 00 mov    rcx, QWORD PTR [rbx+0x178]
180704760: e8 9b 2d d4 ff       call   0x180447500

; 释放 4 个底层音频流/句柄 (调用 0x18043cea0)
180704765: 48 8b 8b a0 01 00 00 mov    rcx, QWORD PTR [rbx+0x1a0]
180704773: e8 28 87 d3 ff       call   0x18043cea0
180704778: 48 8b 8b 90 01 00 00 mov    rcx, QWORD PTR [rbx+0x190]
180704786: e8 15 87 d3 ff       call   0x18043cea0
18070478b: 48 8b 8b b0 01 00 00 mov    rcx, QWORD PTR [rbx+0x1b0]
180704799: e8 02 87 d3 ff       call   0x18043cea0
18070479e: 48 8b 8b c0 01 00 00 mov    rcx, QWORD PTR [rbx+0x1c0]
1807047ac: e8 ef 86 d3 ff       call   0x18043cea0

; 随后仅清空静态引用并直接 ret —— 全函数从未读取过 [rbx+0x1e8] (AudioClockTracker)!
1807047e7: 48 8b 5c 24 30       mov    rbx, QWORD PTR [rsp+0x30]
1807047f1: c3                   ret
```

#### 铁证 B：官方自己写了释放函数 `0x43d590`，但全二进制仅在“场景内替换”时调用了 1 次

`Game.Audio.dll::_J._Dg` 的停止与释放方法（`RVA 0x43d590..0x43d5fd`）完整如下：

```asm
18043d590: 40 53                push   rbx
18043d592: 48 83 ec 20          sub    rsp, 0x20
18043d596: 48 8b d9             mov    rbx, rcx
18043d599: c6 41 28 00          mov    BYTE PTR [rcx+0x28], 0x0   ; this.isRunning = false
18043d59d: 48 8b 49 20          mov    rcx, QWORD PTR [rcx+0x20]  ; this.mre (ManualResetEventSlim)
18043d5ad: e8 6e 9d 52 01       call   0x181967320                ; mre.Set()
18043d5b2: 48 8b 4b 18          mov    rcx, QWORD PTR [rbx+0x18]  ; this.thread
18043d5bd: e8 de 1d 53 01       call   0x18196f3a0                ; thread.Join()
18043d5c2: 48 8b 7b 10          mov    rdi, QWORD PTR [rbx+0x10]  ; this.innerWrapper
18043d5c6: 48 c7 43 18 00 00 00 00 mov QWORD PTR [rbx+0x18], 0x0  ; this.thread = null
18043d5d3: 48 8b 4f 10          mov    rcx, QWORD PTR [rdi+0x10]  ; innerWrapper.audioHandle
18043d5de: e8 bd f8 ff ff       call   0x18043cea0                ; Dispose FMOD handle
18043d5f0: 48 c7 43 10 00 00 00 00 mov QWORD PTR [rbx+0x10], 0x0
18043d5fd: c3                   ret
```

对整个 56 MB `GameAssembly.dll` 做 `0xE8` 全量交叉引用扫描：
- 构造函数 `0x43d610` 有 **2 个**调用者：`0x709949`（初次进入 `GameScene` 启动）与 `0x70962c`（替换音频追踪器）。
- 停止/释放函数 `0x43d590` 全文件仅有 **1 个**调用者 —— `0x70960f`（在 `0x7095d0` 中覆盖 `this+0x1e8` 之前释放旧实例）。
- **`GameScene::OnDestroy()` 中没有任何对 `0x43d590` 的调用**。因此每完成、退出或重开一局曲目卸载 `GameScene` 时，最后一次创建的 `AudioClockTracker` 线程必然永远留在进程中。

#### 铁证 C：永不退出的 1000 Hz 后台循环与 GC 根锁死

构造函数 `0x43d610` 置 `this.isRunning = 1`（`0x43d693: c6 47 28 01`），将 `this` 绑定到 `ThreadStart` 委托并启动未命名后台线程（`0x43d7b2` → `0x43d7c8` → `0x43d7d6`）。工作循环（`RVA 0x43da50..0x43e033`）末尾如下：

```asm
; 常量加载 (0x43db2c): movsd xmm9, QWORD PTR [rip+0x21cb5db] (# 0x182609110 -> IEEE-754 double 1.0)
18043dfcc: 48 8b 4d 20          mov    rcx, QWORD PTR [rbp+0x20]  ; this.mre
18043dfdb: e8 d0 a4 52 01       call   0x1819684b0                ; mre.get_IsSet()
18043dfe2: 75 3b                jne    0x18043e01f                ; 若已 Set 则跳过 Wait
18043dfff: 41 0f 28 c1          movaps xmm0, xmm9                 ; 1.0 (ms)
18043e003: e8 c8 d5 4d 01       call   0x18191b5d0                ; TimeSpan::FromMilliseconds(1.0)
18043e01a: e8 11 98 52 01       call   0x181967830                ; mre.Wait(TimeSpan(1ms)) <-- 1000 Hz 自旋+超时等待!
18043e01f: 48 8b 4d 20          mov    rcx, QWORD PTR [rbp+0x20]
18043e02a: e8 f1 91 52 01       call   0x181967220                ; mre.Reset()
18043e02f: 80 7d 28 00          cmp    BYTE PTR [rbp+0x28], 0x0   ; while (this.isRunning)
18043e033: 0f 85 27 fb ff ff    jne    0x18043db60                ; 只要 isRunning 未清零，永不退出!
```

由于正在运行的线程栈与 `ThreadStart` 委托强引用了 `this`，GC 永远无法回收该追踪器及其嵌套 FMOD 句柄。每重开/游玩 1 次曲目就永久多 1 条 1000 Hz 空转线程（`ManualResetEventSlim.Wait` 在进入内核等待前还会执行短暂用户态 `SpinWait`）。实机连续游玩 2 小时 47 分钟（约 140 次开局/重开）后，进程内永久残留约 **140 条**僵尸线程，在 14 核 Apple M4 Pro 上测得系统 Load Average 飙升至 **`112.92`**、内核态 CPU **`38%`**、整机空闲仅 **`0.54%`**，内存由 2.4 GB 升至 3.8 GB。

#### 建议官方修复

在 `GameScene::OnDestroy()` 中补齐一行对 `+0x1e8` 的清理：

```csharp
this.audioClockTracker?.Dispose();
this.audioClockTracker = null;
```

---

#### 缺陷 7：`C2DVideoPlayer` / `GenericMeshVideoPlayer` / `JudgementLineMeshEffect` 只调用 `RenderTexture.Release()` 遗漏 `Object.Destroy()`

- **函数与位置**：
  - `Game.dll::ifapp.Game.UI.C2DVideoPlayer::OnDestroy()`：`RVA 0x6ac180..0x6ac4d4`（`RenderTexture::Release` 调用点 `0x6ac40a`）
  - `Game.dll::ifapp.Game.UI.GenericMeshVideoPlayer::OnDestroy()`：`RVA 0x6ad5d0..0x6ad7b2`（`RenderTexture::Release` 调用点 `0x6ad72b`）
  - `Game.dll::.JudgementLineMeshEffect::OnDisable()`：`RVA 0x475830..0x4759be`（3 次 `RenderTexture::Release` 调用点 `0x475902` / `0x475937` / `0x47596f`）
- **全二进制 Xref 审计**：
  - 全游戏共 **9 处** `RenderTexture::.ctor(RenderTextureDescriptor)`（`RVA 0x21dd030`）、**10 处** `RenderTexture::Release()`（`RVA 0x21dc1c0`）；
  - 全游戏 **`Resources::UnloadUnusedAssets()` 调用次数 = 0**（已被 IL2CPP 裁剪），**`GC::Collect()` 调用次数 = 0**；
  - 在 Unity 引擎中，`RenderTexture.Release()` 仅释放底层 GPU 纹理表面，**不会销毁原生 C++ `UnityEngine::RenderTexture` 对象本身**；上述 3 个组件调用 `Release()` 后直接将托管引用置 `null`，导致每次游玩歌曲（判定线特效 ×3 张 RT）与每次播放过场/BGA 视频均永久残留原生 `RenderTexture` 壳对象。

#### 原始 x86-64 汇编片段（三处典型漏销毁现场）

```asm
; --- (A) C2DVideoPlayer::OnDestroy (0x6ac3d2 .. 0x6ac413) ---
; 注意：克隆 Material (+0x38) 已在 0x6ac27f 通过销毁辅助 0x50e790 正常释放，但 RenderTexture (+0x30) 漏调 Destroy!
1806ac3d9: 48 8b 5f 30          mov    rbx, QWORD PTR [rdi+0x30]  ; rbx = this.renderTexture
1806ac3ef: 48 8b cb             mov    rcx, rbx
1806ac3f2: e8 99 18 b6 01       call   0x18220dc90                ; UnityEngine.Object::op_Implicit(rt)
1806ac3f7: 84 c0                test   al, al
1806ac3f9: 74 18                je     0x1806ac413
1806ac3fb: 48 8b 4f 30          mov    rcx, QWORD PTR [rdi+0x30]
1806ac40a: e8 b1 fd b2 01       call   0x1821dc1c0                ; RenderTexture::Release()
1806ac40f: 48 89 6f 30          mov    QWORD PTR [rdi+0x30], rbp  ; this.renderTexture = null (未调用 Object::Destroy!)

; --- (B) GenericMeshVideoPlayer::OnDestroy (0x6ad6f9 .. 0x6ad738) ---
1806ad6f9: 48 8b 7b 40          mov    rdi, QWORD PTR [rbx+0x40]  ; rdi = this.renderTexture
1806ad713: e8 78 05 b6 01       call   0x18220dc90                ; Object::op_Implicit(rt)
1806ad71a: 74 1c                je     0x1806ad738
1806ad71c: 48 8b 4b 40          mov    rcx, QWORD PTR [rbx+0x40]
1806ad72b: e8 90 ea b2 01       call   0x1821dc1c0                ; RenderTexture::Release()
1806ad730: 48 c7 43 40 00 00 00 00 mov QWORD PTR [rbx+0x40], 0x0  ; this.renderTexture = null (未调用 Object::Destroy!)

; --- (C) JudgementLineMeshEffect::OnDisable (0x4758eb .. 0x475974，每首歌退出/重开必触发 3 次) ---
1804758eb: e8 70 d3 b4 01       call   0x181fc2c60                ; RTHandle::Release(rtHandle1)
1804758f4: 48 89 bb 90 00 00 00 mov    QWORD PTR [rbx+0x90], rdi  ; rtHandle1 = null
180475902: e8 b9 68 d6 01       call   0x1821dc1c0                ; rt1.Release() (来自 [rbx+0x78])
180475907: 48 89 7b 78          mov    QWORD PTR [rbx+0x78], rdi  ; rt1 = null (未调用 Object::Destroy!)
; ... [rbx+0x80] (0x475937) 与 [rbx+0x88] (0x47596f) 为完全相同的 Release()+置空 模式
```

#### 等价 C# 语义还原与建议官方修复

```csharp
// 当前二进制实际逻辑（三处组件模式一致）
if (this.renderTexture)
{
    this.renderTexture.Release();
    this.renderTexture = null; // BUG: 缺少 Object.Destroy，原生 RenderTexture 对象持续堆积
}

// 建议官方修复：
if (this.renderTexture)
{
    this.renderTexture.Release();
    UnityEngine.Object.Destroy(this.renderTexture);
    this.renderTexture = null;
}
```

---

### 2.3 魔王曲 2K 视频与局内特效管线（缺陷 8–10）

> **重要区分**：「魔王曲 CG 卡（过场视频）」源于缺陷 8 的 `2560×1440` VP8 纯 CPU 软解视频，而「魔王曲特效卡（局内演出特效）」源于缺陷 9 & 缺陷 10 两项独立的局内着色器/渲染管线问题。

#### 缺陷 8：魔王曲 2K（2560×1440）VP8 纯 CPU 软解视频 + 固定原生尺寸 `RenderTexture` + 高清全分辨率模糊

- **资源与函数位置**：
  - Addressables 资产目录 `infalsus_Data/StreamingAssets/aa/StandaloneWindows64/*.bundle`（11 个魔王曲 `*-BGAIntro.webm` Bundle，单包 **`145.6 MB – 169.9 MB`**，合计 **`1.72 GB`**）；
  - `Game.dll::ifapp.Game.UI.C2DVideoPlayer::_ne`（`RVA 0x6acf50..0x6ad379`，RT 创建于 `0x6ad22a`）与 `GenericMeshVideoPlayer::_Te`（`RVA 0x6ad990..0x6ade5e`，RT 创建于 `0x6adca8`）；
  - `Game.Common.Rendering.dll::ifapp.Game.Common.Rendering.RuntimeRendererFeaturesAccess::SetBlur`（`RVA 0x46bc80..0x46bcd7`）。
- **二进制与资产实证**：
  - 读取超大 Bundle（如 `d07f889a...bundle` `Zetta-BGAIntro.webm` `169.9 MB`、`a6e2187e...bundle` `PhylaXron-BGAIntro.webm` `166.7 MB`）内嵌 WebM EBML 头，确认全部采用 **`V_VP8`** 编码、`PixelWidth = 2560`、`PixelHeight = 1440`（部分带 Alpha 通道）。
  - Unity Windows / Wine 对 WebM VP8 **无 GPU 硬件加速，100% 走 `UnityPlayer.dll` 内置 `libvpx` CPU 软解**，每帧需将 `2560×1440 RGBA`（~14.7 MB/帧）上传至 GPU。
  - 全游戏 **`VideoPlayer::set_skipOnDrop` 调用次数 = 0**；即使玩家屏幕仅为 1080p 或 720p，`C2DVideoPlayer` / `GenericMeshVideoPlayer` 仍固定按 2560×1440 分配目标 `RenderTexture`。
  - 这同时完美解释了社区两极分化反馈：高配桌面 CPU 软解 1440p VP8 无压力（“从未遇过魔王曲 CG 卡顿”），而轻薄本、核显设备及 macOS CrossOver（Rosetta 2 转译 `libvpx`）会瞬间掉帧。
  - 此外，核查 `Game.Common.Rendering.dll` 全部 5 个 URP `ScriptableRendererFeature`（`Blur`、`AnalogGlitch`、`ChromaticAberration`、`Crt`、`GlassEffect`）确认它们在强度为 `0` 时均正确提前返回；但在魔王曲激活 `Blur` 且 `IsHigherResolution == true` 时，`BlurRenderPass` 会走全分辨率水平/垂直模糊分支。

#### 原始 x86-64 汇编片段（视频 RT 分配与 `SetBlur` 控制）

```asm
; --- (A) C2DVideoPlayer::_ne (0x6ad1fa .. 0x6ad263)：按视频原生 2560x1440 创建 RT 并绑定 VideoPlayer ---
1806ad1fa: e8 61 d9 c5 ff       call   0x18030ab60                ; new RenderTexture(...)
1806ad22a: e8 01 fe b2 01       call   0x1821dd030                ; RenderTexture::.ctor(desc) (原生 2560x1440)
1806ad24c: 48 89 6f 30          mov    QWORD PTR [rdi+0x30], rbp  ; this.renderTexture = rt
1806ad25c: 48 8b d5             mov    rdx, rbp
1806ad25f: e8 dc 73 f1 01       call   0x1825c4640                ; videoPlayer.set_targetTexture(rt)
; ... 0x6ad31f: call 0x1825c0150 -> videoPlayer.Prepare()（全程未设置 skipOnDrop 或按屏幕封顶分辨率）

; --- (B) RuntimeRendererFeaturesAccess::SetBlur (0x46bc80 .. 0x46bcd7) ---
; rcx = this, edx = layerIndex, xmm2 = blurAmount, r9b = isHigherResolution
18046bc96: 49 8b 44 c0 20       mov    rax, QWORD PTR [r8+rax*8+0x20] ; blurRendererFeature[layerIndex]
18046bca0: 48 8b 40 20          mov    rax, QWORD PTR [rax+0x20]      ; feature.settings (BlurSettings)
18046bca9: f3 0f 11 50 10       movss  DWORD PTR [rax+0x10], xmm2     ; settings.BlurAmount = blurAmount
18046bccf: 44 88 48 14          mov    BYTE PTR [rax+0x14], r9b       ; settings.IsHigherResolution = isHigherResolution
18046bcd7: c3                   ret
```

#### 等价 C# 语义还原与补丁无损策略（Layer 7）

```csharp
// 当前二进制实际逻辑
var rt = new RenderTexture(clipDesc); // 恒为 2560x1440，无视玩家 1080p/720p 窗口
this.renderTexture = rt;
this.videoPlayer.targetTexture = rt;
this.videoPlayer.Prepare();

// Layer 7A（默认开启，绝不跳过视频）：
// 1. 在 VideoPlayer.Prepare / Play 前检查播放器所属场景与 VideoClip 名称：
//    - 静态扫描全二进制证实 VideoPlayer::set_url 调用数为 0，全部视频均走 VideoPlayer.clip（set_clip 紧邻 Prepare 之前）；
//    - GameObject::get_scene(0) (0x2205820) 通过 EAX 返回 4 字节 SceneHandle，Scene::get_name(0) (0x222fd30) 读取场景名；
//    - 对 StartUpScene、TitleScene、标题背景 Main-Title-Bg-V3-Loop 及无法识别的场景/片段保留原版 skipOnDrop（避免切窗回标题背景掉帧）；
//    - 对魔王曲过场 CG 等其他已识别视频启用 videoPlayer.skipOnDrop = true。
// 2. 在 VideoPlayer.set_targetTexture(rt) 前，若 rt 宽高超出当前 Screen.width x Screen.height（或可选 video_rt_max_height）：
//      rt.Release();
//      rt.width  = cappedWidth;   // 等比缩放并对齐偶数（如 2560x1440 -> 1920x1080，显存带宽直降 44%）
//      rt.height = cappedHeight;
// Layer 7B（默认关闭，低配/CrossOver 可选）：
//    SetBlur(layer, amount, /*isHigherResolution=*/false) -> 改走游戏自带的 Down One / Down Two 降采样模糊路径
```

---

#### 缺陷 9：全部 12 首魔王曲 `SpecialScene_*::Update()` 每帧对同一材质先全量 `DisableKeyword` 再立刻 `EnableKeyword`

- **调用链**：`GameScene::Update()`（`RVA 0x705c60` → `0x705dee`）→ `Gameplay::Update()`（`RVA 0x5f9490` → `0x5f98bd: call [rax+0x188]`）→ 12 套魔王曲控制器 `SpecialScene_*::Update()`（`Chronophobia`, `CodeLeviathan`, `ColdSea`, `EnigmaV2`, `Kiretsu`, `Kuukaku`, `LatentDuality`, `Memoire`, `Phylaxron`, `Tactom`, `Tokonagi`, `Zetta`，`RVA 0x5fe40c..0x67b6e6`）。
- **涉及原生目标**：
  - `UnityEngine.Material::DisableKeyword(in LocalKeyword)` = `RVA 0x21a7930`（icall `UnityEngine.Material::DisableLocalKeyword_Injected`）
  - `UnityEngine.Material::EnableKeyword(in LocalKeyword)` = `RVA 0x21a7d00`（icall `UnityEngine.Material::EnableLocalKeyword_Injected`）
  - `UnityEngine.Rendering.LocalKeyword` 实测布局为 24 字节：`+0x00 m_SpaceInfo (IntPtr)`、`+0x08 m_Name (Il2CppString*)`、`+0x10 m_Index (uint32)`。

#### 原始 x86-64 反汇编（以 `SpecialScene_1::Update` `0x5fe4dd..0x5fe576` 为例，其余 11 首完全一致）

```asm
; 每帧先无条件禁用全部特效 Keyword（3~11 次），5 条指令后只要权重 > 0 又立刻重新启用！
1805fe4dd: 48 8d 93 b0 00 00 00  lea    rdx, [rbx+0xb0]          ; in LocalKeyword (如 USE_BLUR / USE_GLITCH)
1805fe4e4: 45 33 c0              xor    r8d, r8d
1805fe4e7: e8 44 94 ba 01        call   0x1821a7930              ; [BUG] Material::DisableKeyword(kw) 每帧无条件先关
1805fe4ec: 48 8b 43 48           mov    rax, QWORD PTR [rbx+0x48]
1805fe4f9: f3 0f 10 40 10        movss  xmm0, DWORD PTR [rax+0x10] ; weight = curve.CurrentValue
1805fe4fe: 0f 57 ff              xorps  xmm7, xmm7
1805fe501: 0f 2f c7              comiss xmm0, xmm7               ; if (weight > 0.0f)
1805fe504: 76 75                 jbe    0x1805fe57b
1805fe516: 48 8d 93 b0 00 00 00  lea    rdx, [rbx+0xb0]
1805fe520: e8 db 97 ba 01        call   0x1821a7d00              ; [BUG] 5 条指令后同一帧立刻重新 EnableKeyword(kw)!
1805fe576: e8 45 0e bb 01        call   0x1821af3c0              ; Material::SetFloat(propId, weight)
```

全二进制 Xref 统计证实：全游戏全部 **79 处** `DisableKeyword(in LocalKeyword)` 与 **78 处** `EnableKeyword(in LocalKeyword)` 均集中在上述 12 个魔王曲 `Update()` 中，逐曲次数分别为：
- `DisableKeyword`：`[3, 4, 11, 8, 11, 6, 3, 6, 7, 10, 6, 4]`（合计 **79**）
- `EnableKeyword`：`[3, 4, 11, 8, 11, 5, 3, 6, 7, 10, 6, 4]`（合计 **78**）
- 在 `SpecialScene_3` / `SpecialScene_5` 等重特效曲目中，即使特效持续稳定不变，每帧仍会对同一 `Material` 执行最多 **`11 + 11 = 22` 次** `ON → OFF → ON` 关键字状态翻转，反复击穿原生 `Material::m_ShaderKeywords` 缓存与 Shader SubProgram / PSO 查找表。

#### 等价 C# 逻辑与官方修复建议

```csharp
// 当前逻辑（12 个 SpecialScene_*.Update() 每帧反复执行）：
bgMat.DisableKeyword(kwBlur);      // ON -> OFF
bgMat.DisableKeyword(kwGlitch);    // ON -> OFF
// ... 最多 11 次 DisableKeyword ...
if (blurWeight > 0f) {
    bgMat.EnableKeyword(kwBlur);   // 5 条指令后 OFF -> ON!
    bgMat.SetFloat(idBlur, blurWeight);
}

// 官方修复建议（改用状态差量判断，稳态帧 0 次关键字变更）：
bool wantBlur = blurWeight > 0f;
if (wantBlur != _prevBlurEnabled) {
    bgMat.SetKeyword(kwBlur, wantBlur);
    _prevBlurEnabled = wantBlur;
}
```

- **本补丁 Layer 10 方案（默认开启，100% 无损）**：Hook `GameScene::Update()` 作为事务边界，配合 `Material.DisableKeyword` / `EnableKeyword` / `SetKeyword` / `IsKeywordEnabled` / `set_shader` 状态机（`src/material_keyword_guard.h`）。`DisableKeyword` 在 `GameScene::Update()` 内延迟至退出前统一 Flush；若紧接着收到同一关键字的 `EnableKeyword` 且已知状态为 `Enabled`，双双直接抵消（**0 次原生调用**），并将未配对的 `DisableKeyword` 在 `LateUpdate()` 与渲染开始前 100% 落盘；初始 `Unknown` 状态永不静默吞掉 `EnableKeyword`，`GameScene::OnDestroy()` 自动清空状态表防止跨曲目地址复用。

---

#### 缺陷 10：全游戏 0 次 Shader 预热 + 多套全分辨率 URP RenderGraph 后处理叠加

- **零 Shader 预热实证**：全二进制 `0xE8` 扫描证实：
  - `UnityEngine.Shader::WarmupAllShaders()`（`RVA 0x21bdcd0`）：全局调用数 = **`0`**；
  - `UnityEngine.ShaderVariantCollection::WarmUp()`（`RVA 0x22133d0` / `0x221343a`）：全局调用数 = **`0`**。
  - 当玩家**首次**进入某首拥有 3–11 个局部 Shader Keyword 的魔王曲、时间轴第一次命中新关键字组合或叠加 `Glass` / `Blur` / `AnalogGlitch` / `Crt` 时，D3D11 / DXVK / D3DMetal 会在渲染线程同步编译新的 Shader Variant / GPU PSO，引发几十至数百毫秒的瞬间卡顿。
  - *注（设计权衡）*：本补丁**不会**盲目在启动时调用 `Shader.WarmupAllShaders()`（否则会把全游戏未使用的上千变体全部编译，拖慢首次启动 15–60 秒并暴涨显存）；建议官方在构建期收集各魔王曲时间轴实际命中的 `ShaderVariantCollection` 并在选曲/过场加载阶段按曲目异步预热。
- **全分辨率多 Pass URP RenderGraph 叠加实证**：
  - `Hub::AddRenderGraph`（`RVA 0x468e50`）全局共 **15 处**注册点：12 首魔王曲（在 `RenderPassEvent = 600 / AfterRenderingPostProcessing` 注册全分辨率 `_SpecialScene_*_TempRT` + Apply & CopyBack **双全屏 Blit**），叠加 `JudgementLineMeshEffect`（`0x4763d2`，8 个 Pass + 4 张模糊 RT）、`BackgroundDiamond`（`0x471350`，5 个 Pass + 4 张模糊 RT）与 `LatentDualityBackgroundV1`；
  - `UniversalRenderer::CreateRenderGraphTexture(RenderGraph, RenderTextureDescriptor, string, ...)`（`RVA 0x20708b0`）在 `Game` 与 `Game.Common.Rendering` 中共 **30 处**调用点（其中 `BlurRenderPass` 独占 6 处）。

#### 原始 x86-64 反汇编（`SpecialScene_1` 全屏 RenderGraph Pass `0x603625..0x603717`）

```asm
; SpecialScene_1 RenderGraph 回调：按完整相机分辨率分配 _SpecialScene_Chronophobia_TempRT 并执行 2 次全屏 Blit
180603625: e8 a6 7f a7 01        call   0x18207b5d0              ; resourceData.activeColorTexture
180603663: e8 78 ed be 01        call   0x1821f23e0              ; desc.depthBufferBits = 0 (保持 100% 相机宽高!)
180603690: 4c 8b 0d 09 f8 bb 02  mov    r9, [rip+0x2bbf809]      ; name = "_SpecialScene_Chronophobia_TempRT"
1806036cb: e8 e0 d1 a6 01        call   0x1820708b0              ; UniversalRenderer::CreateRenderGraphTexture(...)
1806036f1: e8 da be ff ff        call   0x1805ff5d0              ; Pass 1: Blit activeColor -> _SpecialScene_*_TempRT (Boss Shader)
180603717: e8 54 00 00 00        call   0x180603770              ; Pass 2: Blit _SpecialScene_*_TempRT -> activeColor (CopyBack)
```

- **本补丁 Layer 11 方案（默认关闭 = `100`，核显 / CrossOver 可选）**：Hook `UniversalRenderer::CreateRenderGraphTexture`（动态反射 `RenderTextureDescriptor` 大小与 `width`/`height` 偏移，零硬编码），通过严格前缀白名单仅对 `_SpecialScene_*` / `_BlurHighQualityTemp`（`boss_vfx_rt_scale`）与 `_JudgementLine_*` / `_BackgroundDiamond_*`（`judgement_vfx_rt_scale`）提供可选分辨率缩放（如 `75` 或 `50`），永不触碰相机颜色、深度、阴影与 UI 纹理。

---

### 2.4 音频子系统：ASIO >192 kHz 与 WASAPI 播放设备切换缺陷（缺陷 11–12）

#### 缺陷 11：`FMOD.System.getDriverInfo` 采样率未做 192 kHz 限幅，直接传入音频时钟与 `setSoftwareFormat`（ASIO 高采样率罢工）

> 感谢社区贡献者 **[@FR0Z3](https://github.com/FR0Z3)** 在 [PR #1](https://github.com/Nanagokyuu/InFalsusPerfPatch/pull/1) 中发现并通过 384 kHz ASIO 设备（Fosi K7）实机定位该缺陷。

- **全二进制 Xref 实证**：
  - `FMOD.System::getDriverInfo(7)`（`RVA 0x43b6e0`，全类唯一重载）全局仅 2 处 `0xE8` 调用：`0x44271c`（设备枚举）与 `0x442eec`（音频核心初始化）；
  - `FMOD.System::setSoftwareFormat(3)`（`RVA 0x43c050`）全二进制**唯一**调用点为 `0x442f8b`。
- **根因**：FMOD Core 的 `FMOD_System_SetSoftwareFormat` 规定合法软件混音采样率上限为 **`192000 Hz`**（超出即返回 `FMOD_ERR_INVALID_PARAM`）。当玩家在 ASIO 模式下连接 352.8 / 384 / 768 kHz DAC 时，游戏将 `getDriverInfo` 写入静态字段 `[static+0xC8]` 的原始采样率**未经任何钳制**，先用于计算音频时钟换算常数（`+0xD0`、`+0xD8`），再直接传给 `setSoftwareFormat`，导致音频初始化失败甚至主线程卡死/启动失败。

#### 原始 x86-64 反汇编（FMOD 采样率初始化 `0x442eec..0x442f94`、DSP 缓冲与原生时钟外推）

```asm
; --- (A) FMOD 采样率初始化：未做 192000 Hz 限幅即用于时钟换算并直传 setSoftwareFormat ---
180442eec: e8 ef 87 ff ff          call   0x18043b6e0                ; FMOD.System::getDriverInfo(..., out [static+0xC8], ...)
180442ef5: e8 56 18 00 00          call   0x180444750                ; CheckResult(res)
180442f08: 8b 99 c8 00 00 00       mov    ebx, DWORD PTR [rcx+0xc8]  ; ebx = 未限幅 sampleRate (如 384000)
180442f10: e8 ab 68 09 00          call   0x1804d97c0                ; Stopwatch.Frequency
180442f25: f2 0f 5e c8             divsd  xmm1, xmm0                 ; [static+0xD0] = (double)sampleRate / StopwatchFreq
180442f59: f2 0f 59 c6             mulsd  xmm0, xmm6                 ; [static+0xD8] = (double)sampleRate * 0.001
180442f85: 8b 92 c8 00 00 00       mov    edx, DWORD PTR [rdx+0xc8]  ; edx = 未限幅 sampleRate (如 384000)
180442f8b: e8 c0 90 ff ff          call   0x18043c050                ; [BUG] FMOD.System::setSoftwareFormat(rate, 0, 2) -> ERR_INVALID_PARAM!
180442f94: e8 b7 17 00 00          call   0x180444750                ; CheckResult(res)

; --- (B) Game.Audio FMOD 默认 DSP Buffer 初始化 (0x443236 .. 0x44339d) ---
180443236: c7 44 24 50 00 01 00 00 mov DWORD PTR [rsp+0x50], 0x100   ; 默认 bufferLength = 256 samples
18044323e: c7 84 24 88 00 00 00 03 mov DWORD PTR [rsp+0x88], 0x3     ; 默认 numBuffers   = 3 (~16ms 总缓冲)
180443398: e8 93 89 ff ff          call 0x18043bd30                  ; FMOD.System::setDSPBufferSize(len, num)

; --- (C) ifapp_fmod_native.dll!ifapp_fmod_clock_tracking_try_get_calculated (0x1800021a0 .. 0x180002202) ---
1800021a0: 8b 05 be 9a 01 00       mov    eax, DWORD PTR [rip+0x19abe] ; 读取 Seqlock 序号
1800021a7: a8 01                   test   al, 0x1                      ; 写入中则自旋重试
1800021ac: 48 8b 1d c5 9a 01 00    mov    rbx, QWORD PTR [rip+0x19ac5] ; lastDspSamples (由 FMOD DSP 回调写入)
1800021b3: 48 8b 15 c6 9a 01 00    mov    rdx, QWORD PTR [rip+0x19ac6] ; lastQpcTicks
1800021eb: 48 2b ea                sub    rbp, rdx                     ; deltaTicks = nowQpc - lastQpcTicks
1800021f7: e8 44 fd ff ff          call   0x180001f40                  ; TicksToSamples(deltaTicks, sampleRate)
1800021fc: 48 03 c3                add    rax, rbx                     ; calculatedSamples = lastDspSamples + delta
1800021ff: 49 89 06                mov    QWORD PTR [r14], rax         ; 与 Unity 渲染帧率完全解耦!
```

#### 等价 C# 语义还原与为什么必须在 `getDriverInfo` 源头限幅

```csharp
// 当前二进制实际逻辑
fmodSystem.getDriverInfo(driverId, out name, 256, out guid, out s_SampleRate, out mode, out channels);
// BUG: 若 s_SampleRate == 384000，则以下两步全部基于超限值，紧接着 setSoftwareFormat 报 ERR_INVALID_PARAM
s_SamplesPerTick = (double)s_SampleRate / Stopwatch.Frequency;  // [static+0xD0]
s_SamplesPerMs   = (double)s_SampleRate * 0.001;                // [static+0xD8]
fmodSystem.setSoftwareFormat(s_SampleRate, SPEAKERMODE.DEFAULT, 2);

// 正确修复（本补丁 Layer 9 在 getDriverInfo 成功返回后执行）：
// 必须在写入 s_SampleRate 之前就限幅为 192000 Hz——若仅在 setSoftwareFormat 限幅，
// 混音器运行在 192 kHz 而音频时钟系数仍按 384 kHz 计算，会直接导致 2 倍音画判定错位！
if (result == FMOD.RESULT.OK && rate > 192000) rate = 192000;
```

- **附：macOS CrossOver 逐局延迟漂移机理**：正因为 `ifapp_fmod_native.dll`（上方片段 C）用硬件 QPC 外推音频时钟、完全独立于 Unity 渲染帧率，原版每局通过缺陷 6（1000 Hz 僵尸线程）与缺陷 7（未销毁 `RenderTexture`）累积的渲染排队延迟只会拖慢画面而不卡音乐，最终表现为每打一首音画错位增加 +80~90 ms。Layer 6 + Layer 8 从根源消除该漂移；Layer 9 另提供默认关闭的 DSP 缓冲调节开关与 `INFALSUS_PERFPATCH_FMOD_TRACE=1` 诊断模式。

---

#### 缺陷 12：WASAPI 播放设备切换三连环缺陷（事件在 `_MGA` 被丢弃、`setDriver` 全库单调用点、设置 UI 盲信 `PlayerPrefs` 脱节）

- **排除 Unity 引擎因素**：全二进制扫描证实 `Game.dll` 与 `Game.Audio.dll` 对 `UnityEngine.AudioSettings` / `UnityEngine.AudioListener` 的调用次数均为 **`0`**。本作完全绕过 Unity 内置音频，直接使用自研 `Game.Audio.dll!_J._IF` + `ifapp_fmod_native.dll` 封装 FMOD Core（`fmodstudio.dll`）。
- **三连环静态铁证**：
  1. **#12A（写死物理设备 GUID、无“跟随系统默认”）**：`StartUpScene::Start`（`0x6afa00..0x6afbdc`）与 `UiSettingAudioPanel::_FK`（`0x6b62b0..0x6b6585`）将具体物理设备的 36 字符 GUID 写入 `PlayerPrefs["audio_device"]`（配合 `"audio_device_output_type"` `0=WASAPI / 1=ASIO` 与 `"audio_device_buffer_size"`）；`_J._IF::_kGA`（`0x4424a0..0x442927`）仅枚举物理硬件与末尾 `FMOD_OUTPUTTYPE_NOSOUND`，无“系统默认”选项。
  2. **#12B（直接引发【情况一】：切换 Windows 默认设备游戏无反应）**：`_J._IF::_lGA`（`0x443848..0x443851`）向 FMOD 注册原生回调掩码 **`0x2063`**（`DEVICELISTCHANGED 0x1 | DEVICELOST 0x2 | PREMIX 0x20 | POSTMIX 0x40 | DEVICEREINITIALIZE 0x2000`），`ifapp_fmod_native.dll`（`0x1800014bf..0x18000151d`）将 `0x2003` 事件入队（`ev.kind = 1`）；但托管消费函数 `_J._IF::_MGA`（`0x43fd97..0x43fe79`）只执行 `Volatile.Write(ref _devicesDirty, true)` 即丢弃事件，且全二进制 **`FMOD.System::setDriver`（`0x43bdd0`）仅有 1 处调用点**（`0x442e6a`，初始化路径）。
  3. **#12C（直接引发【情况二】：UI 显示“耳机”实际从扬声器出声，须先切扬声器再切耳机）**：`UiSettingAudioPanel::_oE`（`0x6b8c88..0x6b8d52`）仅读取 `PlayerPrefs["audio_device"]` 高亮下拉框而不查 FMOD 实际输出；下拉框点击回调 `_yA::_iK`（`0x6c3da0..0x6c3db5`）直接比较 `pickedGuidStr != PlayerPrefs.GetString("audio_device")`，当 FMOD 底层因耳机断连/休眠自动回退到扬声器但 `PlayerPrefs` 仍留存耳机 GUID 时，直接点击“耳机”会被短路跳过 `_FK()`。

#### 原始 x86-64 反汇编（`_lGA` 注册回调、`_MGA` 吞丢事件、`_yA::_iK` 点击短路）

```asm
; --- (A) _J._IF::_lGA (0x443848..0x443856): 注册 0x2063 掩码的系统回调 ---
180443848: 41 b8 63 20 00 00       mov    r8d, 0x2063               ; DEVICELISTCHANGED|DEVICELOST|PREMIX|POSTMIX|DEVICEREINITIALIZE
180443851: e8 8a 84 ff ff          call   0x18043bce0               ; FMOD.System::setCallbackRaw

; --- (B) _J._IF::_MGA (0x43fd97..0x43fe79): 收到 0x2003 事件仅置 _devicesDirty = true 即丢弃 ---
18043fd97: f6 04 cf 01             test   BYTE PTR [rdi+rcx*8], 0x1 ; ev.kind & 1
18043fd9b: 0f 85 ac 00 00 00       jne    0x18043fe4d
...
18043fe62: e8 ...                  call   il2cpp_memory_barrier     ; Volatile.Write
18043fe75: c6 41 40 01             mov    BYTE PTR [rcx+0x40], 0x1  ; [BUG] _devicesDirty = true; 既不 setDriver 也不更新 PlayerPrefs!

; --- (C) _yA::_iK (0x6c3da0..0x6c3db7): 点击下拉框仅与 PlayerPrefs 对比，脱节时直接短路 ---
1806c3da0: e8 9b 75 b2 01          call   0x1821eb340               ; PlayerPrefs::GetString("audio_device", ...)
1806c3dae: e8 ...                  call   System.String::op_Inequality(pickedGuidStr, prefGuidStr)
1806c3db3: 84 c0                   test   al, al
1806c3db5: 74 74                   je     0x1806c3e2b               ; [BUG] 若与旧 PlayerPrefs 相同直接 return，跳过 _FK()!
```

#### 等价 C# 还原与 `fmodstudio.dll` 热切安全证明

```csharp
// 当前二进制实际逻辑
// 1. _J._IF::_MGA():
if ((events[i].Kind & 1) != 0)
    Volatile.Write(ref _devicesDirty, true); // BUG #12B: 未触发热切或状态同步

// 2. _yA::_iK():
string pickedGuid = _devices[index].Guid.ToString();
if (pickedGuid != PlayerPrefs.GetString("audio_device", Guid.Empty.ToString())) // BUG #12C
{
    PlayerPrefs.SetString("audio_device", pickedGuid);
    ApplyAudioSettings(onDone); // _FK() -> 唯一重新调用 FMOD.System.setDriver 的入口
}
```

- **底层安全证明**：反汇编 `fmodstudio.dll!0x1802004c0..0x1802005d9`（`SystemI::setDriverInternal`）证实：在已初始化的 WASAPI `FMOD::System` 上调用 `FMOD_System_SetDriver(sys, idx)` 时，若目标 GUID 与 `this->mDriverGuid` (`[rbx+0xE4]`) 一致则直接 `FMOD_OK` 零开销返回；若不一致则仅执行 `stopOutput() → startOutput(idx)` 重开输出端点，**软件混音器采样率、所有活跃 `Sound`/`Channel` 与 `ifapp_fmod_native` `PREMIX | POSTMIX` 高精度时钟 DSP 全部完整保留（不断 BGM、零时钟漂移）**。
- **本补丁 Layer 12 方案（100% 公开未混淆符号、严格 WASAPI-only、绝不触碰 ASIO / NOSOUND）**：
  - 使用 MinHook 透传包裹 `ifapp_fmod_native_get_system_callback()` 返回的原生回调（**优先透传 `orig_cb`** 完整保留 `PREMIX | POSTMIX` 判定时钟与 `_devicesDirty`），仅原子记录 `type & 0x2003` 事件与时间戳；
  - 在 `FMOD.System::update()` 安全上下文中执行 200 ms 防抖（支持 BepInEx 6 晚挂载自动接管、最多 3×500 ms 蓝牙/USB 退避重试）；
  - **Layer 12A（默认开启，无损修复）**：耳机断连重连后自动切回原设备，并在**主线程** `PlayerPrefs::GetString("audio_device")` 钩子内延迟同步真实输出 GUID，根治【情况二】且严守 Unity 线程模型；
  - **Layer 12B（默认关闭，可选）**：WASAPI 下启动与运行中自动跟随 Windows 默认播放设备（driver `0`），若用户在游戏设置中手动选择了非默认设备则自动让步。
  - **C-ABI v4 & 图形化设置工具（`v1.5.0`）**：`PerfFixExternalConfig` 向后兼容升级至 `v4`（144 bytes，保留 `v1`/`v2`/`v3` 兼容）；Thunderstore 版提供带中英双语说明的原生 BepInEx `Config.Bind`（r2modman / Gale Config Editor 直接可视化调节），GitHub 独立版附带经典轻量原生 Win32 侧边栏设置工具——中文 **`补丁设置.exe`** 与英文 **`Config.exe`**（PerMonitorV2 高分屏感知 + 注释保留型 INI 读写 + 4 套场景预设）。

---

## 三、零信任独立验证方法（无需安装本补丁）

任何玩家或开发者都可以通过以下三种相互独立的方式验证上述全部结论，**无需信任或运行本项目的任何二进制文件**。

### 方法 A：60 秒零工具原版复现（仅需系统任务管理器）

1. **验证缺陷 6（音频线程永久泄漏）**：
   - 确保游戏处于 **100% 原版未打补丁状态**。
   - **Windows**：打开 **任务管理器** →「详细信息」选项卡 → 右键列标题「选择列」→ 勾选「**线程数（Threads）**」（或使用 Sysinternals Process Explorer），找到 `infalsus.exe`。
   - **macOS**：打开「活动监视器」→ 菜单栏「显示 → 栏 → 线程」，找到 `infalsus.exe`。
   - 进入任意一首歌曲，记录当前线程数，随后连续点击 **重开（Retry）10 次**。
   - 观察结果：线程数将精确且永久地增加 **+10**；即使退回主菜单静置数分钟，这 10 条线程也不会减少。
2. **验证缺陷 1 / 2 / 5（高回报率鼠标掉帧）**：
   - 在打歌界面分别测试鼠标 **125 Hz** 与 **1000 / 4000 / 8000 Hz** 回报率，对比鼠标静止与匀速画圈时的帧时间（Frametime）与 CPU 占用变化。

### 方法 B：2 秒静态机器码一键核验（只读 Python 脚本）

在任意平台运行本仓库自带的零依赖只读脚本 [`scripts/verify_bugs.py`](../scripts/verify_bugs.py)：

```bash
python3 scripts/verify_bugs.py "/path/to/In Falsus/GameAssembly.dll"
```

在未修改的官方 `v1.0.7b`（BuildID `26151514`）上的实测完整输出如下：

```text
========================================================================
In Falsus (v1.0.7b) — Read-Only Static Disassembly Bug Verification
========================================================================
File size : 56,802,816 bytes
SHA-256   : 0314adaedf482bb9c3d8d300b69e1fa47235aaf618033c03bd631ade567ab98f
Match     : YES (v1.0.7b / BuildID 26151514)
ImageBase : 0x180000000
------------------------------------------------------------------------
[PASS] Bug #1: Inverted !visible check in CursorMode.Locked + empty-queue replay
       mode0_check_0x4d8f7a: 84db740485c0746e
       mode2_check_0x4d9000: 84db740583fa01748b
       mode2_set_visible_call: 0x21eb340
       mode2_set_lockState_call: 0x21eb300
       empty_queue_set_isReplayed_0x4d8ae9: c6402801
[PASS] Bug #2: Per-packet Physics.SyncTransforms & RaycastNonAlloc (sole callers in binary)
       Physics::SyncTransforms_global_callers: ['0x4d8cab']
       Physics::RaycastNonAlloc_global_callers: ['0x4d8d9d']
       Update_ScreenPointToRay_0x4d8cdf: 0x217f4f0
       ProcessEventOnInputReceiver_ScreenPointToRay_sites: ['0x4d7476', '0x4d75ac', '0x4d76a6', '0x4d77e2']
[PASS] Bug #3: Per-packet Display / Screen / Application.platform queries in OnInputSystemEvent
       call_counts_in_OnInputSystemEvent: {'Display::get_main': 4, 'Display::get_systemWidth': 2, 'Display::get_systemHeight': 2, 'Screen::get_width': 1, 'Screen::get_height': 1, 'Application::get_platform': 2}
[PASS] Bug #4: RingBuffer<InputEvent>(512) & 48-byte InputEvent stride (no menu coalescing)
       ctor_capacity_0x4d911a: ba00020000
       loop_stride48_0x4d8b98: 4c8d3c4049c1e704
[PASS] Bug #5: Per-packet Transform (write->read->write) & Material writes in Gameplay
       SetGhostCursorPos_calls: [{'0x676c21': 'Transform::set_localPosition'}, {'0x676c41': 'Transform::get_position'}, {'0x676c76': 'Transform::set_localPosition'}]
       UpdateSkyCursorMat_counts: {'Material::SetTextureOffset(int,Vec2)': 4, 'Material::SetFloat(int,float)': 4, 'Material::set_color': 2}
       Material::SetTextureOffsetImpl_global_callers: 0
[PASS] Bug #6: GameScene::OnDestroy() omits AudioClockTracker (+0x1e8) 1000 Hz thread stop
       OnDestroy_disposed_field_offsets: ['0x170', '0x180', '0x178', '0x1a0', '0x190', '0x1b0', '0x1c0']
       OnDestroy_touches_0x1e8: False
       StopAndDispose_0x43d590_global_callers: ['0x70960f']
       AudioClockTracker_ctor_global_callers: ['0x70962c', '0x709949']
       StopAndDispose_clears_running_0x43d599: c6412800
       WorkerLoop_wait_interval_ms: 1.0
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
------------------------------------------------------------------------
Summary: 12/12 checks verified against binary.
========================================================================
```

### 方法 C：实机运行遥测日志与 A/B 对比（真实魔王曲 + 普通曲实测摘录）

以下是补丁在 macOS CrossOver（Wine 11.0）连续游玩一首魔王曲与一首普通曲的原始 `infalsus_perf_fix.log` 摘录。可以看到：
1. 运行时通过公开 IL2CPP 元数据动态反射出的全部 RVA 与上文静态反汇编 **100% 逐字节吻合**；
2. 魔王曲期间每 10 秒跳过约 **1,800 次 `SyncTransforms` / `RaycastNonAlloc` / `Cursor.set_*`**、**5,400 次 `ScreenPointToRay`**，缓存 **17,000+ 次 `Display/Screen`**，批处理 **17,000–19,000 次** 光标视觉 / `Component.transform` 调用，并消除 **12,500–14,600 次/10秒** 冗余 `Material` `LocalKeyword` 切换（切回普通曲后 `MatKwSkipped=0/0`，零误伤）；
3. 启动与过场自动将 5 次 `2560×1440` 视频 RT 无损封顶至 `1920×1080`，歌曲结束时精准回收泄漏音频线程（`reaped AudioThreads=1, inner_disposed=1`）并销毁 8 个泄漏原生 `RenderTexture`。

```text
[19:33:44.587] [OK] GameAssembly.dll @ 0x6fffe12e0000 (size=0x38e9000)
[19:33:44.969] [OK] Reflected RenderTextureDescriptor layout: size=52, width=+0x0, height=+0x4
[19:33:44.971] [OK] Reflected GameScene audio clock tracker: field=+0x1E8 (thread=+0x18, mre=+0x20, running=+0x28, inner=+0x10/+0x10) -> Layer 6 active
[19:33:44.971] [OK] Reflected C2DVideoPlayer / GenericMeshVideoPlayer / JudgementLineMeshEffect RenderTexture fields (1 / 1 / 3)
[19:33:45.020] [READY] Installed and activated 35 optimization hooks. Init thread exiting (no init thread remains; async log worker is created only when logging is used).
[19:33:46.712] [INFO] Layer 9: FMOD.System.setDSPBufferSize called (256x3, vanilla preserved)
[19:33:47.416] [INFO] Layer 7A: capped VideoPlayer RenderTexture 2560x1440 -> 1920x1080 (screen=1920x1080, maxH=0)
[19:33:53.059] [OK] Layer 8 active: destroyed 1 leaked native RenderTexture(s) in C2DVideoPlayer.OnDestroy
... (魔王曲游玩中) ...
[19:35:47.349] [STATS 10s] skipped: SyncTransforms=1809, Raycast=1809, ScreenToRay=5427, CursorVis=1760, CursorLock=1760 | cached: Display/Screen=17058, Platform=3102 | batched Visual=17006 | coalesced menu=0 | reaped AudioThreads=0 (handles=0) | VideoRTsCapped=0, BlurHQDowngraded=0, LeakedRTsDestroyed=0 | MatKwSkipped=10623/3737, BossVfxRTsScaled=0
[19:37:37.376] [STATS 10s] skipped: SyncTransforms=1823, Raycast=1823, ScreenToRay=5469, CursorVis=1774, CursorLock=1774 | cached: Display/Screen=16882, Platform=2972 | batched Visual=17625 | coalesced menu=0 | reaped AudioThreads=0 (handles=0) | VideoRTsCapped=0, BlurHQDowngraded=0, LeakedRTsDestroyed=0 | MatKwSkipped=10775/3844, BossVfxRTsScaled=0
[19:38:08.066] [OK] Layer 6 active: cleanly stopped leaked GameScene audio clock thread (inner_disposed=1)
[19:38:17.385] [STATS 10s] skipped: SyncTransforms=399, Raycast=0, ScreenToRay=0, CursorVis=2, CursorLock=2 | cached: Display/Screen=6598, Platform=1002 | batched Visual=0 | coalesced menu=2 | reaped AudioThreads=1 (handles=1) | VideoRTsCapped=0, BlurHQDowngraded=0, LeakedRTsDestroyed=3 | MatKwSkipped=318/53, BossVfxRTsScaled=0
... (普通曲游玩中：Layer 10 零误伤) ...
[19:39:27.402] [STATS 10s] skipped: SyncTransforms=1806, Raycast=1806, ScreenToRay=5418, CursorVis=1770, CursorLock=1770 | cached: Display/Screen=16140, Platform=2652 | batched Visual=17010 | coalesced menu=0 | reaped AudioThreads=0 (handles=0) | VideoRTsCapped=0, BlurHQDowngraded=0, LeakedRTsDestroyed=0 | MatKwSkipped=0/0, BossVfxRTsScaled=0
```

> *(注：Windows 下 384 kHz ASIO 设备实机验证记录见 PR #1：`[FMOD compatibility] driver_index=0 reported_rate_hz=384000 game_rate_hz=192000 (capped at FMOD 192 kHz limit)`，游戏 `Player.log` 确认以 `sampleRate:192000` 正常初始化。)*

> **标准 A/B 对比方法**：在 `infalsus_perf_fix.ini` 中将 `enabled=0` 与 `enabled=1` 切换对比，并可将 `log_hitch_ms=20` 打开以逐帧记录卡顿拆分，即可在自己的 Windows / Linux / Steam Deck / macOS 机器上获取可复现的 A/B 帧率与线程数对比数据。

---

## 四、判定零改动边界说明

为确保音游成绩与判定逻辑 100% 等价于原版，补丁严格限定只拦截纯引擎侧冗余操作，**绝对不触碰任何玩法与判定数据通路**：

| 数据 / 调用路径 | 补丁行为 | 证明依据 |
| --- | --- | --- |
| 打歌态 `RingBuffer<InputEvent>` 队列 | **100% 原始直通（永不合包/丢包）** | `Layer 4` 仅在 `CursorLockMode != Locked` 时运行 |
| `InputEvent.StopwatchTime` / `DeltaVector2Value` | **零修改** | 所有原始时间戳与增量原样送达 `Gameplay.OnMouseMove` |
| `FlickWindow` 反向清空与 `EvaluateChart()` | **零修改、零 Hook** | 全部 Hook 集合中不含任何谱面、判定、分数或存档方法 |
| `Physics.SyncTransforms` / `RaycastNonAlloc` 跳过 | 仅限 `CursorMode.Locked` 打歌态 | `Gameplay.OnMouseMove`（`0x5f6180`）不读取射线结果；菜单态完整保留射线检测 |
| `Transform` / `Material` 视觉批处理（Layer 5 & 10） | 帧内去重 + 读前自动同步 + 渲染前完整 Flush | 视觉表现与原版每帧最终画面一致，且不参与判定计算 |
| `AudioClockTracker` & `RenderTexture` 清理（Layer 6 & 8） | 仅在 `OnDestroy()` / `OnDisable()` **后置执行** | 绝不触碰活跃曲目或正在渲染的纹理；若官方未来修复将自动无操作 |
| `FMOD.System.getDriverInfo` >192 kHz 限幅（Layer 9） | 仅在成功返回且 `>192000 Hz` 时生效 | 发生在时钟换算常数（`+0xD0`/`+0xD8`）与 `setSoftwareFormat` 之前，确保音频时钟与混音器完全一致 |
| WASAPI 播放设备状态同步与热切（Layer 12） | 严格限定 `WASAPI (6)`，优先透传原版回调并在主线程同步 `PlayerPrefs` | `FMOD_System_SetDriver` 仅重开输出端点，完整保留软件混音器与 `PREMIX/POSTMIX` 时钟 DSP，绝不触碰 ASIO |

---

## 五、代理入口选型（`hid.dll`）与 BepInEx 6 (IL2CPP) 共存实证

对《In Falsus》全部可执行模块（`infalsus.exe`、`UnityPlayer.dll`、`GameAssembly.dll`、`UnityCrashHandler64.exe`、`global-metadata.dat`）的 PE 导入表与初始化路径分析如下：

1. **为什么选用 `hid.dll` 而非 `winhttp.dll` / `version.dll`**：
   - `global-metadata.dat` 头部为 `0xFAB11BAF`、**`version = 39`**（Unity `6000.3.9f1`），对应的 BepInEx 版本为 **BepInEx 6 Bleeding Edge (IL2CPP x64, build ≥ #755)**，其自带 Unity Doorstop v4 默认占用 `winhttp.dll`（备选 `version.dll` 也常被其他社区 Mod 占用）；
   - `UnityPlayer.dll` 静态导入了 **`HID.DLL` 的 14 个函数**（`HidP_GetData`、`HidP_MaxDataListLength`、`HidD_GetSerialNumberString`、`HidD_GetManufacturerString`、`HidD_GetProductString`、`HidD_FreePreparsedData`、`HidD_GetPreparsedData`、`HidD_GetHidGuid`、`HidP_SetUsages`、`HidP_SetUsageValue`、`HidP_GetButtonCaps`、`HidP_GetValueCaps`、`HidD_GetAttributes`、`HidP_GetCaps`）；
   - System32 的 `hid.dll` 仅有 **44 个标准命名导出 + Windows 11 API v2 新增的 2 个导出（`HidP_GetButtonArray` / `HidP_SetButtonArray`）**，**0 个纯序号导出**，不在 Windows `KnownDLLs` 列表内，不与 BepInEx / Doorstop / ReShade / DXVK / D3DMetal 冲突，且 `UnityCrashHandler64.exe` 不加载 `HID.DLL`。
2. **`il2cpp_init` 启动时序与 CoreCLR / Dobby 协同**：
   - 反汇编 `UnityPlayer.dll`（`0x18077c580` / `0x180775b2f..0x180775b3d`）证实引擎通过 `GetProcAddress("il2cpp_init")` 调用 `GameAssembly.dll!il2cpp_init`（`0x1803822c0` → `Runtime::Init` `0x180310ff0..0x180312130`）；
   - `g_corlib`（`0x1833516a0`）与 `s_MainThread`（`0x183351610`）在 `Runtime::Init` 返回前即变为非空。BepInEx Doorstop 拦截 `il2cpp_init` 启动 `.NET CoreCLR` 并运行 Cpp2IL / Il2CppInterop（首次分析 56.8 MB `GameAssembly.dll` + 9.78 MB metadata v39 耗时可超过 60 秒）与 `IL2CPPChainloader`；
   - 因此，本补丁在检测到 `doorstop_config.ini`（enabled）或 `coreclr.dll` 时自动延长启动超时（默认 `180s`），并通过纯 OS 级 `EnumWindows` 等待 `UnityPlayer.dll` 创建主窗口 `L"UnityWndClass"`（`UnityPlayer.dll` 文件偏移 `0x1da05a8`）并额外等待 `bepinex_post_window_grace_ms`（默认 `1500ms`），确保在 `IL2CPPChainloader` 与所有 HarmonyX/Dobby 补丁完成后再调用 MinHook，避免 `SuspendThread` 死锁竞争，并安全链入已被外部 Hook 的重合函数入口。
3. **系统代理转发的 `LdrLoadDll` 自递归防坑（`v1.4.1` 加固记录）**：
   - Unity 在 `<RI> Initializing input.` 阶段首次调用 `HidD_GetHidGuid()`。若代理 DLL 通过裸文件名 `LoadLibraryExW(L"hid.dll", ..., LOAD_LIBRARY_SEARCH_SYSTEM32)` 加载原版 DLL，Windows 与 Wine 的 `LdrLoadDll` 均会先匹配已加载模块列表并返回本地代理自身句柄，导致所有跳板自跳死循环。
   - 因此 `src/dll_proxy.cpp` 始终通过 `GetSystemDirectoryW` 拼接 `System32` 绝对路径加载真实 DLL，并施加双重自保护（`g_self_module` 句柄校验 + `GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS)` 函数地址校验），彻底杜绝转发自递归。

---

## 六、官方游戏 `v1.5.0` / `v1.5.0b`（Unity `6000.6.12f1` / Metadata `v108`）全量复核与新增缺陷实证（#13–#14）

2026 年 12 月 17 日与 19 日官方先后发布 **`v1.5.0`**（Steam BuildID `27464125`）与 **`v1.5.0b`**（Steam BuildID `27494335`，`GameAssembly.dll` `47,454,720` bytes，SHA-256 `972e0bb6a121b1719f759bbc19741efe84026e81eeb108efc13c09b67e347b7a`）。

经对 `v1.5.0` 与 `v1.5.0b` 二进制的逐条深度反汇编复核，更正早期仅核验步长指令时的误判，**客观结论如下**：
- **原 12 项缺陷**：官方实质性完整修复了 **`1 / 12`（缺陷 #4：`InputManager.Update` 在 `v1.5.0` `0x405205..0x40531b` / `v1.5.0b` `0x405345..0x40545b` 新增了连续 `type == 6 && !IsReplayed` 的 `MousePosition` 合包并累加 `DeltaVector2Value`）**，并由此**连带大幅缓解了缺陷 #2 与 #5** 在高回报率鼠标下的爆发频次；其余核心缺陷（**#1、#3、#6、旧模块 #7、#8–#12**）均未修复；
- **新增实证缺陷（#13、#14）**：
  - **缺陷 #13（打歌每帧 16-Pass 模糊链 + 8 张临时 RT）**：`BackgroundDiamond::_n`（`0x396830`，1 Pass 基础绘制 + 7× `_M` 模糊 + 4× `CreateRenderGraphTexture`）与 `JudgementLineMeshEffect::_w`（`0x39ce60`，1 Pass 基础绘制 + 7× `_V` 模糊 + 4× `CreateRenderGraphTexture`）每帧提交 16 个 RenderGraph Pass，另加 26 个无条件入队的空闲 URP 后处理 Pass。在 CrossOver D3DMetal / 核显上放大 GPU 帧时并导致主线程阻塞于 `GfxDeviceClient::WaitForPendingPresent`（补丁 `v1.6.0` 以防混淆结构反射 **Layer 14** 折叠至 3 Pass / 可选隔帧 + **Layer 15** 剪枝空闲后处理）。
  - **缺陷 #14（`FMOD-UpdateThread` 120 Hz 无 `Sleep` 单核 100% 空转）**：`Game.Audio.dll!_k._jG::_dtA`（`0x36f4d0`，全库唯一调用 `FMOD.System::update` `0x36f746`）以 `0.008333333 s`（`0x22b60d8`）轮询 `ifapp_time_native.dll!ifapp_time_native_now_ticks`，全程 `0` 次 `Thread.Sleep`（补丁 `v1.6.0` **Layer 13** 仅针对该线程在节拍间隙 1 ms 让出 CPU，零音频延迟影响）。

> `scripts/verify_bugs.py` 已升级支持 `v1.0.7b`、`v1.5.0` 与 `v1.5.0b` 三版本自动识别，在 `v1.5.0b` 上全部 **14 / 14 项实证核验通过**。

### 6.1 官方 `v1.5.0` 目标文件与二进制指纹

| 项目 | 值 |
| --- | --- |
| 游戏版本 / 内部构建串 | **In Falsus** `v1.5.0`（`1.5.0 - [26-12-17-Thu-05-31 af118d1456]`） |
| Steam App ID / Depot / BuildID | App `3971950` / Depot `3971951` / BuildID **`27464125`** |
| Depot Manifest ID | `9128128280295772949` |
| 引擎与后端 | Unity **`6000.6.12f1`** (`ab2f669eaf9f`, IL2CPP x86-64 / PE32+) |
| `GameAssembly.dll` 大小 / SHA-256 | `47,448,576` bytes / `36db4bed0b69d17ca230683d76899a363a70e7675abf4b1c5a61e555d2d38dfc` |
| `UnityPlayer.dll` SHA-256 | `8f0c4fdc8b0937cbd82afd16db90eb4407cc848a673f27fe28f3f344221e257d`（仍静态导入全部 14 个 `HID.DLL` 函数） |
| `global-metadata.dat` 大小 / 版本 / SHA-256 | `12,745,820` bytes / **`version = 108`** / `20931f552edd55fee5d1a03112f887747430f7544952c027f5fb33bc92840f10` |
| `ifapp_fmod_native.dll` & `fmodstudio.dll` | **完全未改动**（与 2026-09 旧版逐字节一致） |

PE 节区映射（`ImageBase = 0x180000000`）：`.text`（`VA=0x1000`, `Raw=0x400`）、`il2cpp`（`VA=0x338000`, `Raw=0x337400`）、`.rdata`（`VA=0x22b3000`, `Raw=0x22b2400`），三者统一满足 `file_off = rva - 0xC00`。

### 6.2 十二项缺陷逐条复核矩阵（`v1.0.7b` → `v1.5.0`）

| # | 缺陷 | `v1.5.0` 修复状态 | `v1.5.0` `GameAssembly.dll` 关键实证 RVA / 字节 |
| :---: | :--- | :---: | :--- |
| **1** | `InputManager.Update()` 反转 `!visible` + 空队列回放 | **未修** | Mode 0 `0x404ff1`；Mode 2 反转检查 `0x4050a7` (`40 84 f6 74 05 83 ff 01 74 16`) → `set_visible` `0x4050b5` + `set_lockState` `0x4050c1`；空队列 `isReplayed=1` `0x404f33` (`c6 42 28 01`) |
| **2** | 逐包 `Physics.SyncTransforms` + `ScreenPointToRay` + `RaycastNonAlloc` | **未修** | `SyncTransforms` 全库唯一调用点 `0x405511`；`RaycastNonAlloc` 唯一调用点 `0x405643`；`ScreenPointToRay` `0x405555` + `ProcessEventOnInputReceiver` 4 处 |
| **3** | 逐包 `Display` / `Screen` / 2× `Application.platform`（含死代码） | **未修** | `OnInputSystemEvent` (`0x4024c0`) 仍含 2× `systemWidth/Height`、1× `Screen.width/height`、2× `get_platform`；死 macOS 滚轮反转仍在 `0x402de5..0x402e56`（取反写入 `xmm6`，落盘仍存原值 `xmm7`：`f3 0f 11 7b 1c`） |
| **4** | 菜单态/打歌态 512 格 `RingBuffer<InputEvent>` 连续 `MousePosition` 合包 | **已实质修复（v1.5.0+）** | `v1.5.0` `0x405205..0x40531b` / `v1.5.0b` `0x405345..0x40545b` 新增 `cmp esi, 6` 连续合包并 `addss` 累加 `DeltaVector2Value`（连带缓解 #2/#5 爆发） |
| **5** | 打歌态逐包刷写光标 `Transform` / `Material` | **未修** | `SetGhostCursorPos` (`0x598a80`) 仍为 `set_localPosition → get_position → set_localPosition`；`UpdateSkyCursorMat` (`0x5959d0`) 仍含 4× `SetTextureOffset` + 4× `SetFloat` + 2× `set_color` |
| **6** | `GameScene::OnDestroy()` 泄漏 `+0x1e8` 1000 Hz 音频时钟线程 | **未修** | `GameScene::OnDestroy` (`0x67b640`) 仍只释放 `[+0x170, +0x180, +0x178, +0x1a0, +0x190, +0x1b0, +0x1c0]`，不碰 `+0x1e8`；`StopAndDispose` (`0x369d30`) 全库仍仅 1 个调用点 `0x67da2f`（**实机日志已复现回收**） |
| **7** | 视频播放器与判定线 `RenderTexture` 仅 `Release()` 未 `Destroy()` | **未修** | `C2DVideoPlayer::OnDestroy` (`0x5b4950`)、`GenericMeshVideoPlayer::OnDestroy` (`0x5b5b91`)、`JudgementLineMeshEffect::OnDisable` (`0x39a982/0x39a9b7/0x39a9ef`) 全部 0 次 `Object::Destroy`（**实机日志已复现销毁 3 个泄漏 RT**） |
| **8** | 魔王曲 2K VP8 软解视频 + 0 处 `skipOnDrop` + FMOD 默认 `256×3` | **未修（并新增 2 个）** | `VideoPlayer::set_skipOnDrop` 全库仍为 **0 调用**；原 11 个 145–170 MB VP8 `.webm` 全部保留且新增 2 个 50+ MB VP8 视频（总计 13 个）；FMOD 默认 `256×3` 位于 `0x36e9cb`/`0x36e9d6` → `0x36eab0` |
| **9** | 全部 12 首魔王曲 `SpecialScene_*::Update()` 每帧 `Disable → EnableKeyword` | **未修** | `DisableKeyword(LocalKeyword)` (`0x1e8b810`) 仍为 **79** 处、`EnableKeyword` (`0x1e8bba0`) 仍为 **78** 处，12 首魔王曲逐曲次数 `[4,3,11,8,11,6,6,3,6,10,7,4]` / `[4,3,11,8,11,6,5,3,6,10,7,4]` 与旧版完全一致 |
| **10** | 0 次 Shader 预热 + 15 处自定义 RenderGraph / 30 处后处理纹理 | **未修** | `WarmupAllShaders` = 0、`ShaderVariantCollection::WarmUp` = 0、`Hub::AddRenderGraph` = 15、`CreateRenderGraphTexture` 游戏侧 = 30 |
| **11** | `FMOD.System.getDriverInfo` >192 kHz 采样率未限幅 | **未修** | `0x36e6a2` `getDriverInfo` → `0x36e6be` `movd xmm6,[rcx+0xc8]` → `0x36e73a` `mov edx,[rdx+0xc8]` → `0x36e740` `setSoftwareFormat`，期间无 `192000` 限幅常数 |
| **12** | FMOD 设备事件被吞 + 单 `setDriver` + 设置 UI 盲信 `PlayerPrefs` | **未修（且复制到新 UI）** | `setDriver` 全库唯一调用点 `0x36e633`；`setCallbackRaw` 掩码 `0x2063` @ `0x36eece`；`_DtA` (`0x36bd88`/`0x36be7a`) 仍只置 `_devicesDirty=1`；旧下拉框 `_UE::_WDA` (`0x5c9634..0x5c9647`) **与新写的 `LayerCanvasSettingsAudioPanel::_oJA` (`0x5f2e98..0x5f2eab`) 均存在完全相同的 `PlayerPrefs` 短路 Bug** |

### 6.3 客观记录：`v1.5.0` 的真实改动、新遗留问题与引擎 ABI 变化

1. **两点正向改进**：
   - 打歌场景引入了 `GarbageCollector.GCMode = Manual`（减少游玩中途的托管 GC 停顿，但无法解决原生线程与 `RenderTexture` 泄漏）；
   - 新重写的 `Lowiro.LayerCanvas` UI 框架对其自身分配的 `RenderTexture` 正确调用了 `Object.Destroy()`（但未顺带修复旧视频播放器与 `JudgementLineMeshEffect`）。
2. **新发现的调试遗留**：`TitleSceneV2` 中残留了 `Ctrl + G` 快捷键，触发后会连续强制调用 **4 次 `GC.Collect()`** + `GC.WaitForPendingFinalizers()`。
3. **Unity `6000.6.12f1` 的两处底层变化及本补丁 `v1.5.1` 适配**：
   - **`UnityEngine.SceneManagement.Scene` 句柄从 4 字节扩宽为 8 字节**：反汇编 `GameObject::get_scene` (`0x1edf2d0`) 与 `Scene::get_name` (`0x1f2c030`: `mov rcx, qword ptr [rcx]; jmp GetNameInternal`) 证实 Unity `6000.6` 将 `Scene` 结构体扩宽至 8 字节（x64 ABI 仍经由 `RAX` 返回并按指针传入成员函数）。本补丁 **`v1.5.1`** 在 Layer 7A 中动态同时支持 `4` 字节（`Unity <= 6000.3`）与 `8` 字节（`Unity >= 6000.6`）句柄，并将启动/标题场景过滤扩展至 `StartUpSceneV2` / `TitleSceneV2`。
   - **`global-metadata.dat` 跳升至 `v108` 对 BepInEx 6 的影响**：旧版 `BepInExPack_IL2CPP 6.0.755` 内置的 Cpp2IL 尚未支持 Unity `6000.6` 的 Metadata `v108`；而本补丁**独立版 `hid.dll`** 直接通过 `GameAssembly.dll` 导出的公开 `il2cpp_*` C 运行时 API 进行反射，不依赖静态解析 `global-metadata.dat`，因此在官方 `v1.5.0` 发布当日即实现 **44/44 Hook 零报错激活**。

### 6.4 `scripts/verify_bugs.py` 在官方 `v1.5.0` 上的完整输出

```text
========================================================================
In Falsus (v1.5.0) — Read-Only Static Disassembly Bug Verification
========================================================================
File size : 47,448,576 bytes
SHA-256   : 36db4bed0b69d17ca230683d76899a363a70e7675abf4b1c5a61e555d2d38dfc
Match     : YES (v1.5.0 / BuildID 27464125 (Unity 6000.6.12f1, metadata v108))
ImageBase : 0x180000000
------------------------------------------------------------------------
[PASS] Bug #1: Inverted !visible check in CursorMode.Locked + empty-queue replay (STILL UNFIXED in v1.5.0)
[PASS] Bug #2: Per-packet Physics.SyncTransforms & RaycastNonAlloc (STILL UNFIXED in v1.5.0)
[PASS] Bug #3: Per-packet Display / Screen / Application.platform queries + dead macOS scroll flip (STILL UNFIXED in v1.5.0)
[PASS] Bug #4: RingBuffer<InputEvent>(512) & 48-byte InputEvent stride, no menu coalescing (STILL UNFIXED in v1.5.0)
[PASS] Bug #5: Per-packet Transform (write->read->write) & Material writes in Gameplay (STILL UNFIXED in v1.5.0)
[PASS] Bug #6: GameScene::OnDestroy() omits AudioClockTracker (+0x1e8) 1000 Hz thread stop (STILL UNFIXED in v1.5.0)
[PASS] Bug #7: C2DVideoPlayer / GenericMeshVideoPlayer / JudgementLineMeshEffect Release() RTs without Object.Destroy() (STILL UNFIXED in v1.5.0)
[PASS] Bug #8: Uncapped VideoPlayer RT (0 skipOnDrop callers) & FMOD default 256x3 DSP buffer (STILL UNFIXED in v1.5.0)
[PASS] Bug #9: All 12 Boss SpecialScene_*.Update() thrash Material.DisableKeyword -> EnableKeyword every frame (STILL UNFIXED in v1.5.0)
[PASS] Bug #10: Zero Shader warmup callers + 15 custom RenderGraph passes / 30 Game/Rendering RG textures (STILL UNFIXED in v1.5.0)
[PASS] Bug #11: FMOD.System.getDriverInfo rate passed unclamped (>192 kHz) to audio clock & setSoftwareFormat (STILL UNFIXED in v1.5.0)
[PASS] Bug #12: FMOD device events (0x2003) swallowed in _DtA, single setDriver caller, BOTH legacy & new LayerCanvas Settings UI short-circuit on PlayerPrefs (STILL UNFIXED in v1.5.0)
------------------------------------------------------------------------
Summary: 12/12 checks verified against binary.
========================================================================
```
