# First Light VR

《007 First Light》Windows 版的社区 VR 模组项目。**0.1.0-preview.1 是开发者预览。** 当前玩家能运行的是 SteamVR 虚拟大屏幕。进入关卡后，画面也会留在大屏幕上。游戏内同帧双目和菜单自动切换仍在开发中。

**English.** This developer preview contains a SteamVR theatre for the game window and an offscreen D3D12 stereo test. Gameplay still appears on the flat screen. Native stereo integration and the 120 FPS performance target are open work.

## 使用大屏幕

1. 准备 Windows 10 1903 或更新版本、SteamVR，以及能在 SteamVR 中正常追踪的头显。
2. 下载并解压完整的 Windows x64 ZIP 到独立文件夹。保留 `bin` 里的 EXE 和 DLL 在同一个目录。[GitHub Releases](https://github.com/gjc9620/007-first-light-vr/releases)
3. 启动 SteamVR，把游戏设为窗口或无边框窗口，按平常的方式打开游戏。运行 `bin\FirstLightVR.exe`。窗口捕获使用 SDR，首次测试请使用 SDR 输出。
4. 面朝希望放置屏幕的方向。程序取得有效的头显姿态和第一张窗口纹理后，会在正前方约 2.4 米处放置宽 3.2 米的大屏幕。使用原来的键鼠或手柄操作游戏。按 **F8** 可以重新居中。
5. 保持游戏窗口展开。最小化会隐藏大屏幕。在程序控制台按 **Ctrl+C** 退出，卸载时删除解压的目录即可。

运行时只捕获 `007FirstLight.exe` 的窗口。游戏通过自己的 D3D12 渲染器出图，大屏幕程序通过 Windows Graphics Capture 获取 SDR 窗口纹理，再用 D3D11 提交 SteamVR overlay。窗口捕获不会提供左右眼各自的几何画面。

## 验证与故障排查

在解压目录打开 PowerShell。以下检查分别覆盖窗口捕获、头显运行时和双目渲染测试。

| 命令 | 检查内容 |
| --- | --- |
| `.\bin\FirstLightVR.exe --probe` | 查询系统捕获支持、SteamVR 安装、头显检测和游戏窗口。头显检测与有效追踪是两个不同的检查。 |
| `.\bin\FirstLightVR.exe --self-test` | 短暂显示测试色块，通过 GPU 抓取并读回像素。无需运行游戏或头显。 |
| `.\bin\FirstLightVR.exe --test-game-capture` | 在游戏打开时读回真实窗口的宽高和亮度范围。请使用有画面且未最小化的窗口。 |
| `.\bin\FirstLightVR.exe --test-theatre` | 在游戏和 SteamVR 打开时检查头显追踪及 overlay 提交。成功后关闭测试 overlay。 |
| `.\tools\FirstLightVR-Sim.exe` | 后台无窗口、无音频的 D3D12 WARP 双目测试。输入为合成几何场景。 |

若控制台停在等待窗口，先用 `--probe` 检查游戏是否已打开。若窗口捕获成功而屏幕未出现，请查看头显追踪状态，正视前方按 F8，再运行 `--test-theatre`。报告问题时请附上程序输出、游戏版本、Windows 版本、显卡与头显型号。

## 最高画质与 120 FPS

项目目标是在游戏的一次模拟更新内，按头显的左右眼姿态和投影各渲染一个独立视图。120 FPS 对应每秒 **120 对**新眼图，每对约 **8.33 ms**。当前没有游戏内帧时间数据。程序不改写画质设置。

性能验收采用 Ultra 预设、硬件支持的最高光照与路径追踪档，并记录每眼实际分辨率、渲染比例和抗锯齿模式。关闭帧生成，记录游戏帧、重投影和漏帧。头显设为 120 Hz 后也需要在真实关卡内验证。早期预览的合成场景用于几何正确性测试。[IO Interactive 的画质说明](https://ioi.dk/007firstlightgame/patch-notes/2026/1-2-2-game-update)

## 源码构建

使用 x64 MSVC、CMake 3.22 或更新版本以及 Windows SDK 10.0.26100 或更新版本。首次配置需要网络来下载固定版本的 Valve OpenVR 头文件、导入库、运行库和许可证，CMake 会逐文件校验 SHA-256。

```powershell
cmake -S . -B ../FirstLightVR-build -A x64
cmake --build ../FirstLightVR-build --config Release --parallel
.\scripts\package.ps1 -BuildDirectory ../FirstLightVR-build -OutputDirectory ../dist
```

| 目录 | 内容 |
| --- | --- |
| `src/` | Windows 窗口捕获、SteamVR 大屏幕、D3D12 眼图验证及场景提交接口 |
| `tests/` | 独立的离屏双目几何测试 |
| `scripts/`、`cmake/` | 本机构建和可校验的 ZIP 打包 |
| `docs/` | Retail 适配调查与测试范围 |

源码包与玩家 ZIP 独立发布。ZIP 中附有 Valve OpenVR 许可证，游戏由玩家自行安装。First Light VR 是独立社区项目，与 IO Interactive、Amazon MGM Studios 及 Valve 无隶属关系。
