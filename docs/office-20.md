# OpenXR .20 过场与章节标题复测

[安装](../README.md) · [OpenXR 设置](openxr.md) · [上一版的逐章测试](campaign-19.md) · [English](#english)

**dev.openxr.20** 在第 12 章开场增加了一段短暂的大屏等待。办公室对白应在大屏上，后续夜路交回控制后应切到双目。只使用 OpenXR 时启用，沿用游戏的手柄和键鼠。

## 哪些场景受影响

- 只在识别出办公室检查点、桌面原画为支持的 16∶9 SDR 画面、启动保护仍然有效时启用。其他章节的切换条件保持原样。
- 普通启动可以在三张持续至少 300 毫秒的全屏采样后提前进入双目。办公室开场有连续全屏画面时，先等到当前画面源启动满 3 秒。相比原来 1.8 秒的常规超时，多出约八次采样机会。
- 在此期间确认了宽银幕画面，就继续按过场规则显示，直到看到稳定的全屏画面。3 秒只约束这次额外等待。已有的黑场检测最长可等 12 秒。缺少完整原画采样时不会无限延长等待，连续 1.8 秒没有有效网格会结束这段额外保护。
- 同一次相机会话已经确认全屏并放行后，再切换光学参数或桌面分辨率不会重复启用办公室等待。新会话重新判断。游戏仍可能在切换时短暂没有提交图层。

## 为什么要复测到夜路

.19 的第 620 轮在首次提交后约 13.63 秒出现三次过早投影，约 33 毫秒后回到大屏。没有保存这三次的实收眼图。之后三轮各 50 秒的短测都没有复现。因此，一轮没有闪动不能证明问题消失。变化针对过早放开大屏的风险，上一版记录没有指出触发放行的具体条件。

复测时先检查办公室对话和镜头切换，再看到夜路恢复操作。对照主画面、实际图层时间线和双眼读回。启动保护触发时，日志里会出现 `Office intro startup protected`。这行日志本身不表示每一帧都正常。若字幕缺失或照明异常，可按 **F9** 暂时看原画。

## .20 实测结果

[打包源码](https://github.com/gjc9620/007-first-light-vr/tree/b4d5bb4271ce8a0c043f0a65ed6e0f846075cd31) · [上一版 21 章入口](campaign-19.md) · [检查点试走与性能](checkpoints-19.md)

本次使用 Windows x64 Retail 游戏、RTX 5090 D 和 OpenXR 软件模拟头显，设为每眼 3840 × 3552、90 Hz。桌面原画 1920 × 1080，DLAA、高档路径追踪，关闭帧生成。以下时间从各轮首次向模拟运行时提交算起。图层计数包含重复画面，空提交表示应用在该帧没有交付图层。六轮都在隔离桌面静音运行，结束后核对了存档、画质和音频还原。

### 办公室对白到夜路

| 冷启动 | 大屏提交 | 双目提交 | 空提交 | 首次双目 | 实收大屏取样 | 实收双目取样 | 两次原生采样的左右眼序号 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| 641 | 6,832 | 6,504 | 58 | 76.553 秒 | 19.609 秒 | 80.386 秒 | 5642 / 5642，7597 / 7597 |
| 642 | 6,839 | 6,503 | 58 | 76.631 秒 | 18.920 秒 | 80.442 秒 | 5853 / 5853，7816 / 7816 |

两轮都触发了办公室保护。各自前 50 秒收到 4,446 次大屏、55 次空提交，双目为零。办公室对白和车旁过场之后才出现首次双目。此后到记录结束均为双目投影。两次冷启动均未重现 .19 曾经出现的三次过早投影。旧版本也有三次短测没有复现，仍需观察。

每轮取了两对原生眼图，每对的左右渲染序号相同、像素有差异。模拟运行时收到的眼图能看到夜路和车流，路面和天空偏亮。桌面原画中的字幕和任务提示在抽查的眼图里没有看到。原画和实收图层的采集时刻有差别。测试停留在车后视角，未操作车辆。

### 章节标题和拘留室过场

第 6 章第 644 轮在约 62.331 秒从夜店过场切到双目。63.839 至 64.042 秒和 64.274 至 64.465 秒各取了一张原画，均显示「A NIGHT OUT」。其间 64.109 秒实收的左右眼里看到了舞池和人物，红光很强，两眼均未见标题。

第 20 章第 645 轮的拘留室过场中，16.954 秒突然出现一次双目投影，约 11 毫秒后恢复大屏。原画采集窗口覆盖 16.121 至 17.060 秒，采到的是宽银幕拘留室镜头。没有这一次投影的双眼读回，无法确认其中的内容。随后连续收到 11,481 次大屏，约 144.532 秒开始连续投影，才取到第一对眼图。走廊的天花板和墙壁明显发黑。

第 646 轮再次出现同类现象。16.132 秒起连续三次双目投影，约 33 毫秒后回到大屏。没有这三次的眼图。143.654 秒开始连续双目。第二轮特意等到走廊才采集实收双眼。

原画在 146.265 至 146.481 秒和 146.706 至 146.906 秒两次取样，都看得到「FOR ENGLAND」，下一张原画仍有标题。146.554 秒的实收左右眼均未见标题，红光非常强。走廊警示灯会闪烁，不能由这组采样确定色差的原因。两轮均未继续跟随。

想看完整标题时，可以在过场结束前按 **F9** 保持大屏，等标题消失后再按一次恢复自动模式。

[逐轮数据](observations-20.csv) 记录了原画张数、实际提交、首次投影及末段连续投影的开始时刻与次数。带有两组原画时间的行，分别在读回双目前后取样。每张原画的时间范围从请求到采集完成，原画和双眼并不精确同步。原生双眼序号另行取样。缺少读回时相应字段留空。

### 第 21 章墓园、名单和标题页

第 643 轮从墓园自然播到片尾。约第 285.71 秒读回的 OpenXR 大屏显示制作人员名单。后续原画仍见滚动名单，第 1,049 至 1,090 秒的采样显示版权页，第 1,109.86 秒有加载画面，第 1,129.95 秒已看到带有「[F] 开始游戏」的标题页。第 1,171.07 和 1,191.28 秒原画再次确认该页。未按键继续，未验证再次开局。

**片尾的逐帧核验未通过。** 从第一次到最后一次提交跨越约 1,225.90 秒。第 551.565 至 552.576 秒之间缺失约 1.01 秒的运行时记录，缺口内的图层未知。可用记录合计 110,181 次大屏、60 次空提交，未见双目投影或无效提交。其中 58 次空提交出现在启动阶段，其余两次在约 166.91 和 1,099.96 秒。插件的累计计数也未显示切入双目，无法据此补回缺失的逐帧记录。

### 适用范围

39 项自动测试通过，包含安装与卸载检查。上述 .20 游戏实测包括第 6、12、20、21 章的片段。其余章节请查阅对应版本的记录。尚未完成逐关连续通关、全部过场与选择分支、实体头显或原生 120 FPS 的验证。上一版发现的第 8 章林道黑块尚未修复。

试用包 `FirstLightVR-0.1.0-dev.openxr.20-win64.zip` 的 SHA-256 为 `824200e5f2beb51594132da9cd8f186ac3c8244d0064fc38f0e1862790474a29`。上面的测试结果在打包后补入仓库，包内说明保留打包时的版本。

## English

The .20 OpenXR build adds a short startup hold at the Chapter 12 office checkpoint. With a supported 16:9 SDR primary and fresh samples, apparently full-screen images cannot end this additional hold before the current primary reaches three seconds. Confirmed letterbox footage and the existing black-transition rules can keep the screen longer. Missing full-grid samples have a separate 1.8-second timeout. Once full-screen gameplay is confirmed and released, changing optics within that live session will not arm this office hold again.

One .19 run submitted three early projections during office dialogue. Three further short runs did not repeat it. Check both the office dialogue and the subsequent drive. The log entry `Office intro startup protected` confirms activation only. Use **F9** for the original screen when text or scene detail is missing.

### Results on the packaged .20 build

On two separate Chapter 12 starts, the first projection arrived 76.553 and 76.631 seconds after the first OpenXR submission. Each initial 50-second window had 4,446 quads and 55 empty submissions. Four sampled native pairs had matching left and right render serials with different pixels. The sampled stereo road scene was too bright and lacked visible subtitles and objective text. We did not drive the vehicle.

In Chapters 6 and 20, desktop captures immediately before and after the sampled stereo submission both showed a chapter title. Neither eye contained a visible title at 64.109 seconds in Chapter 6 or 146.554 seconds in Chapter 20. The two capture windows and the submitted eyes spanned less than 0.65 seconds in each case. Red lighting was intense in both stereo samples. Use **F9** to keep the original screen through the title, then press it again to restore automatic switching.

Chapter 20 also switched early during the holding cell scene on both starts. One projection at 16.954 seconds on the first run and three starting at 16.132 seconds on the second run preceded a return to the screen. No eye readback exists for these brief events. Sustained projection began at 144.532 and 143.654 seconds respectively. See the [per-run counts and timestamps](observations-20.csv).

In Chapter 21 a captured OpenXR quad showed the credits at 285.71 seconds. Desktop captures showed the copyright screen, loading and the title prompt by 1,129.95 seconds. No input was sent to continue. The recorded trace contains 110,181 quads, 60 empty submissions and zero projections. **One interval is unknown.** Runtime records are missing from 551.565 to 552.576 seconds. The continuous trace check failed.

All 39 automated tests passed. Game checks used a 90 Hz software runtime at 3840 × 3552 per eye. Repeated submissions count toward these totals. The six .20 runs cover parts of Chapters 6, 12, 20 and 21. Physical headset behavior, the full campaign, all cinematic branches and native 120 FPS remain unverified.
