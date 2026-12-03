# 技术说明

## 渲染链

- 相机默认 aspect 从 `16/9` 改为 `32/9`，并在运行时维护活动／全局相机，覆盖资源相机重建。
- 最终合成使用 BackBuffer 实际宽高，取消客户区比例二次缩边。
- 只对哈希 `0xAEF7B37A` 的 `"2D"` pass 修改独立正交矩阵，使 UI 保持中央 16:9。
- 纯色逻辑全屏矩形按当前矩阵外扩，避免 fade／黑场边缘漏绘。

## 时序

- 更新与可选绘制目标设为 120，同时更新当前 tick 目标。
- 已有补偿覆盖存档计时、战斗插值、SchEventMgr、EventCamera、脚本阈值、链条时间、默认淡变和 Effekseer。
- `chain_hook_ab.py` 恢复原始链条除法，去掉额外 `addss` 翻倍。
- `animation_delta_ab.py` 在 `SceneModel` 入口安装动画 delta 缩放，cave 浮点位于 `animation_cave+0x15`。
- `movement_scale_ab.py` 只缩放世界坐标写入前的 X/Y/Z 位移增量，不跳过输入或动画更新；浮点位于 `movement_cave+0x41`。
- `tick_scale_watch.py` 每 50 ms 读取 `tick_object+0x16C`。tick 为 120 时动画系数为 `0.5`，普通移动为 `0.5`；tick 为 60 时两者为 `1.0`。Highspeed 普通／加速选择跟随 INI，在 60 tick 下两倍移速为 `2.0`。
- 监视器只调整两个浮点，不新增战斗状态或剧情状态指令 hook；场景切换导致 tick 变化时自动跟随。

## Highspeed

- INI 的 `MovementScale=0.5` 选择原版移动速度，`1.0` 选择两倍速度；实际写入值由 tick 监视器换算。
- `HighspeedDI.exe` 通过 DirectInput 读取所有已连接控制器，L1/R1 对应按钮索引 4/5。
- 同时按下切换一次，必须松开后才能再次切换；手柄未枚举时持续等待，游戏退出时自动停止。
- 连续 30 秒未枚举到手柄时释放并重建 DirectInput，避免旧实例卡死后必须手动结束切换器。
- 切换器写入 cave 中的浮点因子与 `MonarkUW32.ini`，不修改游戏文件。

## 世界锚点 UI

- `SchHUD3dIcon` 的 NPC 对话和搜寻图标共用 `FUN_14034F3F0 → FUN_1402CF4A0 → FUN_1402E7BC0` 完成世界到 2D 坐标转换。
- 该转换仍按 1920×1080 输出，随后由中央 16:9 的 2D 正交矩阵放大。32:9 Hor+ 下，X 越偏离中心，误差越大。
- `world_ui_projection_ab.py` 在 `RVA 0x2CF51A` 的返回路径修正 X 的横向分量，Y 与全零无效投影不变；中央 HUD、菜单和数字键盘不走这段世界投影。
- 补丁保存原字节和 cave，可独立 restore，不修改游戏 EXE。

## 战斗胜利画面

- `game_clear_player.lcprefab` 的 `lc::component::Camera` 在自动尺寸模式下沿用系统 16:9，不经过活动／全局简单 Camera 的 32:9 维护；Result／Rank／物品面板仍走普通 2D 绘制。
- `component_camera_aspect_ab.py` 只修改 `RVA 0x42A5FE` 的 component Camera 自动尺寸分支：读取已维护的全局 32:9 aspect，并使用 `7680×2160` 作为自动画幅；手动尺寸分支、中央 UI 和 2D 正交矩阵不变。
- 补丁为 33 字节原位置替换，不使用 cave；保存原字节和进程／基址信息，支持独立 status／apply／restore。

## Steam 自动加载

- `dinput8.dll` 只导出游戏需要的 `DirectInput8Create`，并转交 System32 中的原始 DirectInput。
- 代理只在 `MONARK.exe` 中工作，等待可见游戏窗口后调用 `MonarkUW32\scripts\Apply-MonarkUW32.ps1`。
- 安装器新增代理和 `MonarkUW32\` 工具目录，不覆盖原 EXE；停用自动加载可移除代理，保留手动模式。

## 安全边界

- 写入前核对原始字节，不匹配则拒绝应用。
- 新代码使用附近 cave，并注册必要展开记录。
- 脚本保存原始字节和 cave 地址，支持独立 restore。
- 原始 EXE 永不写入；卸载靠进程退出，而非恢复安装目录。

地址与更多逆向证据见原始工作文档，不包含在此发布包中的游戏数据或 dump。
