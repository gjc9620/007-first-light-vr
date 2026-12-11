# First Light VR

《007 First Light》Windows 版社区 VR 模组。**0.1.0-preview.3 是供测试者使用的实验版。** 包含 SteamVR 菜单大屏幕和专用于 Retail **1.4.0.0** 的游戏内双目插件。插件请求引擎的原生立体模式，从同一张游戏渲染纹理取出左、右两层，分别提交给头显。已用模拟手柄进入冰岛序章，并验证 SteamVR 的 Null 模拟头显能接收真实游戏窗口的大屏幕纹理。真实关卡的双眼画面、菜单与双目之间的切换、最高画质下的 120 对新眼图/秒仍待验证。

**已知崩溃（preview.3）。** 在冰岛序章载入前按 F9 开启双目后，Retail 1.4.0.0 创建了两个眼相机。SteamVR Null 头显返回 63 mm 眼距，随后游戏在首次双眼提交前退出。使用菜单大屏幕时可保持 F9 关闭。

**English.** This experimental build includes a SteamVR theatre and a version-locked native stereo plugin for Retail 1.4.0.0. It requests the engine's stereo renderer and submits the two slices of one resolved color texture. Offscreen geometry and transfer tests pass. The release theatre submitted the real game window to SteamVR using its Null HMD driver. Live mission stereo output, menu transitions and Ultra at 120 FPS remain unverified. [English setup guide](docs/setup-en.md)

本版修复了引擎已完成一帧、插件却可能一直等待的情况。插件会检查关卡里的左右眼相机；两眼槽位都为空时，尝试加载游戏自带的双眼相机模板。它会等到两眼都进入渲染流程再提交画面。启用双目后，大屏幕程序停止抓取游戏窗口；返回菜单时重新抓取。

## 安装游戏内双目插件

