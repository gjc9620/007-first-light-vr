# First Light VR

> **OpenXR 开发版 dev.openxr.19**　请使用本分支构建的 ZIP。新装默认启用 OpenXR 和头显推荐分辨率。支持双击 **L3** 回正大屏，自动把[宽银幕过场和圆形取景](docs/letterbox.md)留在大屏。[小派 Dream Air 验证、运行日志与切换方式](docs/openxr.md) · [逐关过场测试](docs/cinematic-tests.md) · [English setup](docs/setup-en.md)
>
> **版本提示**　GitHub 上已发布的 preview.11 使用 SteamVR。以下 OpenXR 安装参数只适用于本开发版。
>
> 本分支还提供[30 秒逐帧计时](docs/stereo-pacing.md)、[光学裁边](docs/eye-resolution.md#optical-fit)、[双眼资源复用](docs/verification.md#eye-resource-reuse)、[菜单相机检测](docs/theatre-idle.md)与[夜景曝光补偿](docs/reference-exposure.md)。

《007 First Light》Windows 版社区 VR 模组。主菜单和暂停菜单在头显内的大屏上显示。OpenXR 模式在游戏内使用一个 D3D12 会话，保留原桌面窗口。在支持的剧情场景中，两台游戏相机分别绘制同一游戏帧的左右眼。玩家沿用原版手柄或键鼠。

**dev.openxr.19 更新**　第 5 节马耳他训练过场在片名附近曾闪出错误视角。新版在该检查点先收取当帧的原画采样，再判断大屏保护是否超时，允许短暂的采样停顿。第 19 节冰岸修正在 .16 的两轮完整记录中没有再出现提前投影，仍有空提交。[补测记录与限制](docs/cinematic-tests.md)

**dev.openxr.16 更新**　第 19 节冰岸结尾曾在快艇演出前短暂显示空景。新版只为这段过场延长首次全屏确认。其他检查点保留原来的等待时间。[冰岸切换记录](docs/cinematic-tests.md)

**dev.openxr.15 更新**　游戏短暂停顿后，若左右眼连续更新，且新原画确认已经恢复全屏，OpenXR 可以提前恢复双目。没有改动旧图的 300 毫秒时限。停顿期间仍可能出现空画面。[复现条件和局限](docs/openxr.md#devopenxr15-停顿后恢复双目)

**dev.openxr.14 更新**　第 12、13 节夜路太亮时，在游戏窗口按 **Ctrl + Shift + F5**，两眼一起降低 2.25 EV。再按一次恢复。菜单和过场大屏保持原亮度。旧版实验测光开启时曾出现显卡设备丢失，新版 OpenXR 会忽略该选项。[设置与限制](docs/reference-exposure.md) · [第 8 节林道黑块复测](docs/eye-lighting.md)

**dev.openxr.13 更新**　两个场景交接时，游戏有时会在黑色过渡画面的背后绘制下一台相机。新版只在连续确认原画接近全黑后延长启动大屏，避免提前露出场景。在实际游戏和模拟头显下，第 9、10、12、16 节的提前投影在复测时没有重现。第 9、12 节过渡附近仍各有两次空提交。[测试范围和限制](docs/openxr.md#devopenxr13-切换场景)

**逐关抽测**　.13 的 26 次隔离运行覆盖 21 个章节入口。第 18 节可以自然转到冰岸，第 21 节已看到滚动名单。水下 W 和配装确认未在本轮推进，尚未验证完整通关。[逐关结果](docs/cinematic-tests.md) · [逐次计数](docs/cinematic-tests.csv)

**.14 夜景复测**　两组夜路对照均观察到双眼亮度下降，路面依旧偏亮。第 13 节一轮有约 0.17 秒大屏回切。四轮游戏测试均正常退出。[实测范围和数据](docs/eye-lighting.md)

**试用前请注意**　目前仍有实际影响游戏体验的问题。第 3、5、8 节部分双目画面会缺少车身、人物或墙面细节，第 12、13 节的夜景有时太亮，双目可能看不到任务提示和字幕。第 16 节在一次隔离测试中加载崩溃，原因待查。按 **F9** 可以暂时使用原版画面。仍未完成实体头显、逐关连续通关或原生 120 FPS 验证。

**dev.openxr.12 更新**　第 1 节直升机后的暗转场可能提前露出灰色天空。本版在识别到开场的圆形取景、宽银幕过场和淡黑后延长大屏，并改善了暗场和自动保存图标出现时的黑边识别。在 .13 游戏复测中，水下 W 提示留在大屏，尚未验证上浮后的切换。遇到异常可按 **F9** 固定原画，再按一次恢复自动模式。[测试方法与限制](docs/openxr.md#devopenxr12-开场与暗场)

**dev.openxr.11 复测**　第 18 节三轮回答与两段对白全部保持大屏。第 19 节从独立检查点启动后恢复双目。第 21 节从墓园到滚动制作名单保持大屏。这些记录来自本机游戏和软件模拟头显。[详细数据](docs/openxr.md#devopenxr11-对话保持)

**dev.openxr.10 更新**　第 18 节游艇对话期间保留原画大屏，避免在两组选项之间切走字幕。大屏期间跳过暂时用不到的眼图转换。遇到缺字、画面偏暗或倒影缺失，可按 **F9** 查看原画，再按一次恢复自动切换。[适用条件与验证范围](docs/openxr.md#devopenxr10-游艇对话)

**dev.openxr.9 更新**　切入大屏时优先复制当前帧，退出时丢弃切换前的菜单图。稳定双目期间跳过不需要的菜单窗口检查。90 Hz 合成测试中，两版各切入大屏 8 次。从发出切换请求到模拟器收到首张大屏的中位时间由 36.37 毫秒降至 6.04 毫秒。第 18 节实测两轮选项期间共收到 2,763 次大屏提交，双目与空提交均为 0。[测试方法与限制](docs/openxr.md#devopenxr9-大屏切换)

**dev.openxr.8 更新**　OpenXR 会检查游戏里的回答选项是否可见，也会在主画面上识别第 18 节游艇的键盘选项。实测两轮回答期间，完整统计窗口各有 1,268 次大屏提交、0 次双目提交。第二轮刚出现的跨界窗口有 5 次空帧。若看不到选项或字幕，按 **F9** 强制显示大屏，再按一次恢复自动切换。[验证范围与已知限制](docs/letterbox.md)

**dev.openxr.7 更新**　当 OpenXR 仍在等待第二只眼的目标纹理时，共用队列可以继续处理桌面画面。两只眼仍要等同帧渲染完成才能复制。[延迟测试与限制](docs/openxr.md#两条-d3d12-队列的同步)

**dev.openxr.13 实测**　第 14 节行政楼层走廊，RTX 5090 D 以每眼 3840 × 3552、DLAA、高路径追踪、关闭帧生成运行。Dream Air 的 90 Hz 模拟时钟下每秒生成 **38.73 对新画面**。独立 120 Hz 实验时钟下为 **39.20 对/秒**。两轮各测 30 秒，均未达到原生 120 FPS。部分场景仍缺少反射、照明和 HUD。[实测条件与图层读回](docs/openxr.md#devopenxr13-走廊复测)

**加载风险**　第 18 节的两次额外模拟测试在加载游艇时崩溃，另两次成功进入。原因待查，尚未完成实体头显与全程通关验证。[测试条件和故障记录](docs/openxr.md#第-18-节游艇实测)

**0.1.0-preview.11 实验预览**修正了双眼画面横向偏窄的问题。跨房间移动时，每次游戏更新都会重新应用双眼投影，减少人物和室内结构消失的情况。桌面可选自动缩窗，眼图分辨率保持不变。第 14 节打开三装置配装轮时自动显示原版大屏。关卡双眼只剩相同天际线或大片纯色时，也会切回大屏。大屏直接读取游戏已绘制的 SDR 原画，保留菜单、字幕和 HUD。

[旧版 preview.11 Windows x64 ZIP，仅 SteamVR](https://github.com/gjc9620/007-first-light-vr/releases/download/v0.1.0-preview.11/FirstLightVR-0.1.0-preview.11-win64.zip) · [English setup](docs/setup-en.md)

**预览版限制**　第 14 节实测恢复了电梯乘员和走廊，但面部或地板仍可能过亮。部分关卡会缺少建筑、光照或 HUD，过场的镜头与亮度也可能不同。按 **F9** 可以随时查看原画。当前测试使用真实游戏与模拟头显。[大屏技术说明](docs/native-theatre.md)

**OpenXR 游戏实测**　首个开发包在 RTX 5090 D 上运行第 11 节停车场景，游戏原生双眼各 **3840 × 3552**，30 秒内提交 1,371 个不同渲染序号，平均 **45.70 对/秒**。头显由 90 Hz 模拟器代替。车尾过暗，双目缺少原版任务提示，需要时按 **F9**。本版增加简报进入时的大屏等待。[实测条件与已知问题](docs/openxr.md#验证范围)

**第 9 节对话复测**　dev.openxr.5 在实际游戏的带字幕对话和随后的带黑边镜头中维持大屏。181 秒的观测窗内共记录 14,799 次大屏提交和 0 次双目提交。窗口结束时原画仍有黑边。这轮没有看到过场结束。[.13 的后续复查](docs/cinematic-tests.md)记录到葬礼转入办公室，约 285 秒恢复双目，过渡附近有两次空提交。

**同机位对照**　dev.openxr.3 在第 11 节相同停车点测得双目 **46.93 对/秒**、游戏 Present **46.90 次/秒**，F9 大屏时游戏 Present **82.07 次/秒**。保持每眼 3840 × 3552、原窗口和相同游戏画质。[计时及简报切换记录](docs/openxr.md#devopenxr3-同机位对照)

**早期 SteamVR 分支实测**　在 1920 × 1080 主画面下，开启光学裁边后，第 11 节停车点 30 秒内提交了 1,841 对独立眼图，平均 61.37 对/秒。相同停车点完整宽度为 59.73 对/秒。使用 SteamVR 模拟头显，未达到最高画质原生 120 对/秒。[测量和图像限制](docs/eye-resolution.md#chapter-11-parked-vehicle)

## 安装

1. 准备 Windows 10 1903 或更新版、支持 D3D12 的 OpenXR 运行时、能正常追踪的头显，以及游戏的 Windows x64 Retail **1.4.0.0**。目前适配一个经过校验的游戏构建。使用 SDR 窗口或无边框模式。大屏从游戏交换链读取 8 位 SDR 原画。请关闭系统及游戏 HDR。
2. 退出游戏，登录 GitHub，在指定构建页面的 **Artifacts** 下载原版 `ZKntSdk-0.0.0-e4af600-Release`。将其解压到游戏安装目录，保留目录结构，确认 `Retail\dinput8.dll`、`Retail\ZKntSDK.dll` 和它依赖的 `Retail\ResourceLib_KNT.dll` 均与 `007FirstLight.exe` 在一起。插件会校验此版 SDK 宿主的二进制指纹。[测试过的上游构建](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759) · [上游固定版本说明](https://github.com/OrfeasZ/ZKntSDK/blob/e4af60005b340b6b36c6fc3d532766b5396de7f8/README.md#building) · [原包和宿主 SHA-256](docs/verification.md#target)
3. 将本分支构建的 `FirstLightVR-0.1.0-dev.openxr.19-win64.zip` 完整解压到独立目录，在解压目录中打开 PowerShell。把以下路径替换成同时包含 `Retail` 和 `Runtime` 的游戏目录。

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Install -GameDirectory 'D:\Games\007 First Light' -Runtime OpenXR -EyeResolution Headset -DesktopWindow Original
```

4. 确认活动 OpenXR 运行时和头显追踪均已就绪。小派用户可选择 Pimax OpenXR。正常启动游戏。插件会自动加载。菜单默认显示在宽 3.2 米、距头显约 2.4 米的大屏上。进入关卡、两眼都取得可辨别的场景内容后自动转成立体。暂停时恢复大屏。

| 操作 | 用途 |
| --- | --- |
| **L3 → 松开 → L3** 或 **F8** | 面向想放置菜单的位置，重新居中大屏。 |
| **F9** | 开关关卡双目。关闭后可以用大屏继续游戏。 |
| **Ctrl + Shift + F6** | 开发版中开启 `frame_timing=true` 后，在前台游戏记录 30 秒逐对提交和转换时间。 |
| **Ctrl + Shift + F5** | 仅限 OpenXR。在默认亮度和夜景补偿之间切换，持续到再次切换或退出游戏。 |
| **Ctrl + Shift + F7** | 在关卡中请求一次左右眼读回，保存到 `%LOCALAPPDATA%\FirstLightVR\captures`。 |

玩家继续使用原版控制器移动、瞄准和转动镜头。关卡相机跟随游戏视角，当前预览尚未接入头部六自由度操控与体感手柄动作。

## 选择每眼分辨率

首次安装使用 **Headset**。升级默认保留显式选择。要让游戏按 OpenXR 推荐的像素密度、视场和显存预算绘制双眼，退出游戏，在开发版解压目录运行以下命令。

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Install -GameDirectory 'D:\Games\007 First Light' -Runtime OpenXR -EyeResolution Headset
```

将末尾参数改为 `-EyeResolution Balanced` 即可使用每眼 960 × 704 的均衡档。省略参数会保留上次选择。游戏内也可通过 ZKntSDK 菜单的 **VR eye resolution** 切换。插件会在关卡中短暂显示大屏，重新创建两台相机，核对新眼图的归属、尺寸与双目绘制序号后恢复立体显示。选项保存在 `Retail\mods\FirstLightSceneStereo.ini`。

头显推荐档按光学裁切和可用显存选择眼图尺寸。从 preview.5 升级并重新启动后，在冰岛营帐中实际取得了两张独立的 **1500 × 1100** 游戏眼图，每眼像素数是均衡档的 **2.44 倍**。该次使用 Valve Null 模拟头显，垂直视场 90°、眼距 63 毫米。实体头显的推荐尺寸随设备而异。[分辨率与测试条件](docs/eye-resolution.md)

## 用手柄回正大屏

请让游戏主窗口保持在前台。切到其他程序或运行时失去输入焦点时，模组停止读取 F8 和手柄，同时取消半次双击和等待追踪恢复的回正请求。返回游戏时请先松开按键。在同一个支持 XInput 的手柄上，450 毫秒内按下两次左摇杆，中间需要松开一次。长按不会连续触发。支持四个独立的手柄槽位，断开手柄或切出游戏会清除未完成的双击。使用其他类型的控制器时，需要让系统向模组提供 XInput 输入，也可以用 F8。

大屏会放在头显朝向的正前方约 2.4 米处，保持水平。双目游戏期间也能更新大屏位置，下一次打开菜单时可见。回正只作用于大屏，关卡仍由原版镜头控制，运行时的房间坐标不变。模组不拦截 L3，游戏原有的摇杆按键动作仍可能触发。头显短暂丢失追踪时会在 1.5 秒内重试。

## SteamVR 可选自动缩窗

OpenXR 固定保留原版窗口，不运行缩窗伴随程序。以下选项仅适用于显式切换到 SteamVR 的玩家。

**当前源码的前台保护**　只在游戏主窗口位于当前输入桌面的前台、系统光标可在整个桌面移动且窗口没有捕获鼠标时，才允许自动缩窗。切到另一个程序后，恢复窗口大小会等到切回游戏。F8 也只在游戏位于前台时生效。这些变更尚未包含在上方的 preview.11 下载包中。

如果启动后鼠标只能在小范围内移动，先退出游戏并使用 `-DesktopWindow Original` 关闭自动缩窗。模组不会主动改变系统光标边界。游戏本身或其他程序仍可能捕获鼠标。

原版游戏会同时绘制一张桌面画面。若使用普通的 **16∶9 可调整窗口**，可以减小这张画面的开销。关闭游戏后运行以下命令，启用头显推荐分辨率和自动缩窗。

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Install -GameDirectory 'D:\Games\007 First Light' -Runtime SteamVR -EyeResolution Headset -DesktopWindow Compact
```

当游戏窗口的客户区至少为 1280 × 720、与游戏保存的尺寸相符，且双目已连续生效 1.5 秒，伴随程序将桌面画面缩至 960 × 540。回到菜单、暂停或按 F9 切换大屏时，窗口会恢复原尺寸。切换期间游戏会重建桌面画面，可能短暂显示大屏。最大化、无边框和全屏模式下会沿用原尺寸。

正常从小窗退出时，伴随程序会检查游戏保存的尺寸。如仍是自动设置的 960 × 540 且没有其他游戏实例，就尝试写回原尺寸。强制结束伴随程序或在刚刚缩窗时退出，可能需要在游戏内手动调回窗口大小。

首次安装默认使用原窗口。将命令末尾改为 `-DesktopWindow Original` 可以关闭自动缩窗。省略此项会保留上次选择。[桌面窗口与性能对照](docs/desktop-window.md)

## 在自己的机器上测双目帧率

先进入一个稳定的双目场景。在解压目录再开一个 PowerShell 窗口运行以下命令，然后继续游戏。测量只读取 `Retail\ZKntSDK.log` 新写入的记录。默认等待 7 条连续有效记录，稳定后约需 12 秒。要测约 32 秒，在命令末尾加 `-Samples 17`。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\measure-stereo.ps1 -GameDirectory 'D:\Games\007 First Light'
```

| 结果 | 如何理解 |
| --- | --- |
| `AcceptedPairsPerSecond` | 每秒成功提交的新同帧左右眼对数。OpenXR 重复提交不计入。桌面帧率和头显刷新率另行统计。 |
| `AcceptedWithBothGridsChanged` | 与前一渲染帧相比，两眼采样网格都有变化且提交成功的对数。静止时这个数可能较小。 |
| `MismatchedSerials` | 左右眼渲染序号不匹配的次数。正常应为 0。 |
| `BusySkips` | 提交路径忙时跳过的次数。 |

若超时，请确认已进入持续双目模式。遇到菜单、重建相机、日志重启或提交中断时，脚本会重新收集连续记录。测量结果不能判断画面是否完整。对照同一检查点时，请同时记录显卡、游戏画质、桌面尺寸和每眼分辨率。

## 早期 SteamVR 版本的性能与已测范围

在毛里塔尼亚沙漠停车后，以 RTX 5090 D、驱动 617.14 和每眼 1500 × 1100 的模拟头显测试。以下各组均使用高路径追踪、较高模拟质量并关闭帧生成。

| 模组版本与原版抗锯齿 / 缩放 | 成功提交的同帧眼图对 | 原版窗口 |
| --- | ---: | ---: |
| **preview.11 · NVIDIA DLAA**，桌面 960 × 540，每眼 1500 × 1100，每次游戏更新都应用双眼投影 | **83.83 对/秒**（32.004 秒，2683 对） | 83.75 帧/秒 |
| preview.10 · NVIDIA DLAA，桌面自动缩至 960 × 540，每眼保持 1500 × 1100 | **81.42 对/秒**（32.01 秒，2606 对） | 81.49 帧/秒 |
| preview.9 · NVIDIA DLAA，关闭五个开发探针，主画面 1920 × 1080 原生输入与输出 | **64.20 对/秒**（31.99 秒，2054 对） | 64.17 帧/秒 |
| preview.9 · NVIDIA DLAA，此前同一停车点的短测 | 64.37 对/秒（11.99 秒，772 对） | 64.32 帧/秒 |
| preview.8 · NVIDIA DLAA，主画面 1920 × 1080 原生输入与输出 | **65.00 对/秒**（12.00 秒，780 对） | 65.12 帧/秒 |
| preview.8 · NVIDIA 自动缩放，同一停车点 | 82.31 对/秒（12.00 秒，988 对） | 82.28 帧/秒 |

preview.11 在这一测量区间内，左右眼渲染序号不一致和提交忙导致的跳过均为 0 次。与前一渲染帧相比，1474 对的左右眼采样网格都出现了变化，静止场景的取样点可能重复。原版窗口帧间隔中位数为 11.73 毫秒。**最高画质原生 120 对/秒仍是目标**，每对预算 8.33 毫秒。模拟头显的 120 Hz 是刷新率设置。[详细测量与限制](docs/verification.md#chapter-11-performance-in-preview11)

preview.11 逐节冷启动全部 **21 个剧情段**。20 节取得了两台相机在同一渲染帧产生的独立眼图和 SteamVR 合成器镜像。第 14 节直接读取了配装轮的大屏图像，并另用手柄进入了电梯。每节退出后都复核了窗口和原存档。抽测覆盖部分流程，尚未连续通关。[Preview.11 逐章问题与渲染序号](docs/campaign-preview11.md) · [早期版本记录](docs/campaign-preview10.md)

**建议使用 F9 的场景**　读任务提示或字幕时，以及第 8 节林路车身过暗、第 13 节夜路过亮、第 16 节快艇水面出现绿黑色块、第 19 节水下几何异常时。第 19 节实测登岸后可以再按 F9 恢复双目。

### 为什么要更新

- **物体比例**　旧版相机固定为 3∶2，而眼图和提交裁剪按 15∶11 计算。第 11 节在同一停车点交替切换五次，画面横向与纵向的缩放比从约 0.909 改善到约 0.998，理想值为 1。用发布候选包单独复测，251 个共同远景特征点给出的结果为 1.0004。
- **跨房间可见性**　第 14 节的两轮候选测试使用相同的 15∶11 投影。每次更新都重新应用投影后，同一机位上同时与两眼深度匹配的主画面像素从 22.66% 提高到 99.87%。这只衡量该机位的几何表面。电梯内三名乘员和出梯后的走廊在两眼中都能看到。[投影和深度实测](docs/verification.md#preview11-projection-and-scene-visibility)
- **配装和暂停**　模拟手柄完成第 14 节三项装置选择后，模组从 1920 × 1080 的 SteamVR 大屏自动恢复双目。旧版测试还覆盖了暂停和继续。[配装与暂停实测](docs/verification.md#chapter-14-controller-theatre-and-pause)

### 早期版本与已知限制

此前已在 17 个可玩剧情段分别做了手柄操作，4 个间章都看到了自然过渡。这些测试覆盖了各章的部分流程，尚未连续通关。preview.6 的第 3–21 节累计采样 2058.69 秒，SteamVR 接受 123,919 对眼图，抽样中左右渲染序号不符为 0 次。各节样本的平均值为每秒 50.44–67.35 对，其中包含少数内容缺失的眼图。

逐关实测发现，不同地点的离屏画面质量差异很大。冰岛 A4 营房和毛里塔尼亚沙漠均录到了 SteamVR 合成器显示的独立左右眼。斯洛伐克林路出现过两眼只剩相同天空，伦敦办公室走廊出现过灰底黑线。另一些场景仍能画出人物，却缺少部分建筑、湿路反射或环境光照。遇到其他缺少提示的界面时，按 **F9** 可在大屏上查看完整 HUD，再按一次恢复自动双目。[Preview.8 逐章画面对照](docs/campaign-preview8.md) · [手柄实玩记录](docs/campaign.md)

实测时原版启用了高路径追踪。原版主画面的部分光照和反射通道在双眼相机中缺失，双目画质仍有差距。90° 垂直视场的模拟头显验证了提交路径，实体头显的舒适度及最高画质下的持续 120 帧尚待实测。

## 检查与卸载

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Status -GameDirectory 'D:\Games\007 First Light'
powershell -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Uninstall -GameDirectory 'D:\Games\007 First Light'
```

安装和卸载前请退出游戏。安装器保留原配置及登记的备份。遇到未知游戏构建、已被占用的资源包槽位或文件冲突时会列出原因。安装状态保存在游戏目录的 `.FirstLightVR` 中，卸载会用到它。旧版原生预览应先退出游戏，再运行本版安装器。

OpenXR 下请先查看[会话、眼图与回退日志](docs/openxr.md)。仅使用 SteamVR 兼容模式时，可查看 `Retail\ZKntSDK.log` 中的插件加载、相机状态、眼图提交计数与 SteamVR 的返回码。想单独使用或排查大屏，可在解压目录运行 `bin\FirstLightVR.exe --probe` 或 `--test-game-capture`。故障报告请附游戏版本、显卡和驱动、头显、发生问题的关卡及日志节选。

## 文件和构建

| 发行目录 | 内容 |
| --- | --- |
| `bin/` | SteamVR 大屏及 OpenVR 运行库 |
| `plugins/` | 游戏内 OpenXR 双目与大屏插件及校验文件 |
| `assets/scene-camera/` | 本项目自制的双目相机实体包 |
| `scripts/` | 安装、状态查询、卸载与测量双目提交速率 |
| `tools/`、`docs/`、`licenses/` | 离屏自测、技术与测试文档、许可证 |

源码中，`integrations/scene-camera/` 包含游戏相机适配及 `openxr/` 会话、光学和画面提交代码，`src/` 包含大屏与渲染组件。需要 x64 MSVC、CMake 3.22 或更新版本及 Windows SDK 10.0.26100 或更新版本。打包命令会编译 Release，运行 CTest，生成 ZIP 和 SHA-256。

```powershell
.\scripts\package.ps1 -BuildDirectory ..\FirstLightVR-build -OutputDirectory ..\dist
```

窗口恢复测试使用隔离的测试设置，并模拟退出和另一实例仍在运行的情况。

本项目采用 GPL-3.0-or-later。游戏须由玩家自行安装。第三方组件使用各自许可证。本项目与 IO Interactive、Amazon MGM Studios 及 Valve 无隶属关系。
