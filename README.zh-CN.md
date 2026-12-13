# First Light VR　·　OpenXR 社区测试版

[English](README.en.md) · [逐章实测](docs/chapter-input-26.md) · [技术说明](docs/openxr.md) · [源码](https://github.com/gjc9620/007-first-light-vr/tree/feature/openxr)

**0.1.0-dev.openxr.26 · Windows x64 · Retail 1.4.0.0**

菜单、暂停和识别到的过场显示在大屏。进入支持的场景后，游戏中的两台相机分别绘制同一帧的左右眼。沿用游戏原有的镜头、手柄和键鼠控制。暂不支持转头控制游戏镜头或体感手柄。

> **先试一小段。** 遇到黑墙、路面消失或字幕看不清，按 **F9** 切到原画大屏。第 8 章林道实测大面积缺失车身和路面，建议提前切到大屏。再次按 F9 恢复自动切换。

## 首次安装与更新

1. 退出游戏。使用 Windows 10 1903 或更高版本、支持 D3D12 的活动 OpenXR 运行时和可追踪的头显。小派用户可选择 **Pimax OpenXR**。关闭系统及游戏 HDR，使用 SDR 窗口或无边框模式。
2. 本包需要单独安装 **ZKntSDK**。登录 GitHub，在[已测试的构建页面](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759)的 Artifacts 中取得 `ZKntSdk-0.0.0-e4af600-Release`。保持其目录结构，解压到含 `Retail` 和 `Runtime` 的游戏根目录。确认 `Retail` 下的 `dinput8.dll`、`ZKntSDK.dll` 和 `ResourceLib_KNT.dll` 与游戏程序同目录。已装对应版本可略过。[版本与校验](docs/verification.md#target)
3. 把本模组 ZIP 整包解压到独立文件夹。打开该文件夹中的 PowerShell，替换首行游戏路径后执行。升级时保留原来的 `.FirstLightVR` 安装记录。

```powershell
$game = 'D:\Games\007 First Light'
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Install -GameDirectory $game -Runtime OpenXR -EyeResolution Headset -DesktopWindow Original
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Status -GameDirectory $game
```

4. 确认头显追踪正常，照常启动游戏。插件会自动加载。默认大屏宽约 3.2 米，位于前方约 2.4 米。画面可能在场景准备完毕后才转为双目。

## 操作与排错

| 需要做什么 | 操作 |
| --- | --- |
| 回正大屏 | 面向目标方向，使用同一只 XInput 手柄按下 **L3 → 松开 → L3**，或按 **F8**。建议间隔 0.2 至 0.4 秒。失去焦点时会取消未完成的双击。 |
| 临时查看原版界面 | **F9** 固定大屏。再次按下恢复自动模式。第 1 章出水后的操作提示可能只在大屏可见。 |
| 鼠标只能在小框里动 | 退出游戏，按上述命令安装，保留 `-DesktopWindow Original`。这会关闭模组自动缩窗。游戏自身仍可能捕获鼠标。 |
| 看不到画面 | 检查运行时、头显追踪、SDK 版本以及 `Retail\ZKntSDK.log`。游戏主窗口需要保持前台才能使用回正。 |
| 帧率过低 | `Headset` 使用运行时建议的分辨率。可在 SDK 菜单的 **VR eye resolution** 中选较低档。[计时方法](docs/stereo-pacing.md) |

## 实测边界

在 RTX 5090 D、DLAA、高路径追踪、关闭帧生成、每眼 3840 × 3552 的模拟 Dream Air 配置下，第 14 章走廊两轮各测 30 秒。90 Hz 和 120 Hz 时钟分别为每秒 **38.40 和 37.80 对新眼图**。原生 120 FPS 目标尚未达到。头显刷新率可能包含重复提交。

21 章均有独立取样，前 20 章游戏读到过模拟操作。第 18 章两个回答产生了不同的即时字幕，第 21 章检查到片尾开头。尚未完整通关，也未验完全部 CG、实体头显和实体手柄。部分场景有黑块、过曝、色偏或 HUD 缺失。测试手柄只用于内部验证，玩家无须安装虚拟设备。

## 卸载

退出游戏，在解压目录运行下方命令并替换示例路径。保留游戏目录中的安装记录，直到卸载成功。独立安装的 SDK 需按其自身说明管理。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Uninstall -GameDirectory 'D:\Games\007 First Light'
```

反馈时请说明头显、运行时、显卡、分辨率、章名与具体镜头，以及按 F9 后的变化。日志请先去除个人路径及账号信息。

社区项目，需自行安装游戏。模组使用 GPL-3.0-or-later，第三方组件遵循各自许可。[对应程序源码](https://github.com/gjc9620/007-first-light-vr/tree/91c484e54d2a2f3c0cdf674753d2ab1727fd6af7)。