1. 使用 64 位 Windows、SteamVR、可用头显和 PC Retail **1.4.0.0**。在 PowerShell 运行 `Get-FileHash .\007FirstLight.exe`，与测试记录中的 SHA-256 核对。插件会在启动时自行校验版本。[版本与验证记录](docs/verification.md)
2. 下载与插件匹配的 **ZKntSDK e4af600 Release**，将其中的 `Retail` 内容放入游戏的 `Retail` 目录。上游构建附件到期后，可用同一提交按上游说明构建。[固定版本 ZIP](https://nightly.link/OrfeasZ/ZKntSDK/actions/artifacts/11543069704.zip) · [上游构建记录](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759) · [固定版本源码与安装说明](https://github.com/OrfeasZ/ZKntSDK/tree/e4af60005b340b6b36c6fc3d532766b5396de7f8)
3. 从本模组 ZIP 将 `integrations\zknt\mods\FirstLightNativeStereo.dll` 复制到游戏的 `Retail\mods\`。把本包的 `bin`、`tools` 和文档留在独立文件夹。大屏幕程序与游戏自带的 OpenVR DLL 分开放置。
4. 按下文启动大屏幕和游戏。按 **Esc 下方的键** 打开 SDK 面板，启用 **FirstLightNativeStereo**，关闭面板。保持游戏窗口有焦点，按 **F9** 开启实验双目。再次按 F9 可关闭。视角和角色操作继续使用游戏原有输入。当前适配器使用头显眼距和引擎原生相机，未接入转头或位置追踪来驱动游戏相机。
5. 插件监听游戏开始与停止、暂停与恢复、开场过场开始与结束，并检查本地角色和游戏时间。左右眼成功提交后，大屏幕自动隐藏；暂停、离开关卡或关闭双目时，大屏幕恢复。请重点检查不暂停游戏的界面，它们可能继续显示双目画面。头显的非对称视锥和倾斜屏幕校准也待验证。[原生插件说明](docs/native-stereo.md)

卸载游戏内插件时，先关闭游戏，再移除 `Retail\mods\FirstLightNativeStereo.dll`。需要继续使用其他模组时可以保留 ZKntSDK。

## 保存同帧双眼截图

双目已开启时，在游戏窗口按 **Ctrl+Shift+F7**。下一次 SteamVR 成功接收双眼后，插件会把这一对原始眼图保存到 **`%LOCALAPPDATA%\FirstLightVR\captures`** 下的独立文件夹。按住快捷键只会请求一次。SDK 日志会报告保存结果。

`left.png` 和 `right.png` 保留各眼的完整分辨率与原始 8 位 RGB、alpha 通道，使用无损 PNG 压缩。文件保留提交给 SteamVR 的 Gamma 色值，不进行色调映射；头显镜片校正和合成器叠加层在后续显示步骤中处理。`frame.json` 记录模组观察到的提交序号、引擎缓冲槽、每眼尺寸和源纹理格式。截图只写入本机，是否分享由你决定。

只有按键请求会额外排入全帧 GPU 读回。后台完成编码并写好三个文件后，整组截图才会出现在最终目录。写盘失败会记录到日志，双目继续运行。测量 120 FPS 时请把截图操作与计时区间错开。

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
| `.\tools\FirstLightVR-Sim.exe` | 后台无窗口、无音频的 D3D12 WARP 双目几何测试。输入为合成场景。 |
| `.\tools\FirstLightVR-Sim.exe --array-enhanced` | 用引擎采用的 D3D12 增强屏障拆分双层纹理，逐像素检查左右眼顺序、方向和内容更新。 |

若控制台停在等待窗口，先用 `--probe` 检查游戏是否已打开。若窗口捕获成功而屏幕未出现，请查看头显追踪状态，正视前方按 F8，再运行 `--test-theatre`。报告问题时请附上程序输出、游戏版本、Windows 版本、显卡与头显型号。

## 最高画质与 120 FPS

项目目标是在游戏的一次模拟更新内，按头显的左右眼姿态和投影各渲染一个独立视图。120 FPS 对应每秒 **120 对**新眼图，每对约 **8.33 ms**。在 RTX 5090 D 上，用游戏菜单将路径追踪设为“高”、关闭 DLSS 帧生成，在冰岛峡谷静止采样 9.93 秒，1920 × 1080 游戏窗口平均提交 **73.63 帧/秒**，P95 帧间隔 **15.78 ms**。这段桌面对照在启用游戏双目前采集。最高画质下的双目帧时间仍待实测。模组本身保留玩家的画质设置。[实测记录](docs/verification.md)

SDK 日志每五秒给出成功提交的眼对数/秒、同期观测到的游戏时间更新次数/秒、提交间隔的 P95、P99 和最大值，以及 SteamVR 在这段时间的重投影和掉帧计数。游戏时间更新与眼对提交独立统计；确认每张眼图对应的模拟帧还需要关卡捕获。

性能验收在游戏图形菜单选择 **Ultra**。硬件支持时将 **Path Tracing** 调为 **High**；支持 DLAA 时选择 DLAA，记录每眼实际分辨率、渲染比例和抗锯齿模式。关闭 DLSS / FSR 帧生成。头显设为 120 Hz，在真实关卡记录原生眼对、应用帧时间、重投影和漏帧。[IO Interactive 的画质说明](https://ioi.dk/007firstlightgame/patch-notes/2026/1-2-2-game-update)

## 源码构建

使用支持 C++23 的 x64 MSVC、CMake 3.22 或更新版本以及 Windows SDK 10.0.26100 或更新版本。首次配置下载固定版本的 OpenVR 和 ZKntSDK 编译依赖；OpenVR 的单文件下载会校验 SHA-256。

```powershell
cmake -S . -B ../FirstLightVR-build -A x64 -DFLVR_BUILD_ZKNT_PLUGINS=ON
cmake --build ../FirstLightVR-build --config Release --parallel
.\scripts\package.ps1 -BuildDirectory ../FirstLightVR-build -OutputDirectory ../dist
```

| 目录 | 内容 |
| --- | --- |
| `src/` | Windows 窗口捕获、SteamVR 大屏幕、D3D12 眼图验证及场景提交接口 |
| `integrations/` | Retail 原生 VR 设备适配器和开发用相机探针 |
| `tests/` | 独立的离屏双目几何测试 |
| `scripts/`、`cmake/` | 本机构建和可校验的 ZIP 打包 |
| `docs/` | Retail 适配调查与测试范围 |

First Light VR 源码使用 GPL-3.0-or-later，第三方组件按各自许可证分发。GitHub Release 提供此版本的源码和 Windows ZIP，ZIP 的 `licenses` 目录收录相应许可。游戏由玩家自行安装。First Light VR 是独立社区项目，与 IO Interactive、Amazon MGM Studios 及 Valve 无隶属关系。
