# MONARK — Native 32:9 + 120 FPS + Highspeed

**English** | [中文说明](#中文说明)

Author: ElysionLhant

A runtime modification toolkit for the PC version of **MONARK**, designed for **7680×2160 (32:9)** displays. It expands the 3D scene horizontally with native 32:9 rendering while keeping the HUD, menus, and subtitles centered at 16:9. It also includes a 120 FPS target, animation timing compensation, and a toggleable Highspeed movement mode.

**The toolkit does not modify the game EXE or replace any game files. Closing the game unloads it completely.**

## Features

- Native 32:9 camera and full-frame composition with a centered 16:9 UI.
- World-anchored NPC and interaction icons stay aligned with their 3D targets at 32:9.
- Battle-victory cutscene cameras use the correct 32:9 aspect while the Result UI remains centered at 16:9.
- Automatic loading through Steam via a small `DINPUT8.dll` proxy.
- 120 FPS update/render target with tick-aware timing compensation.
- Timing fixes for hair chains, character animation, and movement. Animation delta and movement scale follow the live 60/120 tick instead of using fixed factors.
- `NORMAL_1X` for original movement speed and `HIGHSPEED_2X` for double movement speed.
- **Press R1+L1 simultaneously to toggle.** Release both buttons before pressing them again to switch back. Supports DirectInput controllers, including DualSense, and automatically reinitializes the input backend if controller enumeration stalls.
- `MonarkUW32.ini` saves the current mode: `MovementScale=0.5` or `1.0`.

## Compatibility and limitations

- Supports only the original `MONARK.exe` with this SHA-256:

  `72A8D11AA372EFCA41BF92C4B90715B929A90FE345C7ED1B083B99F7209A5439`

- **Do not use this toolkit with the statically patched v5 EXE, and do not inject it more than once.** Close the game before uninstalling or switching versions.
- The camera uses a fixed 32:9 aspect ratio. Dynamic switching between arbitrary aspect ratios is not supported.
- The 120 FPS target does not mean every subsystem has been validated. Combat, script waits, EventCamera, Effekseer, subtitle/audio synchronization, fixed-frame asset animations, mouse hit testing, and full-screen effects still require scene-by-scene validation.
- Actual high-frame-rate output requires a 120 Hz or faster display mode and sufficient GPU headroom.

## Usage

### 1. Requirements

- Windows x64.
- An original MONARK installation.
- Python 3.10 or later with `pymem`:

```bat
python -m pip install pymem
```

The native DLL, injector, and DirectInput switcher have no third-party runtime dependencies. Python is used only by the small runtime fix scripts.

### 2. Install Steam autoload (recommended)

Close MONARK, then run the installer with the path to your original EXE:

```bat
powershell -ExecutionPolicy Bypass -File scripts\Install-MonarkUW32.ps1 -MonarkPath "D:\Games\MONARK\MONARK.exe"
```

The installer adds `dinput8.dll` beside the game EXE and places the runtime toolkit in `MonarkUW32\`. It refuses to overwrite different existing files and preserves an existing INI. Your original game files are not replaced.

After installation, **launch MONARK normally through Steam**. The proxy waits for the game window and applies the toolkit automatically.

### 3. Manual application (without Steam autoload)

Use this mode only when the autoloader is not installed. Start the original game, then run the following command in the extracted directory:

```bat
powershell -ExecutionPolicy Bypass -File scripts\Apply-MonarkUW32.ps1
```

You can also pass the original EXE path while the game is not running:

```bat
powershell -ExecutionPolicy Bypass -File scripts\Apply-MonarkUW32.ps1 -MonarkPath "D:\Games\MONARK\MONARK.exe"
```

The script injects the DLL, fixes hair chains and SceneModel animation timing, installs movement scaling, world-anchored UI correction, and battle-victory component-camera correction, then starts the tick-aware watcher and DirectInput switcher.

Logs:

- `%TEMP%\MonarkUW32.log`
- `%TEMP%\MonarkUW32-autoload.log`
- `output\tick-scale-watch.log`
- `output\highspeed-directinput.log`
- `output\highspeed-controller.log` (only produced by the legacy XInput tool when used)

To disable Steam autoload, close the game and rename or remove the added `dinput8.dll`. The `MonarkUW32\` folder can remain for manual use.

### 4. Toggle and unload

- The initial mode is `NORMAL_1X`.
- Press R1+L1 together to enter `HIGHSPEED_2X`. Release both buttons, then press them together again to return to `NORMAL_1X`.
- To change the default mode permanently, edit `MonarkUW32.ini` and restart the switcher.
- **Close the game to unload everything.** No files need to be restored.

## Build from source

Building requires the Visual Studio 2022 Community x64 toolset. The default path is:

`C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat`

If your installation path differs, update the corresponding line in the scripts under `build\`.

```bat
build\build.cmd
build\build-highspeed-di.cmd
```

Build outputs are written to `bin\`. Source code is in `src\`, and runtime scripts are in `scripts\`.

## Scope and disclaimer

This toolkit is intended for runtime research on the specific version identified above. It does not include the original MONARK EXE, game assets, save data, or memory dumps. Use it with a legally obtained copy of the game.

See `docs\TECHNICAL.md` and `docs\VALIDATION.md` for implementation details and current validation limits.

---

# 中文说明

作者：ElysionLhant

一个运行时修改工具，面向 **7680×2160（32:9）** 的 MONARK PC 版。目标是 **3D 原生 32:9 横向扩视野，HUD／菜单／字幕保持 16:9 居中**，并提供 120 FPS 目标、动画时序补偿和可切换的 Highspeed 移动模式。

**不修改游戏 EXE，不替换游戏文件。关闭游戏即卸载。**

## 功能

- 原生 32:9 相机与全幅合成，中央 16:9 UI。
- NPC 对话、搜寻等世界锚点图标在 32:9 下与 3D 目标保持对齐。
- 战斗胜利演出相机使用正确的 32:9 画幅，Result 结算 UI 仍保持中央 16:9。
- 通过小型 `DINPUT8.dll` 代理实现 Steam 启动自动加载。
- 120 FPS 更新／绘制目标与随实际 tick 变化的时序补偿。
- 链条、人物动画与移动时序修正；动画 delta 和移动系数跟随实时 60/120 tick，不再使用固定补偿。
- `NORMAL_1X` 原版移动速度 / `HIGHSPEED_2X` 两倍移动速度。
- **R1+L1 同时按下切换**，松开后再按切回；支持 DirectInput 手柄（包括 DualSense），枚举卡死时自动重建输入后端。
- `MonarkUW32.ini` 保存当前模式：`MovementScale=0.5` 或 `1.0`。

## 重要兼容性

- 仅支持原始 `MONARK.exe`，SHA-256：

  `72A8D11AA372EFCA41BF92C4B90715B929A90FE345C7ED1B083B99F7209A5439`

- **不要与 v5 静态补丁 EXE 叠加，不要重复注入。** 卸载或换版本时先关闭游戏。
- 固定 32:9 相机，不是任意宽高比动态切换版。
- 120 FPS 不代表所有系统都已验证。战斗、脚本等待、EventCamera、Effekseer、字幕音频同步、资源固定帧动画、鼠标命中与全屏特效仍需按场景验收。
- 120 Hz 或更高输出以及足够 GPU 余量是实际高帧率的前提。

## 使用

### 1. 准备

- Windows x64。
- 原始 MONARK 安装。
- Python 3.10+，并安装 `pymem`：

```bat
python -m pip install pymem
```

原生 DLL、注入器和 DirectInput 切换器不依赖第三方运行库。Python 只用于小型运行时修复脚本。

### 2. 安装 Steam 自动加载（推荐）

先关闭 MONARK，再向安装器传入原始 EXE 路径：

```bat
powershell -ExecutionPolicy Bypass -File scripts\Install-MonarkUW32.ps1 -MonarkPath "D:\Games\MONARK\MONARK.exe"
```

安装器会在 EXE 旁新增 `dinput8.dll`，并把运行工具放进 `MonarkUW32\`。它拒绝覆盖不同的现有文件，已有 INI 会保留；原游戏文件不会被替换。

安装后 **直接从 Steam 正常启动 MONARK**。代理会等待游戏窗口出现，然后自动应用整套补丁。

### 3. 手动应用（不使用 Steam 自动加载）

仅在未安装自动加载器时使用此模式。先启动原版游戏，然后在解压目录执行：

```bat
powershell -ExecutionPolicy Bypass -File scripts\Apply-MonarkUW32.ps1
```

也可以在游戏未启动时传入原始 exe 路径：

```bat
powershell -ExecutionPolicy Bypass -File scripts\Apply-MonarkUW32.ps1 -MonarkPath "D:\Games\MONARK\MONARK.exe"
```

脚本会注入 DLL、修复链条和 SceneModel 动画时序、安装移动补偿、世界锚点 UI 修正与战斗胜利 component Camera 修正，再启动 tick 监视器和 DirectInput 切换器。

日志：

- `%TEMP%\MonarkUW32.log`
- `%TEMP%\MonarkUW32-autoload.log`
- `output\tick-scale-watch.log`
- `output\highspeed-directinput.log`
- `output\highspeed-controller.log`（旧 XInput 工具不需要时不生成）

需要停用 Steam 自动加载时，关闭游戏并重命名或移除新增的 `dinput8.dll`；`MonarkUW32\` 目录可以保留给手动模式。

### 4. 切换与卸载

- 初始为 `NORMAL_1X`。
- R1+L1 第一次同时按下进入 `HIGHSPEED_2X`，松开后再按回到 `NORMAL_1X`。
- 想永久改变默认模式，编辑 `MonarkUW32.ini` 后重新启动切换器。
- **关闭游戏即可完全卸载**，不用恢复任何文件。

## 从源码构建

需要 Visual Studio 2022 Community x64 工具链。默认路径为：

`C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat`

路径不同时修改 `build\` 下的对应行。

```bat
build\build.cmd
build\build-highspeed-di.cmd
```

生成文件写入 `bin\`。源码位于 `src\`，发布脚本位于 `scripts\`。

## 范围与免责

本工具只针对上述指定版本做运行时研究，不包含 MONARK 原 EXE、资源包、存档或内存转储。请使用自己合法取得的游戏副本。

详细实现与验证边界见 `docs\TECHNICAL.md` 和 `docs\VALIDATION.md`。
