# MONARK — Native 32:9 + 120 FPS + Highspeed

作者：ElysionLhant

一个运行时修改工具，面向 **7680×2160（32:9）** 的 MONARK PC 版。目标是 **3D 原生 32:9 横向扩视野，HUD／菜单／字幕保持 16:9 居中**，并提供 120 FPS 目标、动画时序补偿和可切换的 Highspeed 移动模式。

**不修改游戏 EXE，不替换游戏文件。关闭游戏即卸载。**

## 功能

- 原生 32:9 相机与全幅合成，中央 16:9 UI。
- 120 FPS 更新／绘制目标与现有定点时序补偿。
- 链条、人物动画与移动时序修正，避免额外加速。
- `NORMAL_1X` 原版移动速度 / `HIGHSPEED_2X` 两倍移动速度。
- **R1+L1 同时按下切换**，松开后再按切回；支持 DirectInput 手柄（包括 DualSense）。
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

原生 DLL、注入器和 DirectInput 切换器不依赖第三方运行库。Python 只用于三个小型运行时修复脚本。

### 2. 应用

先启动原版游戏，然后在解压目录执行：

```bat
powershell -ExecutionPolicy Bypass -File scripts\Apply-MonarkUW32.ps1
```

也可以在游戏未启动时传入原始 exe 路径：

```bat
powershell -ExecutionPolicy Bypass -File scripts\Apply-MonarkUW32.ps1 -MonarkPath "D:\Games\MONARK\MONARK.exe"
```

脚本会按顺序：注入 DLL → 修复链条 → 修复 SceneModel → 设置原版移动速度 → 启动 DirectInput 切换器。

日志：

- `%TEMP%\MonarkUW32.log`
- `output\highspeed-directinput.log`
- `output\highspeed-controller.log`（旧 XInput 工具不需要时不生成）

### 3. 切换与卸载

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
