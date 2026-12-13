# OpenXR .19 追加测试

[安装与已知问题](../README.md) · [原有 27 轮逐章记录](campaign-19.md) · [试走数据](walk-19.csv) · [林道统计](forest-19.csv) · [English](#english)

**仍是实验版。** 第 1、13、14 章已从独立检查点完成短距离移动。第 1 章水下上岸、第 13 章夜路至公寓、第 14 章配装与电梯的连续流程仍待验证。遇到看不清的暗部、提示或字幕，可以按 **F9** 暂时用大屏看游戏原画。

沿用[同一份 .19 构建](https://github.com/gjc9620/007-first-light-vr/tree/518cbb51816cf3acd67d291f5c059f58545af987)。在 RTX 5090 D 上运行 Windows Retail 游戏，私有桌面静音，OpenXR 模拟头显为 90 Hz、每眼 3840 × 3552，桌面 1920 × 1080。使用 DLAA、高档路径追踪，关闭帧生成。没有实测实体头显、头部转动舒适度或实体手柄。

## 三处新试走与第 2 章对照

从原版检查点开始，通过游戏的寻路功能沿镜头方向请求前进 1 米。四轮都有实际移动回执，分别核对移动前、移动中及移动后的左右眼图。表中的序号取自移动中那一对，两眼序号相同、像素有差异。计时覆盖移动前后，角色只在其中一小段时间走动。每处只有一次 30 秒采样。

| 章节和检查点 | 轮次 | 移动距离 | 移动中两眼序号 | 30 秒不同来源的眼图对数 | 对/秒 | 接收间隔 P95 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 山脚 | 636 | 0.890 米 | 5458 | 1,153 | 38.43 | 33.58 ms |
| 2 办公室，已有记录 | 606 | 0.890 米 | 10073 | 1,434 | 47.80 | 22.67 ms |
| 13 公寓 | 638 | 0.890 米 | 9533 | 1,324 | 44.13 | 22.73 ms |
| 14 行政楼层 | 637 | 0.890 米 | 7792 | 1,126 | 37.53 | 33.71 ms |

每个窗口都收到 2,699 或 2,700 次投影，其中包含重复画面。表中按不同渲染来源计数，使用[应用计时记录](stereo-pacing.md)。P95 表示约 95% 的接收间隔不超过表中的数值。四处均未达到原生 120 FPS 所需的每帧 8.33 ms。90 Hz 模拟器无法验证实体设备 120 Hz 的显示效果。诊断采集和读回也会占用时间。

| 章节 | 大屏和双目 | 画面问题 |
| --- | --- | --- |
| 1 | 从首次提交算起，16.887 秒开始双目，42.931 秒读到实收眼图。 | 原画为雨夜，双目里的岩壁和地面偏亮，未看到左上角任务文字。未取得能核验的大屏图像。 |
| 13 | 22.921 秒实收大屏能看到门边的自行车。原画随后切到鞋和门口的人物。35.121 秒开始双目，53.776 秒读到实收眼图。 | 走廊与墙壁偏亮。约 21 秒加载期间出现连续 32 次空提交。 |
| 14 | 17.898 秒实收大屏能看到人物和楼层标志。18.665 秒开始双目，46.732 秒读到实收眼图。 | 左右眼约 25% 像素纯黑，地面偏白，原画下方的提示未见。 |

## 第 8 章林道

第 631 至 635 轮都从同一个林道入口重新加载，使用 .19 玩家插件和额外的私有诊断插件。每轮取前后两对原生眼图，另取一对送到模拟运行时的投影。下表仅列末次原生取样。原生取样来自色调映射前的左右渲染目标。

| 轮次 | 同帧序号 | 全图纯黑，左 / 右 | 下方中央纯黑，左 / 右 |
| --- | ---: | ---: | ---: |
| 631 | 9579 | 73.193% / 72.793% | 100% / 100% |
| 632 | 9970 | 72.882% / 72.586% | 100% / 100% |
| 633 | 10197 | 72.193% / 71.772% | 99.998% / 99.961% |
| 634 | 10212 | 71.290% / 70.837% | 99.120% / 98.775% |
| 635 | 10345 | 71.626% / 71.249% | 99.972% / 99.869% |

逐像素检查 RGB 三个通道是否同时为零，每眼 13,639,680 像素。沿用[林道检查](eye-lighting.md)的中央取样区，列为 1050–2789，下方行为 2150–3199，另取上方 0–1049 行作对照。坐标从零开始，每区 1,827,000 像素。原画能辨认车身与路面，眼图对应方向大面积发黑。真实黑色物体也会计入，机位和采样时刻不同，无法按百分比推断损失的物体面积。

[逐眼统计](forest-19.csv)中的 `first` 和 `last` 是原生采样，`submitted` 记录首次提交以来的秒数。两种采样没有公共帧号，不能相减来衡量 OpenXR 的影响。实收图过暗时仍可统计 RGB 数值，无法据此判定场景可玩。五轮都没取得同时通过校验的双眼材质和深度数据，照明问题的具体原因仍待确认。

## 第 16 章结尾自然进入第 17 章

第 639 轮从第 16 章结尾检查点启动，未重新载入第 17 章。定时原画共 69 张，画质核对 86 次。此前的第 622 轮从档案进入快艇，第 617 轮直接进入新闻和简报。三轮覆盖的剧情范围不同。

| 从首次提交算起 | 观察到的内容 |
| --- | --- |
| 21.520 秒 | 实收大屏能看到墙边人物和远处水面。 |
| 107.560 至 219.229 秒 | 原画可见日出、带字幕的墙边对白、远景和淡黑。 |
| 224.616 至 236.920 秒 | 两张黑场原画后出现新闻画面。在 228.498 秒附近有 2 次空提交，随后 58 次大屏，229.165 秒有 1 次空提交。 |
| 262.858 至 341.824 秒 | 行动室内的简报、人物对白和最后的背后镜头仍在大屏。 |
| 343.654 秒起 | 首次进入双目，直至日志结束为连续 7,650 次投影。347.838 秒的原画能看到任务提示。 |
| 404.532 秒 | 实收左右眼能看到人物、弧形墙面与天花板。地面偏亮，未见跟随标记。没有继续跟随目标。 |

全轮共有 30,872 次大屏、7,650 次投影、57 次空提交。空提交中有 54 次发生在开头 16 秒内。没有遇到提前投影。转场黑场期间的空提交也保留在统计中。

## 原画与图层时序

[逐张判定表](cinematic-frames-19.csv)包含原有 27 轮、3 轮新试走和第 16 章结尾跨章观察，共 31 轮。第 8 章的 5 轮材质诊断单列，不纳入这里的截图数量。系统从游戏主画面取样，另外记录 OpenXR 的每次提交，二者通过本机高精度时钟对照。

把 **955 张** 1920 × 1080 原画离线交给[同版本判定代码](../integrations/scene-camera/letterbox_policy.hpp)。每张取上下边界共 12 行、全画面 36 行，每行取 64 点，还检查回答选项所在的两行。只计算单张画面的初步分类。实际插件还使用连续样本、菜单、场景和相机状态来决定是否切换。

| 原画初步分类 | 仅大屏 | 大屏和空提交 | 仅双目 | 大屏和双目 |
| --- | ---: | ---: | ---: | ---: |
| 宽银幕 `wide` | 456 | 4 | 0 | 0 |
| 回答选项 `choices` | 7 | 0 | 0 | 0 |
| 全画幅 `full` | 101 | 0 | 234 | 2 |
| 未知 `unknown` | 147 | 3 | 1 | 0 |

CSV 的 `run` 是运行号，`chapter` 是进入时的章节，`shot` 是本轮定时原画编号。`capture_begin_sec` 从本轮首次提交算起。`layers` 列出一次截图请求开始至结束期间出现过的全部图层类型。Q 代表大屏，P 代表双目，E 表示没有提交任何图层。多字母只表示窗口中出现过这些状态，不表示先后顺序。`dossier` 表示暗色档案镜头的辅助边缘判据是否成立，单独使用不足以决定切换。

所有宽银幕和回答选项样本的窗口内都未见双目投影。部分宽银幕窗口里也有空提交。没有上下黑边的 CG、从一张原画到下一张之间的切换，以及字幕是否实际送达仍需其他证据。例如第 3 章第 607 轮第 22 张是拱门下的乘车镜头，原画能看到字幕，分类为未知，当时在投影。第 12 章第 620 轮有 3 次提前投影，定时原画没有捕捉到这 3 次。

## English

Run 639 started at the end of Chapter 16 and continued into Chapter 17 without a reload. The dawn dialogue, news footage and briefing stayed on the theatre screen apart from gaps with no layer. Three empty submissions occurred near the transition at 228–229 seconds. Stereo began at 343.654 seconds. The submitted views at 404.532 seconds showed the operations room and character, with an overly bright floor and no visible follow marker.

Three additional checkpoints in Chapters 1, 13 and 14 each recorded 0.890 m of movement using the game's own navigation. Both eyes in each moving pair shared a render serial and differed in pixel values. At 3840 × 3552 per eye on an RTX 5090 D with DLAA, high path tracing and frame generation off, the 30-second windows averaged **38.43, 44.13 and 37.53 distinct pairs/s**, respectively. The earlier Chapter 2 measurement was 47.80 pairs/s. These captures include stationary time and readback overhead. The 90 Hz software runtime cannot verify a 120 Hz physical display. See [timing data](walk-19.csv).

Five additional Chapter 8 runs showed severe black areas in the native eye targets. At the end of each run, 98.775% to 100% of pixels in a fixed lower crop had zero RGB. The material captures did not pass the two-eye checks. The cause remains open. Use **F9** to see the original view if detail or instructions are missing. [Pixel counts](forest-19.csv)

[Frame classifications](cinematic-frames-19.csv) cover the timed desktop images in 31 runs. Q means a theatre quad, P means a stereo projection and E means no submitted layer. A row lists every state seen during the capture window. All wide and dialogue-choice samples were free of stereo submissions during those windows. This check can miss short switches, including the three early projections previously recorded in Chapter 12. Full-screen cinematics, physical controls and the full campaign remain incompletely tested.
