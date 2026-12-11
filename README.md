# First Light VR

《007 First Light》Windows 版社区 VR 模组。**0.1.0-preview.4 提供 SteamVR 大屏幕。** 游戏的菜单、过场和关卡都会显示在头显前方的虚拟屏幕上，可以用游戏原有的手柄或键鼠游玩。关卡同帧双目仍在开发，本包的关卡画面为单视图。[English setup](docs/setup-en.md) · [版本下载](https://github.com/gjc9620/007-first-light-vr/releases)

| 功能 | preview.4 状态 |
| --- | --- |
| 菜单大屏幕 | 已在真实 Retail 1.4.0.0 窗口与 SteamVR Null 模拟头显上验证。 |
| 屏幕定位 | 默认宽 3.2 米，置于头显前方约 2.4 米。按 **F8** 重新居中。 |
| 游戏同帧双目 | 实验中的两个关卡相机已取得约 63 mm 的世界空间眼距。真实关卡的成对彩色眼图仍待验证。 |
| 最高画质 120 FPS | 目标为每秒 120 对独立新眼图，每对预算约 8.33 ms。目前没有达到目标的关卡实测。 |

## 安装与运行

1. 准备 Windows 10 1903 或更新版、SteamVR、支持位置追踪的头显和已安装的游戏。测试采用 SDR、窗口模式，支持无边框窗口。
2. 将整个 Windows x64 ZIP 解压到独立文件夹，让 `bin/FirstLightVR.exe` 与同目录的 `openvr_api.dll` 保持在一起。全新安装大屏幕只需这个文件夹。
3. 启动 SteamVR，等待头显追踪就绪，再启动游戏和 `bin/FirstLightVR.exe`。正视希望放置屏幕的位置，按 **F8** 可以重新居中。所见内容来自游戏窗口，头部移动可以观察虚拟屏幕，角色视角继续使用游戏手柄或鼠标控制。
4. 最小化游戏会隐藏大屏幕，恢复窗口后重新抓取。在大屏幕程序的控制台按 **Ctrl+C** 退出。卸载时删除解压的文件夹即可。

### 从 preview.1、.2 或 .3 升级

先退出游戏和大屏幕程序。如果曾安装 `Retail/mods/FirstLightNativeStereo.dll`，移除旧 DLL，或用新包里 `integrations/zknt/mods/` 的同名文件替换它。旧版 F9 路径在冰岛首次提交左右眼前会使游戏退出。新 DLL 仅在 ZKntSDK 日志中报告兼容性检查结果。**preview.4 的操作键是 F8，大屏幕无需 ZKntSDK。**

## 验证与故障排查

在解压目录运行以下 PowerShell 命令。游戏窗口要保持展开。

| 命令 | 可以检查什么 |
| --- | --- |
| `.\bin\FirstLightVR.exe --probe` | Windows 窗口捕获支持、SteamVR 安装、头显检测和游戏窗口。 |
| `.\bin\FirstLightVR.exe --self-test` | 在本机生成测试窗口并读回像素。 |
| `.\bin\FirstLightVR.exe --test-game-capture` | 从已打开的真实游戏窗口读回图像，报告分辨率与采样亮度范围。 |
| `.\bin\FirstLightVR.exe --test-theatre` | 检查头显追踪、真实游戏窗口的纹理提交及大屏幕显示，随后关闭测试屏幕。 |
| `.\tools\FirstLightVR-Sim.exe` | 无窗口、无音频的 D3D12 离屏双目几何自测。测试图包含带遮挡的前后景。 |

若一直等待窗口，先用 `--probe` 检查游戏窗口，再用 `--test-game-capture` 检查图像。若纹理有效但头显中看不到大屏幕，确认 SteamVR 已取得有效头显位置，面向屏幕方向，按 F8 并运行 `--test-theatre`。提交问题时请附游戏版本、Windows 版本、显卡、驱动、头显型号及这些命令的输出。

## 实际测到了什么

用模拟 Xbox 手柄进入离线剧情，完成冰岛三次水下摇杆交互，上岸后从海滩走到峡谷，并触发高草教程。真实 SteamVR 合成器使用 Valve Null 模拟头显接收了游戏窗口的大屏幕纹理。另一次检查中，两轮隐藏并恢复大屏幕后，合成器都重新接收了游戏窗口。实体头显舒适度与全关卡覆盖仍待验证。[逐项测试记录](docs/verification.md)

在 RTX 5090 D、驱动 617.14、1920 × 1080 游戏窗口上，沿用初始画质设置的冰岛海滩，桌面平均提交 106.11 帧/秒。在冰岛峡谷使用游戏菜单开启最高档路径追踪“高”、关闭 DLSS 帧生成，静止采样 9.93 秒，桌面平均提交 73.63 帧/秒，P95 帧间隔 15.78 ms。两次采样的位置、设置和进程优先级均有差异。游戏双目帧率须用同一次模拟更新产生的两张关卡眼图单独测量。[渲染兼容性调查](docs/native-stereo.md)

## 文件与源码

| 发行包目录 | 内容 |
| --- | --- |
| `bin/` | 大屏幕程序和它需要的 OpenVR 运行库 |
| `tools/` | 双目几何和纹理传输自测 |
| `integrations/zknt/mods/` | 供旧版升级和开发者使用的兼容性诊断 DLL |
| `docs/`、`licenses/` | 安装说明、验证报告和组件许可证 |

源码的 `src/` 包含窗口捕获、SteamVR 提交及双目图像处理，`integrations/` 放游戏适配，`tests/` 放离屏验证，`scripts/` 和 `cmake/` 负责编译、测试和 ZIP 打包。构建需要 x64 MSVC（C++23）、CMake 3.22 或更新版，以及 Windows SDK 10.0.26100 或更新版。

```powershell
cmake -S . -B ../FirstLightVR-build -A x64 -DFLVR_BUILD_ZKNT_PLUGINS=ON
cmake --build ../FirstLightVR-build --config Release --parallel
.\scripts\package.ps1 -BuildDirectory ../FirstLightVR-build -OutputDirectory ../dist
```

First Light VR 源码采用 GPL-3.0-or-later。第三方组件按各自许可证分发。游戏由玩家自行安装。本项目为社区独立制作，与 IO Interactive、Amazon MGM Studios 及 Valve 无隶属关系。
