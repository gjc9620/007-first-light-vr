# OpenXR .23 至 .25 夜景补偿与交换链

[安装和控制](../README.md) · [.22 马耳他复测](malta-22.md) · [手动补偿记录](eye-lighting.md) · [English](#english)

## 使用

OpenXR 在第 5 章马耳他训练和第 13 章夜路的指定检查点自动检查曝光。从第 12 章进入夜路时，需要游戏已切换到同一个夜路检查点。补偿只影响双眼，不改变主画面、菜单或过场大屏。若不希望使用，退出游戏，在 `Retail/mods/FirstLightSceneStereo.ini` 已有的 `[rendering]` 节设置 `auto_night=false`。恢复自动模式时改成 `true`，同时关闭 `night_stereo` 并重新启动游戏。

**Ctrl + Shift + F5** 切换到手动控制。默认首次按下强制降低 2.25 EV，再按一次回到 0 EV，自动判断在本次进程内停止。已有 `night_stereo=true` 的安装仍从手动减光开始。看不清时按 **F9** 查看完整原画，随后再按一次恢复自动切换。

## .24 训练过场后的检查点

训练开场和过场结束后有两个不同的检查点。新版允许过场后的检查点单独触发测光。该信号不延长过场，不驱动大屏切换。切换检查点后，旧的配对历史失效，必须重新拿到两次一致的有效结果才能减光。

`xrNightScene` 表示最近一次检测的场景。0 表示未选中测光场景，1 为马耳他开场，2 为夜路，3 为马耳他过场后。`xrNightPrimary` 记录当前保存的主画面采样编号。两者用于区分场景选择与画面配对。是否已经减光仍需查看 `xrNightEV`。

### .25 马耳他实测

第 776 轮从第 5 章训练检查点进入，使用 .25 的场景插件，观察 246.56 秒。软件 OpenXR 运行时为 90 Hz，双眼各 3840 × 3552，主画面 1920 × 1080，DLAA、高路径追踪、关闭帧生成。观察期间未发送操作。游戏正常退出，安装、存档、图形设置和音频均核对恢复。

| 时刻 | 实际观察 |
| --- | --- |
| 30.576 秒 | 实收大屏有“七月”标题和白天训练画面。原画之后经过黑场、夜间多人对话和掩体镜头。 |
| 137.831 秒 | 大屏切入双目。此后连续记录 9,785 次投影，包含重复显示。此次切换未见空提交。此前载入期间有 58 次空提交。 |
| 141.009 秒 | 实收两眼可见木箱、水箱、红桶、蹲伏的角色和拱门。两眼中的衣物、天空和地面仍偏亮。邻近原画里的字幕、左上目标和小地图未见。 |

场景从开场编号 1 切换到过场后编号 3。54 条带匹配编号的测光状态均有负补偿，首次约 −2.17 EV，随后达到 −2.25 EV。独立原生眼图的渲染序号同为 13808。测光日志、实收眼图和原生眼图分别取样，不能逐帧对应。训练仍待实玩，公寓走廊是该章另一个入口。

按下文的线性亮度取样方法，实收左眼和右眼中位数分别为 0.02399 和 0.02389。重新计算 .23 第 722 轮实收图得到 0.09147 和 0.09105。两场取样的时间和视角有差别。这组结果证实测光已触发，夜间光照和材质仍需处理。

### .24 验证边界

[.24 打包源码](https://github.com/gjc9620/007-first-light-vr/tree/79d4f88f7a8525cdc906e9eb47318ed1e35efdcf)对应的 ZIP 有 55 个文件，其中包括 11 份许可文件。SHA-256 为 `bde6d05f6c3f230ec9bdb41c4995bc64a71f69d549c23772f217d991b63d4e31`。40 项自动化测试全部通过，包括 34 项模拟输入与回正检查。尚未在实体头显或实体手柄上验证。

用三次马耳他训练的旧采样分别做离线回放。每次指定为过场后场景，固定主画面与两眼样本，每 150 毫秒构造一组新编号，眼图与主画面使用相同编号。约 2 秒后，三组补偿都接近 −2.25 EV。把主画面编号错开一次、移除主画面采样，或把场景换为无关检查点，都无法触发减光。旧截图来自相邻时刻，配对与场景是人为指定的。回放只能核对测光逻辑。

第 740、750 轮游戏复测分别在约第 84、80 秒因桌面输入终止，均已核对恢复。日志中观察到开场编号 1，尚未到过场后的双目镜头。训练夜景能否自动触发仍待游戏验证。

## 如何判断夜景

1. 复用已读回的 SDR 主画面采样行，按实际通道顺序和 sRGB 曲线解码。选择中央 52 × 26 个样点，检查线性亮度的中位数和第 80 百分位数。只接受已确认的全屏画面。
2. 使用现有的 16 × 16 双眼原色样本，要求两眼有同一原生渲染序号，主画面和眼样本来自同一次 SDK Present。检查相机、场景、双眼资源、光学配置和主画面来源。主画面的最终游戏生产序号不可查询，无法证明三个画面在同一模拟时刻完成。
3. 估计原有双眼测光的稳定增益，比较两个视野中央区域的亮度分布。两眼必须都有细节、差异合理，且都明显亮于原画。主画面和眼图的视野与采样密度不同，这一步只估算亮度差。两个相近的有效结果才会触发，平滑调整同一个系数，最多降低 2.25 EV。读数过期后回到原有曝光。切换相机、场景或大屏会重置测光。
4. 保留原来的两台相机、同帧要求和全尺寸眼图。没有增加 GPU 读回或复制原画到双眼。旧的 `reference_exposure` 路径在 OpenXR 中仍然禁用。

在 `Retail/ZKntSDK.log` 查看 `xrNightMatchedPresent` 和 `xrNightEV`。前者记录最近配对成功的主画面编号，后者是自动补偿的 EV 值。匹配成功也可能因画面条件不符而保持 0 EV。手动模式另看快捷键日志。补偿不会恢复缺失的材质、照明、字幕、任务提示，也不能修正第 8 章原生眼图三通道全零的区域。

## 交换链缓存

每次枚举 OpenXR 交换链图像时验证目标并创建渲染目标视图。每只眼使用自己实际取得的图像索引。菜单尺寸改变时排空旧命令并重建目标表。原有的像素转换、光学裁切、源图校验和跨队列同步仍然执行。

WARP 离线测试对两张目标图轮换传送 12 对画面。旧路径在传送时验证目标和创建视图各 24 次。预建路径在初始化时各执行 2 次，后续传送时均为零。计数来自独立测试副本，不能据此推算帧率。若驱动连续拒绝 GPU 栅栏信号且设备仍报告正常，退出时的资源回收行为尚未实测。

## .23 游戏复测

[打包源码](https://github.com/gjc9620/007-first-light-vr/tree/5a01c860523429dd30ff0e6d58e7e3a70d6da717)对应的 ZIP 包含 55 个文件和 11 份许可文件。SHA-256 为 `75ec65fbb76af488deb924512955fb3adb6d04413ae435a3039c86be650bcc32`。40 项自动化测试通过。以下实测记录在封包后补入仓库。

测试以 .11 为安装基线，临时使用各版本 ZIP 里的场景插件和私有测试配置，使用独立存档、后台桌面和单独的游戏静音。每次核对退出还原。主画面为 1920 × 1080 SDR，软件模拟 OpenXR 90 Hz，每眼 3840 × 3552，DLAA、高路径追踪、关闭帧生成。每轮从独立检查点自然播放，未操作角色或车辆。

### 实收画面的亮度

秒数从本轮模拟运行时第一次提交算起。对实收的每只眼浮点图像分别取样，横纵从像素 4 起，每隔 8 像素取样一次。下表给出线性亮度中位数，权重为红 0.2126、绿 0.7152、蓝 0.0722。这里统计的是最终眼图，测光算法另用低密度原生样本。不同轮次的时刻和车辆位置可能不同，不能据此计算逐帧减光率。

| 场景 | 版本与轮次 | 实收大屏秒数 | 实收双目秒数 | 左眼 | 右眼 |
| --- | --- | ---: | ---: | ---: | ---: |
| 第 13 章夜路 | .21 · 688 | 47.175 | 62.164 | 0.12177 | 0.12121 |
| 第 13 章夜路 | .23 · 721 | 49.264 | 63.353 | 0.05301 | 0.05289 |
| 第 5 章训练 | .22 · 710 | 37.297 | 142.986 | 0.09092 | 0.09044 |
| 第 5 章训练 | .23 · 722 | 36.605 | 144.172 | 0.09147 | 0.09105 |

**第 13 章**　大屏中能看到车窗和中文字幕。第 59.142 秒进入持续双目，连续 4,717 次投影。26 条就绪日志记录了测光配对和负补偿量，最低 −1.46 EV，最后一条为 −0.92 EV。眼图比 .21 同一处暗，前景路面仍明显偏亮，眼图里看不到邻近原画中的任务和对白。主画面和眼图的视野与取样时刻不同。

**第 5 章**　第 29.027 秒起连续 111 次空提交，约 1.23 秒。第 30.261 秒恢复大屏，连续 9,793 次，能在大屏看到天台和红旗。第 139.071 秒切入双目，随后连续 9,665 次投影。本轮没有重现提前切换。122 条就绪日志中均未记录测光配对，自动补偿保持在 0 EV。眼图仍有蓝天，与邻近的夜景原画相差很大。建议按 **F9** 查看原画。该轮日志没有记录进入可操作阶段后的检查点，无法判断是哪项配对条件未满足。

统计中的提交次数包含重复显示。两次独立观察均不能代表全章、真实头显或原生帧率。

## .24 手柄和性能实测

### 第 10 章办公室

第 743 轮使用 .24 场景插件和进程内的[私有输入映射](input-21.md)，只完成计划中的前两步。第 135.331 秒从大屏切入持续双目。角色前进 2.20 秒，游戏端读到 40 次按下状态，位移 3.781 个游戏坐标单位，原画显示开门提示。随后发出 0.22 秒交互，游戏端读到 4 次，原画显示门已打开。两个动作窗口分别收到 257 次和 70 次投影，包含重复画面。眼图另在最初切入双目时取样。

开门后的右门框与旧参考图不符，测试器停止，没有执行余下的横移和前进。加入开门动画中另一张完整参考图后，离线复核能识别本次画面，合成的混合特征和关门画面未通过。这次结果仍按两步记录。

### 第 14 章走廊

RTX 5090 D，1920 × 1080 主画面，双眼各 3840 × 3552，DLAA、高路径追踪、帧生成关闭。两次冷启动停在同一处，分别记录 30 秒。软件时钟决定请求节奏，每对新画面必须包含同一游戏帧内两只眼的采样，且游戏渲染序号递增。P95 是相邻两对新画面间隔的第 95 百分位数。

| 模拟时钟 | 轮次 | 新画面对数 | 每秒新画面对数 | 间隔中位数 | P95 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Dream Air 90 Hz | 741 | 1,107 | 36.90 | 22.47 ms | 33.70 ms |
| 实验 120 Hz | 742 | 1,098 | 36.60 | 25.09 ms | 33.62 ms |

两轮的每个完整 1 秒窗口都是 35 到 38 对。所有相邻间隔均超过 120 FPS 对应的 8.33 ms。预览路径中带 GPU 时间戳的工作平均分别占 0.161 和 0.160 ms，未包含游戏场景的完整渲染成本。先前 [.21 同一位置](titles-21.md)测得每秒 38.77 和 38.53 对。本轮略低，两个版本各只有一组，不能据此判断交换链缓存对性能的影响。主画面能看清走廊，眼图预览中有大片暗区。未验证实体头显、持续游玩帧率或头动延迟。

## English

The .24 controller trial in Chapter 10 moved the character and opened the first door. The next visual check stopped the test after two of six planned actions. In Chapter 14, 30-second stationary captures at 3840 × 3552 per eye produced 36.90 fresh pairs/s at a simulated 90 Hz and 36.60 pairs/s at a simulated 120 Hz. Each one-second bin held 35 to 38 new pairs. The 120 FPS target remains unmet.

Build .25 completed a 246.56-second in-game check at the Chapter 5 Malta training checkpoint. The runtime received the July title on the theatre screen at 30.576 seconds. Stereo resumed at 137.831 seconds. Logs showed a correction down to −2.25 EV. Both eyes at 141.009 seconds still showed bright ground and clothing. Mission text, subtitles and the minimap were missing. No movement was attempted.

Build .24 checks the separate post-film checkpoint. Repeated static samples with simulated matching frame numbers reached −2.25 EV in three historical Malta scenes. Both .24 attempts at the Malta training sequence stopped on desktop activity before the transition. The .24 runs could not verify the correction in game.

Automatic night metering is limited to the Malta training and Pepper night drive checkpoints. It compares sparse, matching primary and eye samples, then smoothly attenuates both eyes together by up to 2.25 EV. Set `auto_night=false` under `[rendering]` to disable it. **Ctrl + Shift + F5** takes manual control until the game exits. **F9** shows the original screen. The cache builds render target views once per swapchain image. CPU call counts do not predict the resulting frame rate. Black geometry and missing HUD layers remain unresolved.

In the .23 tests, the Chapter 13 drive produced 26 paired status readings. The final reported adjustment was −0.92 EV. Both delivered eye images were darker than the earlier .21 captures, though the road was still bright. Chapter 5 switched from the rooftop movie to sustained stereo at 139.071 s. None of its 122 ready-state reports showed a metering match. The scene was still much too bright. Press **F9** for the original image. The separate runs sampled different instants.
