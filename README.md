# First Light VR

《007 First Light》Windows 版社区 VR 模组。主菜单和暂停菜单在 SteamVR 大屏上显示。在支持的剧情场景中，两台游戏相机分别绘制同一游戏帧的左右眼。玩家沿用原版手柄或键鼠。**0.1.0-preview.7 实验预览**会检查眼图内容，在双眼只剩相同天际线或大片纯色时自动切回大屏。[下载 Windows x64 ZIP](https://github.com/gjc9620/007-first-light-vr/releases) · [English setup](docs/setup-en.md)

## 安装

1. 准备 Windows 10 1903 或更新版、SteamVR、能正常追踪的头显，以及游戏的 Windows x64 Retail **1.4.0.0**。目前适配一个经过校验的游戏构建。以 SDR 窗口或无边框模式启动游戏，菜单大屏需要可见的游戏窗口。
2. 退出游戏。将匹配的 ZKntSDK 发布档解压到游戏安装目录，保留目录结构。确认 `Retail\ZKntSdk.dll` 与 `Retail\007FirstLight.exe` 在一起。本版按提交 `e4af600` 的插件接口编译。[测试过的上游构建](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759) · [固定版本源码](https://github.com/OrfeasZ/ZKntSDK/tree/e4af60005b340b6b36c6fc3d532766b5396de7f8)
3. 将本项目 ZIP 完整解压到独立目录，在解压目录中打开 PowerShell。把以下路径替换成同时包含 `Retail` 和 `Runtime` 的游戏目录。

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Install -GameDirectory 'D:\Games\007 First Light'
```

4. 启动 SteamVR，待头显追踪就绪后正常启动游戏。插件会自动加载。菜单默认显示在宽 3.2 米、距头显约 2.4 米的大屏上。进入关卡、两眼都取得可辨别的场景内容后自动转成立体。暂停时恢复大屏。

| 操作 | 用途 |
| --- | --- |
| **F8** | 面向想放置菜单的位置，重新居中大屏。 |
| **F9** | 开关关卡双目。关闭后可以用大屏继续游戏。 |
| **Ctrl + Shift + F7** | 在关卡中请求一次左右眼读回，保存到 `%LOCALAPPDATA%\FirstLightVR\captures`。 |

玩家继续使用原版控制器移动、瞄准和转动镜头。关卡相机跟随游戏视角，当前预览尚未接入头部六自由度操控与体感手柄动作。

## 选择每眼分辨率

首次安装默认使用 **Balanced**，每眼 960 × 704。要让游戏按 SteamVR 推荐的像素密度绘制每只眼，关闭游戏，从解压目录运行以下命令。已安装 preview.5 或 preview.6 的玩家也可使用同一命令升级。

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Install -GameDirectory 'D:\Games\007 First Light' -EyeResolution Headset
```

将末尾参数改为 `-EyeResolution Balanced` 即可恢复均衡档。省略参数会保留上次选择。游戏内也可通过 ZKntSDK 菜单的 **VR eye resolution** 切换。插件会在关卡中短暂显示大屏，重新创建两台相机，核对新眼图的归属、尺寸与双目绘制序号后恢复立体显示。选项保存在 `Retail\mods\FirstLightSceneStereo.ini`。

头显推荐档按光学裁切和可用显存选择眼图尺寸。从 preview.5 升级并重新启动后，在冰岛营帐中实际取得了两张独立的 **1500 × 1100** 游戏眼图，每眼像素数是均衡档的 **2.44 倍**。该次使用 Valve Null 模拟头显，垂直视场 90°、眼距 63 毫米。实体头显的推荐尺寸随设备而异。[分辨率与测试条件](docs/eye-resolution.md)

## 性能与已测范围

冰岛营帐使用头显推荐档时，SteamVR 在 **12.00 秒内接受 720 对，约 60.01 对/秒**。720 对的左右眼均有一致且递增的游戏渲染序号；其中 718 对还确认相邻帧的左右眼原始像素采样都发生了变化。测试使用 RTX 5090 D、驱动 617.14、路径追踪“高”，关闭 DLSS 帧生成。同时采集的桌面窗口呈现为 60.04 帧/秒。最高画质原生每秒 120 对新眼图是性能目标，每对预算为 8.33 毫秒。[完整测试口径](docs/verification.md)

新版在毛里塔尼亚沙漠用同一档位复测，11.99 秒成功提交 994 对，每秒 **82.92 对**；独立 SteamVR 镜像也录到了两眼。

在 17 个可玩剧情段分别做了手柄操作，4 个间章都看到了自然过渡。preview.6 的第 3–21 节累计采样 2058.69 秒，SteamVR 接受 123,919 对眼图，抽样中左右渲染序号不符为 0 次。各节样本的平均值为每秒 50.44–67.35 对，其中包含少数内容缺失的眼图。

逐关实测发现，不同地点的离屏画面质量差异很大。冰岛 A4 营房和毛里塔尼亚沙漠均录到了 SteamVR 合成器显示的独立左右眼。斯洛伐克林路出现过两眼只剩相同天空，伦敦办公室走廊出现过灰底黑线。另一些场景仍能画出人物，却缺少部分建筑、湿路反射或环境光照。遇到这种情况或需要查看完整 HUD 时，按 **F9** 可立即切回大屏。再次按 F9 恢复自动双目。[逐章实测](docs/campaign.md)

实测时原版启用了高路径追踪。原版主画面的部分光照和反射通道在双眼相机中缺失，双目画质仍有差距。90° 垂直视场的模拟头显验证了提交路径，实体头显的舒适度及最高画质下的持续 120 帧尚待实测。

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
