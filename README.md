# First Light VR

《007 First Light》Windows 版社区 VR 模组。打开主菜单或暂停时，SteamVR 在头显前方显示一块大屏幕。进入可操作的剧情后，两台游戏相机在同一渲染帧分别绘制左右眼。沿用原版手柄或键鼠。当前发布通道为 **0.1.0-preview.5 实验预览**。[下载 Windows x64 ZIP](https://github.com/gjc9620/007-first-light-vr/releases) · [English setup](docs/setup-en.md)

## 安装

1. 准备 Windows 10 1903 或更新版、SteamVR、能正常追踪的头显，以及游戏的 Windows x64 Retail **1.4.0.0**。目前适配一个经过校验的游戏构建。以 SDR 窗口或无边框模式启动游戏，菜单大屏需要可见的游戏窗口。
2. 退出游戏。将匹配的 ZKntSDK 发布档解压到游戏安装目录，保留目录结构。确认 `Retail\ZKntSdk.dll` 与 `Retail\007FirstLight.exe` 在一起。本版按提交 `e4af600` 的插件接口编译。[测试过的上游构建](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759) · [固定版本源码](https://github.com/OrfeasZ/ZKntSDK/tree/e4af60005b340b6b36c6fc3d532766b5396de7f8)
3. 将本项目 ZIP 完整解压到独立目录，在解压目录中打开 PowerShell。把以下路径替换成同时包含 `Retail` 和 `Runtime` 的游戏目录。

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Install -GameDirectory 'D:\Games\007 First Light'
```

4. 启动 SteamVR，待头显追踪就绪后正常启动游戏。插件随游戏加载，并启动大屏幕程序。菜单默认显示为宽 3.2 米、距头显约 2.4 米的大屏。进入关卡后自动切换；暂停时自动恢复大屏。

| 操作 | 用途 |
| --- | --- |
| **F8** | 面向想放置菜单的位置，重新居中大屏。 |
| **F9** | 开关关卡双目。关闭后可以用大屏继续游戏。 |
| **Ctrl + Shift + F7** | 在关卡中请求一次左右眼读回，保存到 `%LOCALAPPDATA%\FirstLightVR\captures`。 |

玩家继续使用原版控制器移动、瞄准和转动镜头。关卡相机跟随游戏视角，当前预览尚未接入头部六自由度操控与体感手柄动作。

## 性能与已测范围

性能目标是最高画质下每秒 120 对全新的关卡眼图，每对的预算为 8.33 毫秒。冰岛 A2 营房的一次连续双目实测为 **12.00 秒内 720 对，约 60.01 对/秒**。测试机为 RTX 5090 D，驱动 617.14，路径追踪“高”、DLSS 帧生成关闭。该次每眼游戏图为 960 × 704，SteamVR 使用 Valve Null 模拟头显。后续逐帧检查还关联了两台相机的原生绘制序号、左右原色变化和两次成功提交。[完整测试口径](docs/verification.md)

手柄实玩覆盖冰岛开场水下交互、海滩、峡谷、山洞、营地与 A2、A4 营房。部分区段只检查了游戏窗口。在 A4 营房，从 SteamVR 合成器录到了实际显示的独立左右眼。测试的模拟头显使用 90° 垂直视场，游戏内看到的暗部颗粒和光照与桌面有差异。原版部分交互提示只在桌面与大屏显示，按 F9 可在关卡中查看提示。实体头显、后续任务以及最高画质下稳定 120 对/秒仍待验证。

## 检查与卸载

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Status -GameDirectory 'D:\Games\007 First Light'
powershell -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Uninstall -GameDirectory 'D:\Games\007 First Light'
```

安装和卸载前请退出游戏。安装器保留原配置及登记的备份。遇到未知游戏构建、已被占用的资源包槽位或文件冲突时会列出原因。安装状态保存在游戏目录的 `.FirstLightVR` 中，卸载会用到它。旧版原生预览应先退出游戏，再运行本版安装器。

只有大屏时，可查看 `Retail\ZKntSDK.log` 中的插件加载、相机状态、眼图提交计数与 SteamVR 的返回码。想单独使用或排查大屏，可在解压目录运行 `bin\FirstLightVR.exe --probe` 或 `--test-game-capture`。故障报告请附游戏版本、显卡和驱动、头显、发生问题的关卡及日志节选。

## 文件和构建

| 发行目录 | 内容 |
| --- | --- |
| `bin/` | SteamVR 大屏及 OpenVR 运行库 |
| `plugins/` | 游戏内双目插件及校验文件 |
| `assets/scene-camera/` | 本项目自制的双目相机实体包 |
| `scripts/` | 安装、状态查询和卸载 |
| `tools/`、`docs/`、`licenses/` | 离屏自测、技术与测试文档、许可证 |

源码中，`integrations/scene-camera/` 包含游戏相机适配，`src/` 包含大屏与渲染组件。需要 x64 MSVC、CMake 3.22 或更新版本及 Windows SDK 10.0.26100 或更新版本。打包命令会编译 Release，运行 CTest，生成 ZIP 和 SHA-256。

```powershell
.\scripts\package.ps1 -BuildDirectory ..\FirstLightVR-build -OutputDirectory ..\dist
```

本项目采用 GPL-3.0-or-later。游戏须由玩家自行安装。第三方组件使用各自许可证。本项目与 IO Interactive、Amazon MGM Studios 及 Valve 无隶属关系。
