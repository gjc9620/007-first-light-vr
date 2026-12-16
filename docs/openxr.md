# OpenXR 与 Pimax Dream Air

[第 6、20 章开场与标题](titles-21.md) · [第 12 章开场保护](office-20.md) · [中文安装](../README.md#安装) · [English](#english) · [English setup](setup-en.md)

## 安装与切换

`dev.openxr.28` 适用于已验证的 Windows x64 Retail 1.4.0.0 和指定 ZKntSDK 宿主。先按 [README](../README.md#安装) 安装 SDK。确认活动的 OpenXR 运行时支持 D3D12，头显和游戏使用同一块显卡。以小派为例，如果 Pimax OpenXR 已经处于活动状态，可直接启动游戏。保持 Windows 和游戏为 SDR，优先使用 16∶9 原尺寸窗口或无边框窗口。

游戏关闭时，从开发版 ZIP 的解压目录运行以下命令。路径应指向包含 `Retail` 和 `Runtime` 的目录。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Install -GameDirectory 'D:\Games\007 First Light' -Runtime OpenXR -EyeResolution Headset -DesktopWindow Original
```

同一命令也可升级旧安装。切换到旧版兼容路径时，把 `-Runtime OpenXR` 改成 `-Runtime SteamVR`。这只修改模组使用的接口。安装器保留已有的显式选项，省略参数的新安装默认使用 OpenXR 和 Headset。

- **大屏**　主菜单、暂停和双目回退使用游戏原始 SDR 画面。启动时大屏位于眼前，移动鼠标可见黑白圆环。游戏和头显都取得焦点时，同时按下同一只 XInput 手柄的 **L3 + R3** 或按 **F8**，将大屏固定在当前正前方约 2.4 米处。双击 L3 仍然可用。
- **关卡**　同帧双目相机会跟随头显转动和平移。回正会将当前位置和朝向设为新的起点。角色移动和操控仍使用原游戏按键，暂不支持体感控制器。看不清 HUD 或任务简报时按 **F9** 退回大屏，再按一次恢复自动切换。
- **窗口**　OpenXR 路径保留桌面尺寸，不启动独立的 SteamVR 大屏程序。安装目录仍包含兼容模式所需的 OpenVR 库，请保留。模组不设置系统光标边界。游戏本身的鼠标捕获仍可能生效。
- **选项**　`Retail/mods/FirstLightSceneStereo.ini` 的 `[rendering]` 中，`openxr=true` 选择 OpenXR，`headset_density=true` 启用头显推荐档，`letterbox_theatre=false` 可以关闭默认开启的[黑边检测](letterbox.md)。退出游戏后再编辑。若显存不足，可选 `-EyeResolution Balanced`，游戏相机改为每眼 960 × 704。

## 分辨率与计数

[小派 Dream Air 标准版](https://www.pimax.com/product/dream-air) 标称每眼 3840 × 3552，支持 72 和 90 Hz。每张眼图有 13,639,680 个像素。90 Hz 对应每次刷新约 11.11 毫秒，120 对新眼图每秒的渲染目标要求约 8.33 毫秒。该头显最高只能显示 90 Hz。原生帧率、提交次数、显示刷新率和补帧需要分别测量。

退出游戏后，双击 `Retail\FirstLightVR\VR-Settings.cmd`。初装默认跟随头显推荐尺寸，倍率为 1.00×。建议从 0.75× 开始。保存后下次启动生效。可用 `Retail/ZKntSDK.log` 中的 `xrScale` 和 `xrTarget` 确认倍率和每眼输出分辨率。

插件按头显的视场生成源眼图，再依照每眼的光学边界裁切。显存预算会限制源图尺寸，每边上限 6144 像素，每眼最多 20,971,520 像素。输出分辨率与源图尺寸可能不同。

| 日志字段 | 用途 |
| --- | --- |
| `live ready OpenXR`、`recommended` | 实际运行时名称和左右交换链的推荐尺寸 |
| `xrSource` | 最近一次成功提交的新眼图所用的每眼源尺寸。首次提交前为 0×0 |
| `acceptedPairs`、`mismatchedSerials` | 新同帧双目对的累计提交量与左右眼序号不符次数 |
| `xrRepeats`、`xrQuadFrames`、`xrNoLayer` | 重用上一眼对、大屏提交和空帧次数，均不计入新眼对 |
| `xrPrimary`、`xrMenuSkipped` | 最近一次显示的主画面序号，及队列忙或资源验证失败时放弃的主画面副本数 |
| `xrPeriodNs` | 运行时给出的预测显示周期，以纳秒计 |
| `stereoContent`、`liveSignal` | 最近采样是否包含差异化内容，双目是否在持续提交 |

出现 `OpenXR primary unavailable` 时检查 8 位 SDR 主窗口和显示器。出现 `different GPUs` 时检查显卡选择。只有大屏时，检查 F9、`letterboxTheatre` 和 `stereoContent`。如需复现性能问题，请附检查点、实际头显型号、游戏画质、上述日志和[逐帧记录](stereo-pacing.md)。请勿公开个人目录、账号或存档。

## 验证范围

### dev.openxr.19 马耳他训练

第 5 节训练过场曾短暂显示室内侧景或屋顶远景。日志中的 `Malta intro startup protected` 表示已识别检查点。7 秒从本轮原画检测开始计时。每帧先处理读回，再检查缺失时限。若 1.8 秒未收到有效完整采样，可见 `Malta intro startup expired without recent grid`。日志时间和计时起点可能不同。[等待时间和退出条件](letterbox.md) · [测试记录](cinematic-tests.md)

### dev.openxr.16 冰岸过场

第 19 节冰岸结尾在 .15 两次独立进入时，快艇演出前分别出现 69 次和 54 次双目提交。第二轮实际读回的首对眼图中有冰面和天空，后面才切回快艇大屏。.16 为这一个检查点延长首次全幅确认。日志出现 `Ice finale startup protected` 表示触发保护。[判断条件和时间上限](letterbox.md) · [游戏内观察](cinematic-tests.md)

### dev.openxr.15 停顿后恢复双目

第 2 节办公室和第 13 节街道曾短暂出现空画面，随即闪回大屏。软件测试能重现类似的闪回。旧版遇到超过 300 毫秒的采样空档时，会重新等待约 150 毫秒确认双目内容。实机这两次闪回缺少逐帧采样记录，无法确定是否出于同一原因。

新版只在采样中断超过 300 毫秒且不超过 1 秒时尝试提前恢复。停顿前双目必须已经稳定。相机、纹理、光学配置与大屏切换状态必须一致，游戏更新、画面和两眼的渲染序号须连续。左右眼都要有内容变化，并且要拿到停顿后新的全屏原画判定。任一条件不满足时，仍按原流程等待。这个判定无法识别所有铺满屏幕的影片。

用每眼 3840 × 3552、90 Hz 的模拟运行时和连续变化的测试图，分别暂停生成新眼图 400、600、850 毫秒。恢复时立即提供新的全屏判定。之后 24 次渲染循环内，.14 分别记录 14、13、14 次大屏提交，.15 三次均为零。改变相机、跳过序号或暂停 1,150 毫秒后，.15 仍分别记录了 14 次大屏。该测试只衡量停顿之后的切换。真实游戏的原画判定可能滞后。停顿期间不会延长旧图的时限，仍可能看不到画面。

### dev.openxr.14 夜景曝光补偿

按 **Ctrl + Shift + F5** 切换双眼曝光补偿，默认关闭。在双眼现有颜色转换中统一降低 2.25 EV，保留各眼几何和原有时序。大屏不参与补偿。软件渲染检查了左右眼各自的颜色和关闭后的逐位复原。第 8 节部分原生眼图缺少颜色，曝光补偿无法恢复那些黑块。[夜景与配置](reference-exposure.md) · [林道实测](eye-lighting.md)

- **模拟配置**　测试子进程使用私有 OpenXR 模拟器。双眼各 3840 × 3552，软件时钟 90 Hz，假定瞳距 63 毫米、对称水平视场 110°，按画幅推得垂直视场约 105.75°。这些假设用于负载和投影测试。真机眼位、畸变、清晰度与舒适性仍需用头显确认。模拟器不随包分发。
- **显卡与会话**　RTX 5090 D 在每眼全尺寸下通过 FP16 和 sRGB 颜色检查，左右眼共核对中心及四角 10 个位置。独立会话测试完成 35 帧大屏、100 帧双目投影，运行时拒绝的图层为 0。另以两条 D3D12 直接队列输入动态 R11G11B10_FLOAT 源图，验证菜单、双目、过期回退和恢复。故意错开左右眼或渲染序号时，新眼对计数保持不变。
- **性能边界**　上述测试使用生成的图案。尚无该配置下的实体头显或全章节验收结果。以往的 [21 节入口记录](campaign-preview11.md) 和 [1500 × 1100 停车点测试](letterbox.md) 来自早期 SteamVR 路径。仍需检查个别关卡的阴影、反射、几何和字幕。

### dev.openxr.13 切换场景

第 16 节的档案简报有时在下缘只剩少量亮点。旧版在简报结束前出现一段共 747 次的投影，其中部分原画仍有对白字幕。新版仅在已显示大屏时检查这类暗边。回放 6 张连续原画时，简报持续保留在大屏，随后切回双目。该改动不能修正快艇画面本身的光照或水面颜色。

在 .11 的第 12 节，办公室对白和夜路之间出现 476 次提前双目提交。第 9 节从葬礼进入办公室的交接处也有一段 297 次的投影。后者缺少完全位于该段内的原画，尚无法确认当时的内容。单独启动第 10 节时，门口过场中的一张宽银幕原画完全落在 208 次提前投影的区间里。

新版只有在启动保护原本就生效且连续两次整幅采样接近黑色时才延长保护，沿用全幅画面确认逻辑，最长 12 秒。将第 9 节的 21 张、第 12 节的 6 张原画按各自间隔重复回放，按 150 毫秒采样。两组黑场和紧接的对白都保持大屏。出现稳定全幅画面后约 1.05 秒恢复双目。离线回放无法还原两次截图之间的动画变化。

**.13 游戏复测**　用软件 OpenXR 运行时复测，第 9、10、12、16 节分别在首次提交后 284.77、133.15、76.94、102.37 秒首次投影。旧版的短暂切换未复现。第 9、12 节过渡附近仍各有两次空提交。两次第 5 节公寓复测在转入对白附近都出现连续 37 次空提交。更多记录见[逐关过场检查](cinematic-tests.md)。

**暗部与图层限制**　使用软件头显复核 .11 时，第 8 节林路首次提交眼图的纯黑像素占比分别为 66.83% 和 66.87%。约 35 毫秒后请求的原生眼图已经有 66.97% 和 67.04% 的像素全黑。两次读回分别进行。这些区域无法靠曝光增益恢复。第 3 节和第 5 节也出现大块暗区。第 16 节在带独立观测工具的隔离测试中曾于加载阶段异常退出，未明确原因。

### dev.openxr.12 开场与暗场

在 .11 第 1 节的一次实测中，圆形取景和直升机内的对白保持大屏。约在首次提交后 109.84 秒，主画面已经淡黑，首组双目却显示了灰色天空和海面。独立采集的原生眼对共用渲染序号 8977。实际提交的图层没有记录该序号。

本版使用[开场画面顺序](letterbox.md)延长大屏。离线测试按原画采集时间间隔重复显示各张静态图，采样周期为 150 毫秒。第 22 至 32 张原画覆盖了淡黑、目标文字和水下人物。新版在这些画面保持大屏，最后替换成另一个场景的明亮画面后退出大屏。在 .13 的两轮游戏复测中，水下 W 停留在大屏。第二轮实测图层中可见 W，向隔离游戏窗口投递按键消息后仍停在水下。上浮后能否恢复双目仍待验证。

另外用 21 节的 335 张历史游戏截图做静态回放。106 张原画的两侧都测到成对的黑边，旧版单张识别出 98 张，候选版识别出 106 张。新增的 8 张来自葬礼、游艇和冰岸。采样位置、镜头构图与自动保存图标都会影响结果。测试覆盖入口与检查点，不能据此推算完整通关率。

### dev.openxr.11 对话保持

打包的 dev.openxr.10 使用 90 Hz 软件运行时冷启动第 18 节，推荐每眼 3840 × 3552。三轮回答选项期间全部显示原画。第一段对话间隙有 1,814 次大屏提交。第二段间隙持续 56.91 秒，有 5,120 次大屏和 2 次投影。约在第 168.62 秒，模组转换并放行了 1 对新眼图，随后重复提交 1 次。读回的第一段间隙原画含中文字幕。

新版只在开始保持大屏时要求最近一次画面采样足够新。若主画面身份未变且游戏仍确认游艇检查点，异步读回延迟不会单独结束大屏。渲染线程还会先读取游戏线程的采样时间，再读取当前时钟，避免并发更新被误判为未来数据。两种情况均有自动测试。上一版的短暂误切无法仅凭日志区分这两种原因。

39 项自动测试通过。三轮合成测试的大屏保持期间跳过了 120 对眼图转换，恢复后分别收到 28、28 和 26 对新眼图。未验证实体头显、连续过关或原生 120 FPS。

随后用正式 .11 ZIP 的插件在本机游戏复测。第 18 节三轮选项和两段对白共 11,108 次提交，全部为大屏。第二段间隙为 57.39 秒，未出现双目或空提交。第 19 节从独立检查点启动，在首次提交约 82.07 秒后转为双目。第 7 节办公室复测在约 111.19 秒后转为双目，眼图仍缺任务文字。第 21 节的 441 秒窗口覆盖墓园对白至滚动制作名单。启动期有 58 次空提交，随后大屏连续提交 37,584 次。观察窗口结束时名单仍在滚动。

### dev.openxr.10 游艇对话

第 18 节的游艇对话中，选项会先消失，角色还会继续交谈。旧版有时会提前恢复双目，使镜头拉远并漏掉字幕。现在只要当前检查点仍指向这段对话，且主画面仍在更新，就继续显示游戏原画。新场景会重新判定。第 19 节的宽银幕片头仍由画面规则处理。[检查点有效期与手动操作](letterbox.md)

自动大屏期间，插件保留双眼源图更新检查和共享测光，跳过两张全分辨率眼图的格式转换。日志中 `xrBypassedConversions` 每增加 1，表示跳过一对。游戏仍在绘制两个额外相机，显存中的眼图也仍保留。切回双目时必须收到切换之后的新眼对。

使用每眼 3840 × 3552 的合成纹理、1920 × 1080 原画和 90 Hz 软件运行时，三轮大屏分别送入 40 对源图。120 对全部跳过完整转换。三轮恢复后分别接收了 28、29、29 对新眼图。第三轮故意延迟供应原画，记录到 15 次空提交。三轮大屏期间均未送出双目投影。这项测试只验证图层切换和转换次数。下方游戏帧率沿用各节注明的版本。

### dev.openxr.9 大屏切换

当模组识别出需要大屏的对话或过场时，会在同一次桌面 Present 中尝试取原画。复制原画和把它送往 OpenXR 使用同一条原生 D3D12 DIRECT 队列时，后续绘制可以直接排在复制命令后面。原图槽位要等最后一次读取完成才可再次写入。队列不同、槽位占用或线程争锁时，这一帧仍可能没有可提交的新图。

在切入和退出大屏时，模组都丢弃早于切换帧的原图。切换场景后，上一场景的原图也会失效。恢复双目要求两只眼都来自切换后的同一帧。稳定双目期间，状态日志中的 `xrPrimaryBypassed` 记录跳过的菜单取图检查次数，`xrPrimaryChecks` 记录实际检查次数。两个计数从插件启动开始累积。识别黑边、圆形取景、对话和测光仍可能读原图。

D3D12 WARP 测试先让一张旧图完成，再用栅栏暂时挡住新图的复制。测试在同一条队列上选择新图并安排读回，解除阻塞后逐像素核对。RGBA 和 BGRA 两种 8 位格式均通过。另测了选项关闭、换场景、错误队列和槽位占用。这个检查只验证排序和画面选择规则，无法给出实机切换延迟。

#### 全分辨率模拟切换

用每眼 3840 × 3552 的合成纹理、1920 × 1080 原画和 90 Hz 软件运行时，对比 [dev.openxr.8](https://github.com/gjc9620/007-first-light-vr/tree/b696c0d2719a261e0853ca7b9367f388cf9ac7f1) 与 [dev.openxr.9](https://github.com/gjc9620/007-first-light-vr/tree/caad0b70570b2ec652eaa25695c23706dae41082)。旧版重新编译了对应的菜单和提交代码，新版链接正式构建的目标文件。测试按各自的 Present 顺序调用同一组接口，切换后等 16 毫秒再供应下一帧。两版各启动四次，每次正常切入大屏两次。计时从大屏切换调用返回开始，截止到模拟运行时第一次收到大屏图层。

| 版本 | 切入耗时中位数 | 最小至最大 | 首张大屏前的空提交总数 | 无空提交的切换 |
| --- | ---: | ---: | ---: | ---: |
| dev.openxr.8 | 36.37 ms | 31.22–39.53 ms | 23 | 0 / 8 |
| dev.openxr.9 | 6.04 ms | 2.09–9.46 ms | 0 | 8 / 8 |

每次启动还单独断供一次原图。新版在这四段时间内共收到 73 次空提交，没有重显上轮选项。退出大屏后故意送入序号不同的左右眼，模拟器在这类区间内只收到大屏图层。新版累计跳过 1,249 次菜单检查中的 456 次。上述时间包含模拟器节拍和进程调度，不含游戏识别选项、实际场景渲染或头显显示时间，不能用于推算游戏帧率。

#### 第 18 节游艇实测

[打包的 dev.openxr.9](https://github.com/gjc9620/007-first-light-vr/tree/caad0b70570b2ec652eaa25695c23706dae41082) 使用 90 Hz 模拟时钟和每眼 3840 × 3552，独立探针约每 50 毫秒查询一次选项状态，只记录变化。两轮回答从观测到显示至收起，分别持续 15.32 和 15.38 秒。模拟器各收到 1,379 和 1,384 次大屏，双目与空提交均为 0。第二轮出现前后各半秒，先有 44 次双目投影，随后 46 次大屏，没有空提交。观测时刻存在采样误差。旧版对照因桌面输入在第二轮前退出，无法用这两次启动推算延迟改善幅度。

整个采集窗口共 8,956 次大屏、3,750 次双目投影、57 次空提交和 0 次无效提交。空提交均在开始的 14 秒内。两轮之间有约 19 秒双目投影，运行时读回的两眼能看到近处座位，但人物偏小，缺少原版字幕。可按 **F9** 保持原画大屏。

**加载异常**　另两次后台诊断使用不带逐帧读回的 90 Hz 模拟器，游戏都在加载游艇时退出。Windows 记录的异常码为 `0xC0000005`，报错模块为 `steam_api64.dll`。更换额外的检查点探针后仍复现。恢复逐帧读回配置后，另一次启动进入了游艇并通过第一轮选项，随后因桌面输入结束。各次存档和设置均已核验还原。报错模块不足以确定原因，实体运行时表现未知。模组 ZIP 不包含游戏文件、模拟器或诊断探针。

### dev.openxr.13 走廊复测

第 14 节从行政楼层检查点独立进入。两次冷启动的画面地标及相机参数经核对一致。每次静止观察 30 秒，RTX 5090 D，每眼 3840 × 3552，DLAA、高路径追踪，关闭帧生成。每个新眼对都以递增的原生序号单独计数。

| 软件时钟 | 新眼对 | 每秒新眼对 | 眼对间隔第 95 百分位 |
| --- | ---: | ---: | ---: |
| Dream Air 模拟 90 Hz | 1,162 | 38.73 | 33.65 ms |
| 独立实验 120 Hz | 1,176 | 39.20 | 33.30 ms |

两轮共 2,336 个间隔均超过 8.33 毫秒，未达到原生 120 FPS。每档只测一次，无法推断其他关卡的帧率、版本间性能提升或实体头显延迟。走廊不经过配装页，配装验证结果另见[章节表](cinematic-tests.md)。

### dev.openxr.9 走廊复测

第 14 节行政楼层走廊，RTX 5090 D 以每眼 3840 × 3552、DLAA、高路径追踪、关闭帧生成运行。Dream Air 的 90 Hz 模拟时钟下每秒生成 **38.23 对新画面**。独立 120 Hz 实验时钟下为 **38.03 对/秒**。两轮各测 30 秒，均未达到原生 120 FPS。

| 运行时 | 30 秒新眼对 | 游戏 Present / 秒 | 新眼对间隔 P95 | 完整窗口内的投影，含重提 |
| --- | ---: | ---: | ---: | ---: |
| Dream Air 模拟 90 Hz | 1,147 | 38.23 | 33.78 ms | 29.167 秒内 2,625 次 |
| 独立实验 120 Hz | 1,141 | 38.07 | 33.55 ms | 29.175 秒内 3,501 次 |

两次冷启动核对了三个场景地标和相同的光学配置。2,286 个新眼对间隔均超过 8.33 毫秒。按最后接受的 Present 序号选出计时范围内的周期日志，首尾记录间分别跳过了 1,074 和 1,070 次菜单取图检查，实际菜单检查均为零。这个计数只覆盖两条日志之间的稳定双目阶段。各条件只测一次，不能据此把与前版之间的帧率差异归因于特定改动。

### dev.openxr.8 走廊复测

第 14 节行政楼层走廊，RTX 5090 D 以每眼 3840 × 3552、DLAA、高路径追踪、关闭帧生成运行。Dream Air 的 90 Hz 模拟时钟下每秒生成 **36.10 对新画面**。独立 120 Hz 测试时钟下为 **36.33 对/秒**。两轮各测 30 秒，均未达到原生 120 FPS。

使用[打包版源码](https://github.com/gjc9620/007-first-light-vr/tree/b696c0d2719a261e0853ca7b9367f388cf9ac7f1)。两次独立冷启动，桌面保留原始 1920 × 1080。核对三个走廊地标、主画面、双眼投影、画质及采集设置。计数只包含左右眼渲染序号相同且前进的新眼对。

| 软件时钟 | 30 秒新眼对 | 游戏 Present/秒 | 新眼对间隔 P95 | 完整运行时窗口的投影，含重复 |
| --- | ---: | ---: | ---: | ---: |
| Dream Air 90 Hz | 1,083 | 36.10 | 33.725 毫秒 | 29.200 秒内 2,628 次 |
| 独立 120 Hz | 1,090 | 36.33 | 33.668 毫秒 | 29.166 秒内 3,500 次 |

两轮共 2,171 个相邻新眼对间隔，全部超过 8.33 毫秒。每个条件只测一次，无法判断 0.23 对/秒的差异能否复现。测试不包含实体头显、走动或整章计时。

### dev.openxr.7 双眼图层与游戏帧率

使用 [dev.openxr.7 的源码](https://github.com/gjc9620/007-first-light-vr/tree/fe8b0ce14086769b5d1b470dda30c044ca6947f5) 和 RTX 5090 D。第 14 节行政楼层走廊以原始 1920 × 1080 桌面、每眼 3840 × 3552、DLAA、高路径追踪运行。关闭帧生成。在计时前后核对走廊地标。以下数据来自游戏应用和软件运行时，未接入实体头显。

| 独立 120 Hz 软件时钟 | 实测值 |
| --- | ---: |
| 30 秒内的新眼对 | 1,074 对，35.80 对/秒 |
| 相邻新眼对间隔中位数 / P95 | 25.175 / 33.663 毫秒 |
| 超过 8.33 毫秒的间隔 | 1,073 / 1,073 |
| 游戏 Present | 1,076 次，35.87 次/秒 |
| 运行时投影，含重提 | 29.142 秒内 3,497 次，约 120.00 次/秒 |
| 模组眼图检查、测光与转换的 GPU 时间中位数 | 0.158 毫秒 |

应用计时固定为 30 秒。运行时按约一秒的区间记录，计入完全落在这 30 秒中的 29 个区间。实际帧率仍低于 120 对/秒。GPU 标记仅覆盖眼图生成后的部分命令。单次测试无法确定本次队列变更对帧率的影响。

另一次冷启动使用 90 Hz 模拟时钟，直接从运行时读取了提交的两张 FP16 纹理。左右眼各 3840 × 3552，共 10,007,893 个像素位置的 RGB 不同。两种匹配方法分别使用双向特征点和双向图像块比对，得到以下水平视差中位数。三个区域的垂直视差中位数均在 ±0.01 像素内。

| 区域 | 特征点匹配 | 图像块匹配 |
| --- | ---: | ---: |
| 近处人物 | 31.27 px | 31.94 px |
| 墙面数字 | 9.97 px | 9.86 px |
| 走廊远端 | 1.98 px | 0.86 px |

左眼 25.44%、右眼 25.15% 的像素 RGB 三通道均为零。与桌面相比，眼图缺少部分暗部、地板反射和任务提示。独立的原生纹理读回请求比 OpenXR 读回晚约 6.5 毫秒。原生左右眼序号均为 6301，两次读回之间没有可核对的共同序号。

第 18 节游艇开场直接读回的 OpenXR 大屏为 1920 × 1080，所有像素均不透明，上下黑边各 131 行。记录到 3,663 次大屏提交和 0 次投影，随后因桌面输入退出。全屏选项尚未出现。遇到对话或字幕不可见时按 **F9** 切换到原画。

### 第 14 节的光照排查

用 dev.openxr.8 单独读取了一帧的渲染图。以相机和深度目标共同定位，右眼和左眼各有 97 个命名节点，名称、路径与顺序一致。主画面有 343 个节点，另有 6 个在三段之外。三路都包含延迟着色、阴影和体积光。屏幕空间反射、路径追踪发射光线、镜面绘制与 DLSS 光线重建只出现在主画面那段。

这 543 个节点中，只有 54 个可直接对应到某个视图。上述反射和路径追踪节点缺少直接的输出目标证据。还无法确认这些结果是否被眼图共享，也没定位到可单独提取的 HUD。测试在采样后检测到桌面输入并退出。该样本只用于定位画面差异。

### 第 11 节停车点

以下为 [dev.openxr.1](https://github.com/gjc9620/007-first-light-vr/tree/0e7e4b1d26a3cc1f7996f714b395b4aa25395614) 的记录。三组测试均使用 RTX 5090 D 和 3840 × 3552 的左右源图，每组计时 30 秒。模拟器按软件时钟接收图层。物理头显合成、畸变校正和屏幕显示的开销未计入。

| 场景 | 新眼对 | 每秒新眼对 | 相邻提交间隔中位数 | 第 95 百分位 |
| --- | ---: | ---: | ---: | ---: |
| 实际游戏，第 11 节停车点，模拟 90 Hz | 1,371 | 45.70 | 22.218 ms | 22.916 ms |
| 动态图案，模拟 90 Hz | 2,700 | 90.00 | 11.112 ms | 11.494 ms |
| 动态图案，单独的 120 Hz 实验时钟 | 3,600 | 120.00 | 8.317 ms | 8.811 ms |

游戏主窗口为 1920 × 1080，DLAA、高路径追踪、较高模拟质量，关闭帧生成。确认主画面停在同一辆车后，直接从游戏读取两个独立的 R11G11B10_FLOAT 资源。两眼 OFFSCREEN 序号均为 11563，共有 7,039,402 个像素的 RGB 值不同。游戏计时窗口内 1,371 对的眼图序号、游戏更新及 Present 均严格递增。独立全局渲染计数在相邻采样中有 220 次相等，每个样本均等于对应的眼图序号或比它大 1。首次采集脚本对该全局计数的严格递增检查中止了计时后的主屏复拍。表中数据来自已完整写出的 30 秒逐帧记录。

本机游戏组的 1,370 个相邻间隔全部超过 8.33 ms。车尾与地面阴影明显过暗，缺少原版的任务提示。宽银幕简报期间能看到主画面和中文字幕。识别开始前曾提前提交 10 对眼图。dev.openxr.2 增加了启动时的大屏等待，另有 [判定规则](letterbox.md)。在 120 Hz 合成测试中仍有 1,725 个相邻间隔超预算，无法据此宣称游戏达到 120 FPS。单独的 FP16 读回测试中，两张编码像素位置和眼别的纹理共 27,279,360 个像素，逐位差异为零。

### dev.openxr.3 同机位对照

第 11 节在同一次游戏进程内完成两次 30 秒记录。先测双目，再通过 F9 的游戏内切换进入大屏。前后画面中车身区域的亮度相关系数为 0.99984。显卡、画质、主画面尺寸和模拟头显保持一致。

| 模式 | 游戏 Present 次数 / 秒 | 新同帧眼对 / 秒 | 游戏 Present 间隔 P95 |
| --- | ---: | ---: | ---: |
| 双目，每眼 3840 × 3552 | 46.90 | 46.93 | 23.482 ms |
| 原画大屏，1920 × 1080 | 82.07 | 0 | 13.588 ms |

窗口内记录了 1,407 次游戏 Present 和 1,408 对新眼图，其中一对的游戏 Present 在窗口开始前。模拟运行时以约 90 次/秒接收投影，其中包括重复的上一对。大屏窗口没有新增双目转换或提交。这次实测表明，单独缩短 VR 提交耗时仍无法使该配置达到 120 对眼图/秒。运行两种模式的顺序固定，未做多轮随机顺序的对照。

新版本两次冷启动均把简报保留在大屏上。第一轮在初次出现投影之前的 133 个完整模拟器计时窗口内，合计收到 11,995 帧大屏。简报退出后自动恢复双目。用独立的 OpenXR 模拟会话验证了 L3 双击及 F8 回正，覆盖松开、长按、窗口失焦、双击超时和追踪恢复。

### 两条 D3D12 队列的同步

dev.openxr.7 等到两张 OpenXR 目标纹理均可写、复制命令已录制完成后，才让共用的显示队列等待眼图渲染。用 RTX 5090 D 和每眼 3840 × 3552 的合成画面测试时，模拟运行时故意延迟交付第二张纹理，同时暂停眼图生产队列。旧版的独立桌面命令在 125 毫秒内没有完成。新版在解除这两处等待之前就完成了这条命令。只交付目标纹理后，复制之后的 GPU 标记仍被挡住，放行眼图生产队列后才完成。该测试验证了命令顺序，游戏帧率收益尚待实测。

dev.openxr.3 在主画面和眼图转换使用不同队列时，等 OpenXR 读完才允许重用对应眼图槽位。游戏队列可以继续使用其他空闲槽位。用生成的 3840 × 3552 双眼图案复测时，将 OpenXR 队列阻塞 250 毫秒。dev.openxr.2 中游戏队列也要等解除阻塞，dev.openxr.3 中游戏队列在解除前完成了后续命令。同一队列的路径也通过了尺寸和错帧保护测试。

逐帧记录增加了游戏 Present 调用，按 F9 进入大屏后仍可计数。对比同一检查点、画质和窗口大小，可以分别看到游戏本身的更新速率和每秒新眼对。现有数据显示游戏绘制待优化，真实游戏记录确认用了独立队列。单次跨版本样本不足以量化这项改动带来的帧率差。

### 第 1 节与第 2 节开场

两节都通过了每眼 3840 × 3552 的同帧资源读回。第 1 节夜航开场时，dev.openxr.3 的原画能看到圆形取景窗口内的直升机，双目眼图几乎全黑。dev.openxr.4 在圆形取景出现时保留原版大屏，冷启动复测确认了这一段的切换。取景结束后的近黑转场仍可能显示两张很暗的眼图。第 2 节的过场大屏保留了字幕，之后在伦敦大厅恢复了双目。人物、门禁和大厅结构可见，部分室内区域较暗，任务提示仍缺失。遇到这些画面问题可按 F9 查看原画。两节只取样了开场，尚未完成全流程覆盖。

第 3 节马耳他接送车开场的左右眼都能看到车内乘员、沿岸建筑和远处桥梁，部分沿岸阴影明显过黑，双目未保留原画字幕。

### 暗部对照

dev.openxr.4 在第 11 节停车点稳定采样 30 秒，得到 1,426 对新眼图，平均 47.53 对/秒，每眼 3840 × 3552。随后冻结该场景的游戏时间，依次用主相机、左眼和右眼的位置驱动原版主渲染，再恢复主相机。相机位置、游戏时间和文件还原均已核验。各阶段的深度通道有共同渲染序号，读取主画面时的独立全局计数恰好领先一格。

车下选定区域内，原始双眼有大量 RGB 全零的像素。以每隔两像素的网格、通过深度匹配的点计，原来垂直视场 45° 的主画面没有覆盖这些点。切换为约 105.75° 的对应眼位之后，主渲染器能读到左眼 25,187 个、右眼 24,237 个有细节的点，8 位亮度中位数约为 42。取自另一眼位的宽视角原画也覆盖了几乎全部这些地面样本。对同一表面两次宽视角结果的亮度差，第 95 百分位约为 8 码。该对照限于一个静止机位，运行时补光和动态遮挡仍未验证。

第 4 节电梯同样取得了独立的两张同帧眼图。人物轮廓、顶灯、楼层数字可见，脸部和电梯内部比原画暗很多，缺少门上的人物反射和字幕。该样本只覆盖开场及电梯。

第 5–9 节的高分辨率取样复现了公寓、夜店和办公室的暗部问题，字幕或任务提示仍会缺失。第 7 节简报识别前出现了 23 对双目。第 8 节从大屏切到双目后，眼图未见原画中的车身，背阴路面几乎全黑。第 9 节仍为有黑边的对话特写时恢复了双目，眼图人物很暗且缺少字幕。这组样本只覆盖关卡入口，移动输入响应仍未确认。

开发分支在已确认的大屏状态下继续核验上下黑边和相邻内容行。对话一侧很暗时，这些边界仍可维持大屏。空白画面、过期采样和持续全屏画面的回退条件保留。策略、D3D12 读回和第 9 节实拍截图的离线回放均已通过。dev.openxr.5 的真实 Retail 冷启动复测持续 181 秒，模拟运行时记录到 14,799 个大屏层、0 个双目投影层、0 个无效帧。取样结束时原画依然有黑边，后续恢复双目仍待验证。第 10 节的开场有一次短暂切回双目并返回大屏的过程，随后在办公室入场稳定提交了同帧双目。眼图人物和室内照明仍偏暗，缺少原画的任务标记。

第 14 节开头的装备配置停留在大屏，共 14,902 个大屏图层和 0 次双目投影。随后从同节原版行政楼层检查点进入可操作场景，调用一次原版导航动作后角色行走了 0.890 米。第 15 节大厅同样行走了 0.891 米。两次均在角色移动时保存了同一渲染序号的独立左右眼图，每眼 3840 × 3552。人物所在区域的水平视差中位数分别约为 32、46 像素，远处区域约为 1.7、4.2 像素。走廊及大厅眼图依然明显偏暗，RGB 全零像素约占 25% 和 30%。测试覆盖单次原版导航动作，手柄控制及完整关卡流程仍待验证。

第 16 节从原版「前往私人别墅」检查点进入步行场景。角色按原版导航动作移动 0.893 米，途中捕获一对每眼 3840 × 3552、共同渲染序号为 7147 的独立眼图。人物附近的水平视差中位数约为 45 像素，远处岩壁约为 8 像素，两处的垂直视差中位数均在 0.02 像素以内。岩壁和树影仍明显过暗。步行结束约 51.55 毫秒后取得另一组同帧三视图颜色与深度。画面一致性检查拒绝使用这组原画补色，软件 D3D12 回放逐位保留两张眼图。这一轮检测到桌面输入即结束，已核验原存档和图形设置还原。第 1–16 节已有该尺寸的同帧样本，完整关卡通关仍待验证。

第 17 节的开场行动室简报在 42 秒后台测试内保留大屏，共记录 2,303 个大屏层和 0 次双目投影。检测到桌面输入后结束测试，行动室的可操作阶段仍待验证。dev.openxr.6 在第 18 节游艇的宽银幕开场提交了 5,903 个大屏层。原画黑边消失后，仍有全屏的对话选项和字幕，模组此时错误地切回了原生双目。捕获的每眼 3840 × 3552 纹理具有相同序号 9801，视角偏远、天空过亮且缺少对话选项。此时 F9 可恢复原画大屏。该次观察结束时仍在游艇，文件和设置已核验还原。

dev.openxr.8 增加了[全屏对话选项识别](letterbox.md)。优先读取已核验的游戏选项可见标记，同时在原画检查键盘图标。仅有字幕的画面不会触发这两条规则。关闭 `letterbox_theatre` 会一并关闭自动对话识别。

第 17 节从原版「跟着钱班霓」检查点进入可操作的行动室。原生导航动作让角色走了 0.890 米，途中两眼共同使用渲染序号 8646。每眼 3840 × 3552，原生眼图区约 16.27% 的像素 RGB 全零。第 19 节从海岸过场大屏自然切到可操作镜头，取得共同序号 6182 的全分辨率双目。原画的蓝色雾感和任务提示在眼图中缺失，眼图天空明显偏亮。第 20 节在原版拘留室检查点实测取得每眼 3840 × 3552、共同序号 3395 的眼图。双眼能看到角色、走廊和拘留室，缺少原画的任务提示。眼图与另外采集的原画在警报灯色上有差异，仍需在同一警报相位复拍。此次检测到桌面输入后退出，未完成行走验证。

dev.openxr.6 在第 21 节墓地对话观测窗内提交了 7,284 帧大屏、0 次双目投影。五张原画取样均有黑边，最后一张保留了中文字幕。检测到桌面输入后退出并还原设置。制作人员名单仍待验证。

在第 11 节冻结场景的离线 D3D12 回放中，把两眼的补色范围映射到同一张参考权重图后，每眼约 20.4–20.6 万个原本 RGB 全零的像素获得补色。补色边界相邻像素的亮度差 P95 从约 49–50 码降到 1.5–1.7 码，两眼深度对应点的补色后亮度差 P95 低于 0.54 码。全幅核验确认原来有颜色的像素与 alpha 保持原样。两份宽视角参考均未通过常规画面一致性检查，只在另外核验过相机和时间的冻结回放中启用。动态场景和运行时开销仍待验证。此实验未集成到 dev.openxr.4。 [离线回放源码与复现步骤](https://github.com/gjc9620/007-first-light-vr/tree/experiment/wide-surface-replay/tests/surface_replay)。

## English

**Build .28.** [Recommended settings](../README.md#recommended-graphics-settings) cover the game and OpenXR. The log reports the scale in `xrScale`, the per-eye output in `xrTarget` and the camera source in `xrSource`. The source is capped at 6,144 pixels per side and 20,971,520 pixels per eye. The experimental HUD can miss text and icons. Press **F9** to check the original picture and press it again to resume automatic switching.

**dev.openxr.14 night mode.** Press **Ctrl + Shift + F5** to toggle a shared −2.25 EV offset on the stereo views only. It is off by default. The experimental primary meter is disabled in OpenXR following a device loss during testing. See [setup](setup-en.md) and [Chapter 8 lighting checks](eye-lighting.md#english).

**dev.openxr.13 scene transitions.** In .11 the simulated headset received 476 early projections between the office and the night drive in Chapter 12. The new policy protects a verified black transition at camera startup. In offline replay, 21 Chapter 9 pictures and six Chapter 12 pictures held the original image during the fades and dialogue. Both sequences resumed stereo after 1.05 seconds of stable full-frame input. The test uses held stills, so it cannot verify movement between captures.

With the .13 plugin and a simulated OpenXR headset, the early projection sequences did not recur in Chapters 9, 10, 12 and 16 during the recorded game runs. Two empty submissions remained near each of the Chapter 9 and Chapter 12 transitions. Chapter 5 had a run of 37 empty submissions in both trials. See the [chapter results and limitations](cinematic-tests.md#english).

**dev.openxr.12 opening fade.** The first submitted stereo pair in a Chapter 1 test of .11 showed a grey sky while the original picture faded to black. A separate native capture matched both source eyes at stamp 8977. The submitted layers carried no source stamp. The new policy extends the established theatre through this transition after a round view and widescreen film. It also recognizes some dim shots and save indicators. In a replay using frozen screenshots, it held the underwater frames and released on a bright control from a different scene. The natural return to stereo still needs a game test.

**dev.openxr.11 dialogue hold.** The packaged .10 build preserved the original framing and subtitles in a captured Chapter 18 gap. During the second gap it submitted 5,120 quads and two projections of one new pair. The revision requires a recent primary sample on entry. A late readback on the same primary cannot release a fresh checkpoint hold. The render thread reads the published timestamp before sampling its own clock. The earlier trace cannot distinguish these two causes. All 39 automated checks passed. The three synthetic recoveries accepted 28, 28 and 26 pairs. Physical headset testing and a full campaign run remain outstanding.

A subsequent game test with the .11 package recorded 11,108 quads during three response windows and two dialogue gaps, without any projections or empty submissions in those intervals. A separate Chapter 19 launch returned to stereo after about 82.07 seconds. In Chapter 21 the cemetery dialogue and rolling credits stayed in theatre. Credits were still rolling when the 441-second observation ended. These observations used a simulated OpenXR headset.

**dev.openxr.10 yacht dialogue.** The game can hide the Chapter 18 response buttons while the actors continue speaking. The plugin uses the current checkpoint and a recent primary image to hold the original framing and subtitles through these gaps. A scene change clears the hold. The next chapter still uses widescreen detection for its intro. See [checkpoint lifetime and manual controls](letterbox.md#english).

Automatic theatre skips full eye conversion while keeping source checks and shared metering active. Each increment of `xrBypassedConversions` counts one skipped pair. The game still renders the extra cameras and their textures remain allocated. A fresh pair must arrive after release before projection can resume.

Three synthetic D3D12 cycles supplied 40 pairs each at 3840 × 3552 per eye, with a 1920 × 1080 primary and a 90 Hz simulated runtime. All 120 pairs skipped full conversion during the holds. The three recoveries accepted 28, 29 and 29 fresh pairs. Deliberately delaying the original picture in the third cycle produced 15 empty submissions. No hold submitted a projection. Game performance figures below are specific to the builds named.

**dev.openxr.9 theatre transitions.** The plugin checks the display mode before deciding whether to copy the primary image at Present. On a shared native D3D12 DIRECT queue, the theatre blit can follow a submitted copy without polling for CPU completion. A lease keeps that slot unavailable until the blit retires. Both transitions discard older menu pictures. Scene changes also invalidate the previous scene’s last released picture. Stereo must resume on a fresh pair. Contention or busy slots can still delay a transition.

WARP tests verified both 8-bit SDR channel orders behind a deliberately blocked copy fence, plus queue identity, slot lifetime and frame cutoffs. These tests do not measure motion-to-photon latency. The log counters `xrPrimaryChecks` and `xrPrimaryBypassed` count menu source checks and skips since plugin startup. Other detectors and metering can still read the primary.

**Synthetic handoff timing.** The 90 Hz simulator used 3840 × 3552 synthetic eyes, a 1920 × 1080 primary and a 16 ms wait until the next source frame after a transition. Each version ran in four processes with two normal entries each. From the routing call’s return to the first quad at the simulated end-frame call, median times were **36.37 ms** in dev.openxr.8 and **6.04 ms** in dev.openxr.9. The older build had 23 empty submissions across eight entries. The newer build had zero. Four separate trials without a fresh primary produced 73 empty submissions in dev.openxr.9. Mismatched eye pairs never produced projections during the rejection intervals. This fixture excludes game rendering, response detection and physical display time.

**Chapter 18 yacht check.** The packaged dev.openxr.9 plugin ran with the 90 Hz simulator at 3840 × 3552 per eye. During two response intervals an independent observer recorded 1,379 and 1,384 quads with no projections or empty submissions. In the second onset window (±0.5 s), 44 projections were followed by 46 quads with no gaps. Visibility was polled about every 50 ms. A desktop input ended the older control before its second response. All 57 empty submissions in the new run occurred in the first 14 seconds. Between prompts, the stereo view lasted about 19 seconds, framed the actors too far away and omitted subtitles. Press **F9** to stay on the theatre screen.

**Lighting investigation.** A separate dev.openxr.8 chapter 14 frame contained 97 named nodes per eye and 343 in the primary traversal. Six more fell outside those traversals. All three included deferred shading, shadows and volumetric lighting. Mirror draws, screen-space reflections and path tracing dispatch labels appeared only in the primary traversal. Only 54 of 543 nodes could be attributed directly to a view. The reflection and tracing labels lacked direct output evidence. Sharing of their results and the location of an independent HUD texture remain unresolved.

**Loading failures.** Two further chapter 18 diagnostics using the 90 Hz simulator without layer readback ended while loading. Windows reported an access violation (`0xC0000005`) in `steam_api64.dll` with two different observer builds. A repeat with layer readback reached the first response, then desktop input ended the test. The cause is unresolved. Game files, test observers and simulators are excluded from the ZIP.

**dev.openxr.13 corridor measurements.** Two independent 30-second runs started at the same Chapter 14 corridor checkpoint on an RTX 5090 D with DLAA, high path tracing, frame generation off and 3840 × 3552 pixels per eye. The simulated 90 Hz clock yielded 1,162 fresh pairs (38.73/s). The separate 120 Hz lab clock yielded 1,176 (39.20/s). All 2,336 intervals exceeded 8.33 ms. Each condition was tested once. This test bypassed the loadout screen. See the [chapter tests](cinematic-tests.md#english) for coverage and outstanding issues.

**dev.openxr.9 corridor measurements.** Two 30-second cold starts at the same checkpoint on an RTX 5090 D used 3840 × 3552 per eye, DLAA, high path tracing and no frame generation. The simulated 90 Hz clock produced 1,147 fresh pairs (38.23/s) and the independent 120 Hz clock produced 1,141 (38.03/s). All 2,286 intervals exceeded 8.33 ms. Complete runtime windows received 2,625 projections in 29.167 seconds and 3,501 in 29.175 seconds, including repeats. Each condition was measured once. No physical headset was involved.

**dev.openxr.8 corridor measurements.** The packaged plugin ran on an RTX 5090 D at 3840 × 3552 per eye with DLAA, high path tracing and frame generation off. Two separate 30-second cold-start tests used the same chapter 14 corridor landmarks and projection. The simulated 90 Hz clock produced 1,083 new pairs (36.10/s), and the independent 120 Hz clock produced 1,090 (36.33/s). All 2,171 intervals exceeded 8.33 ms. Each condition was tested once without a physical headset. Repeated projection submissions are excluded.

**dev.openxr.7 measurements.** In the chapter 14 corridor an RTX 5090 D produced 1,074 fresh pairs in 30 seconds, **35.80 pairs/s**, at 3840 × 3552 per eye with DLAA, high path tracing and frame generation disabled. All 1,073 gaps exceeded 8.33 ms. The independent 120 Hz test clock received 3,497 projections including repeats during 29.142 seconds of complete runtime intervals. No physical headset was involved.

In a separate 90 Hz simulated session, the application’s submitted FP16 images had median horizontal disparities of about 31–32 pixels on the main character, 10 on the wall numbers and 1–2 in the distance. Roughly a quarter of each image was pure black. Lighting, floor reflections and HUD elements were missing. The chapter 18 opening submitted a 1920 × 1080 theatre image with 131 black rows at each edge. Testing stopped before fullscreen dialogue choices appeared. Press **F9** for the original view.

Use the development ZIP with the pinned SDK, an active OpenXR runtime supporting D3D12, the same GPU for game and headset, and an 8-bit SDR game window. Follow [English setup](setup-en.md) for installation and removal. Select `-Runtime OpenXR -EyeResolution Headset -DesktopWindow Original` during installation. The compatibility switch is `-Runtime SteamVR`. Neither switch changes the system runtime. Leave the bundled OpenVR library in place.

One OpenXR session handles menus and gameplay. Move the mouse on a menu to see a ring at the pointer. Press **L3 + R3** on one XInput gamepad, double-click **L3** or press **F8** to centre the theatre and reset your six-degree-of-freedom view. Use **F9** for the original game picture. The game still handles character movement. Keep the game window in focus.

The simulated Dream Air profile requests 3840 × 3552 per eye at 90 Hz. Its assumed 63 mm IPD and symmetric 110° horizontal field of view are engineering inputs. A physical runtime may request different dimensions. In `Retail/ZKntSDK.log`, compare `recommended` with `xrSource` after stereo starts. The latter is the last accepted source raster. New submissions increment `acceptedPairs`. Repeated projections, theatre quads and empty frames have independent counters. The runtime's predicted period is `xrPeriodNs`.

With dev.openxr.1, a stationary chapter 11 game sample on an RTX 5090 D produced 1,371 distinct native pairs in 30 seconds at 3840 × 3552 per eye, **45.70 pairs/s**. This used the simulated 90 Hz runtime, a 1920 × 1080 desktop, DLAA, high path tracing and no frame generation. The 95th percentile submission interval was 22.916 ms. Each pair had a unique advancing eye stamp. The global renderer counter can be one step ahead and occasionally repeats across adjacent samples. An overly strict check of that counter stopped the first test after the complete trace, before a final desktop recapture. The SUV and shadows look too dark in stereo, and objective text is missing. Press **F9** to view the original image. The first version submitted ten early pairs before detecting the briefing. This build adds a bounded startup hold.

At the same parked camera in dev.openxr.3, 30 seconds of stereo yielded 46.90 game Present callbacks/s and 46.93 fresh full-resolution eye pairs/s. A subsequent 30 seconds in F9 theatre yielded 82.07 game Presents/s. The two runs kept the original 1920 × 1080 desktop and graphics settings. Two cold starts kept the briefing in the theatre through the switch back to stereo. Double-click L3 and F8 were exercised with simulated pose, button and focus states.

Version dev.openxr.7 defers the GPU wait for the eye textures until both OpenXR images are writable and the blit list is ready. A 3840 × 3552 per-eye simulation on an RTX 5090 D stalled the second image acquisition and the eye producer. An independent desktop queue command missed a 125 ms deadline on the previous build. In this build it finished while both stalls were active. After acquisition resumed, a marker following the blit still waited for the eye producer. This test establishes command ordering. Game frame rate impact remains unmeasured.

Version dev.openxr.3 lets the producer keep working on unused slots when OpenXR reads on a separate queue. A deliberate 250 ms OpenXR queue stall reproduced a producer wait in dev.openxr.2. The patched producer finished a subsequent GPU command while the OpenXR queue was stalled. Timing mode now records game Present callbacks in both stereo and theatre.

Version dev.openxr.4 also keeps the original round view in the theatre during the chapter 1 opening. A cold start reproduced that routing at full headset resolution. Very dark transition frames later in the sequence can still produce near-black eye images.

The chapter 5–9 entry samples reproduced dark interiors, missing UI, and, in chapter 8, a vehicle visible in the primary image and absent from the eye captures. Chapter 7 submitted 23 early stereo pairs before detecting the briefing. Chapter 9 resumed projections during a letterboxed dialogue shot. Input delivery was attempted in chapter 8. Player-controlled motion and mission completion remain unverified.

The development branch keeps an established theatre active while opaque horizontal margins and both adjacent content rows remain visible. This covers a shadowed dialogue shot that lost the earlier flank cue. The policy and D3D12 readback tests passed. A static replay of the sampled chapter 9 image held the theatre and returned to stereo on sustained full-screen input. The dev.openxr.5 Retail cold start held through the sampled dialogue and subsequent letterboxed shots. The 181-second observation recorded 14,799 theatre quads, zero projections and zero invalid frames. The primary image still had bars at the end of the window. The later return to stereo in chapter 9 remains unverified. In chapter 10, the opening toggled back to theatre after an early stereo interval. An office gameplay sample later produced a fresh same-frame pair at full Dream Air resolution. It showed dark interiors and omitted the primary image's objective marker.

The chapter 14 gadget loadout stayed in theatre for 14,902 quads with zero projection layers. A separate run used the original executive-floor checkpoint and completed a 0.890 m authored navigation movement. Chapter 15 completed a 0.891 m navigation movement in the lobby. Each captured one in-motion pair at 3840 × 3552 per eye with matching native render stamps. Median horizontal disparity was about 32 and 46 pixels around the character and 1.7 and 4.2 pixels in distant areas. About 25% and 30% of the eye pixels were still exact zero RGB. The movement was driven by the game's navigation action. Controller input and complete chapter runs remain unverified.

At the original chapter 16 checkpoint for the private villa, the authored navigation action moved the character 0.893 m. A moving 3840 × 3552 eye pair carried the same native render stamp, 7147, in both eyes. Median horizontal disparity was about 45 pixels around the character and 8 pixels on distant rock. Median vertical disparity stayed within 0.02 pixels in both areas. Deep shadows remained visible. A separate same-frame color and depth sample 51.55 ms after movement failed the scene agreement check. Software D3D12 preserved both eye planes byte for byte. The background run stopped when it detected desktop input and verified restoration of the save and graphics settings. Chapters 1–16 have same-frame spot samples at this resolution. Full chapter runs remain pending.

The chapter 17 operations briefing recorded 2,303 theatre quads and zero projections in a 42-second background run. Desktop input ended the run before playable movement. In dev.openxr.6, chapter 18 showed the letterboxed yacht opening in theatre for 5,903 quads. The transition to a fullscreen conversation then returned to stereo while dialogue choices and subtitles were still visible on the primary image. Both 3840 × 3552 eye images carried native stamp 9801, with a wider camera, brighter sky and missing choices. Press F9 to view the original theatre image. The run ended during the yacht conversation and verified restoration.

In dev.openxr.8 OpenXR checks for visible responses in known conversation handlers. The two keyboard prompts seen on the yacht can also trigger the theatre via the existing primary image samples. Disabling `letterbox_theatre` disables both checks. [Test coverage and limitations](letterbox.md#english)

An original chapter 17 checkpoint inside the operations area allowed a 0.890 m navigation movement. Both moving 3840 × 3552 eyes carried native stamp 8646. About 16.27% of the raw eye pixels were exact zero RGB. In chapter 19, theatre held through the letterboxed shore opening and handed off to a full-resolution gameplay pair with native stamp 6182. The eye images lacked the primary image’s blue haze and objective text, and the sky looked brighter. At the original chapter 20 holding cells checkpoint, both 3840 × 3552 eye images carried stamp 3395 and showed the character, corridor and cells. The primary image had objective text. The alarm lighting differed between the raw eyes and the separately captured primary image, so the alarm phase needs a synchronized comparison. Desktop input ended the run before the movement test.

In the chapter 21 cemetery dialogue, dev.openxr.6 recorded 7,284 theatre quads and zero projections. Five primary samples had opaque bars. The final sample retained the Chinese subtitles. Desktop input ended the run and the original setup was restored. The credits transition remains unverified.

An offline D3D12 replay used a single depth-aligned blend map for both eyes at the stationary chapter 11 checkpoint. It added color to roughly 204,000–206,000 initially zero-RGB pixels per eye, with no changes to previously colored pixels or alpha. The 95th percentile of local fill-boundary luma jumps fell from about 49–50 to 1.5–1.7 code values. Between-eye luma differences at matched filled sites stayed below 0.54 code values at P95. Both wide-angle references failed the standard image agreement check. They were enabled only in the frozen replay after separate camera and game-clock verification. Live motion, masking cost and runtime integration remain unverified, and the player package excludes this experiment. [Replay sources and reproduction steps](https://github.com/gjc9620/007-first-light-vr/tree/experiment/wide-surface-replay/tests/surface_replay).

Synthetic D3D12 tests passed on an RTX 5090 D at full eye size, including layer transitions and rejection of mismatched render stamps. Physical Pimax optics, full campaign coverage and sustained 120 native pairs per second remain unverified. The standard Dream Air display supports up to 90 Hz. The [source loader](https://github.com/KhronosGroup/OpenXR-SDK/tree/f2448a8797c85814aa892efc1ab8707900fbcc78) is pinned and linked statically. The private simulated runtime is excluded from player packages.
