# .26 模拟手柄与逐章画面对照

[安装与切换](../README.md) · [第 1、7、8、9 章与第 14 章计时](movement-24.md) · [较早的 21 章入口抽查](survey-21.md) · [English](#english)

**在双眼中看不到车身、路面或字幕时，按 F9 暂时使用大屏。** 再按一次恢复自动切换。大屏可用双击 L3 或 F8 回正。安装包不含测试手柄。

**.26 已抽查 21 章。** 前 20 章各有至少一次游戏读到模拟操作的记录，第 21 章观察墓园与片尾开头。各章从独立入口启动。此页的前推表覆盖 15 章，另见[水下、办公室与配装](movement-24.md)、[游艇对白](#第-18-章游艇对白)和[片尾取样](#第-21-章墓园与片尾)。尚未连续打通所有关卡。

以下使用同一份 [.26 场景插件源码](https://github.com/gjc9620/007-first-light-vr/tree/91c484e54d2a2f3c0cdf674753d2ab1727fd6af7)构建的 ZIP。在 Windows Retail 1.4.0.0 中，从各自的原版入口启动。模拟 OpenXR 每眼 3840 × 3552，90 Hz，原画 1920 × 1080。DLAA、高路径追踪、关闭帧生成。每轮均在游戏退出后核验玩家存档和原有设置。

测试器只在隔离的游戏进程内将模拟左摇杆前推映射为 W。尝试一次 2.20 秒前推，实际操作需要当轮连续投影、同帧眼源和游戏输入设备就绪。读取次数表示游戏读取了多少次按下状态。位移为前推起止的游戏坐标距离。车辆惯性和演出也会改变位置。原画、实收大屏、实收双眼和引擎原生眼对是不同的采样，不能把它们当作同一时刻。双眼内部的同帧记录以原生渲染序号为准。

第 3 章另有一次前台变化触发后台保护，提前结束。第 5 章另有一次在加载公寓时以 `0xC0000005` 退出，Windows 显示故障模块为 `steam_api64.dll`。当时尚未发送手柄输入。故障模块不足以确定根因。两次均已恢复原设置和存档，均未计入下表。

时间单位为秒，从该轮首次运行时提交起算。原画数只统计定时抽帧，包含载入、转场黑画面和静止画面。首次投影只代表开始提交双目层。实收列需要模拟运行时的像素读回并通过完整性检查。横线表示没有合格样本。

| 章 | 轮次 | 原画数 | 实收大屏 | 首次投影 | 实收双眼 | 原生左右眼序号 | 按住读取 | 位移 |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 2 | 820 | 17 | 17.221 | 48.654 | 76.765 | 3889 | 44 | 1.128 |
| 3 | 816 | 27 | 22.965 | 24.131 | 146.731 | 5012 | 46 | 5.396 |
| 4 | 821 | 20 | 22.297 | 71.031 | 100.764 | 5046 | 42 | 0.662 |
| 5 | 818 | 17 | 24.255 | 56.563 | 84.063 | 8806 | 31 | 3.633 |
| 6 | 819 | 19 | 42.553 | 73.219 | 97.986 | 5793 | 31 | 4.316 |
| 8 | 799 | 20 | 19.865 | 87.265 | — | 5818 | 24 | 4.385 |
| 10 | 814 | 28 | 23.963 | 134.307 | 151.740 | 8307 | 37 | 3.751 |
| 11 | 810 | 29 | 23.965 | 139.454 | 155.798 | 5991 | 34 | 8.014 |
| 12 | 811 | 26 | 30.831 | 78.753 | 139.075 | 3566 | 30 | 6.869 |
| 13 | 809 | 18 | 48.642 | 60.219 | 87.842 | 12029 | 33 | 8.063 |
| 15 | 808 | 13 | — | 16.019 | 61.030 | 3962 | 43 | 4.314 |
| 16 | 812 | 28 | 30.418 | 107.763 | 153.808 | 7399 | 32 | 9.032 |
| 17 | 822 | 29 | 54.276 | 140.208 | 152.508 | 7099 | 24 | 4.182 |
| 19 | 807 | 21 | 43.320 | 82.353 | 103.776 | 5655 | 69 | 5.485 |
| 20 | 813 | 31 | 61.898 | 149.086 | 167.797 | 7893 | 62 | 10.117 |

## 按画面复核

| 章 | 可见情况与限制 |
| --- | --- |
| 2 | 实收大屏显示入口人物。角色前进到闸机旁，前推期间两眼都能看到桌面、闸机和大厅，天花板有一片深黑区域。未确认通过闸机。 |
| 3 | 下车片名的原画落在 123.376 至 128.509 秒的大屏段。实收大屏取自此前的乘车画面。前推后原画提示按住 Shift，运动中两眼的人物和地面大面积发黑，纯黑占比约 65%。 |
| 4 | 书房大屏有中文字幕。开门后角色短距离移动，实收双眼能看到同伴、门框和 THEIA 大厅，地面与衣服偏亮，未确认角色走出电梯。 |
| 5 | 加载异常后以相同配置重测。大屏显示公寓入口，人物随后在走廊前进。双眼左墙与部分天花板全黑，左眼纯黑像素约 46.34%，右眼约 45.77%。 |
| 6 | 卡座过场出现在实收大屏。前推后人物走入人群。双眼中地板和脚边大面积偏红，人物偏蓝，没看到任务和状态图标。 |
| 8 | 树和天空可见，车身和路面在双眼中大面积发黑。两张提交图都未通过完整性检查。车辆此前就在行驶，位置变化无法单独归给这次前推。 |
| 10 | 进门对白大屏有字幕。前推后原画出现开门提示，本轮未开门。运动中的双眼能看到木门、红毯和人物，画面偏亮，目标和距离指示缺失。 |
| 11 | 档案大屏有字幕。沙漠车队先自动驶入，临近前推时车已近乎停稳，输入后又向前移动。双眼中的车尾和备胎接近全黑，未见原画中的任务与字幕。 |
| 12 | 办公室大屏接到车旁对白，黑场附近有两次单帧空提交。车辆自静止向前驶过路口。双眼里的车灯与路面明显偏亮，未见任务和距离指示。 |
| 13 | 车旁对白大屏有中文字幕。黑车在前推后驶过身边的车辆。实收眼图能看见同排车辆，路面发白，未见原画中的对话字幕和目标距离。 |
| 15 | 前推后接待台和接待员更近了。原画里外套上有一抹蓝光，双眼画面里大半个天花板和衣服都偏蓝，后墙偏黑。没有取得实际大屏图像。 |
| 16 | 档案大屏有中文字幕。快艇原本就在移动，不能单凭位移证明可控。双眼里的码头、船身和岩壁大面积发黑，水面像能透视到底部，未见任务提示。本轮未复现加载崩溃。 |
| 17 | 大屏可见蓝色背景前的发言人与中文字幕。角色走向楼梯，实收双眼里的外套和地面偏亮，原画高处的青色目标标记缺失。 |
| 19 | 大屏可见冰岸人物近景和字幕。前推后角色沿雪地前进。双眼左侧水岸有黑块，未见原画中的任务、字幕与状态图标。 |
| 20 | 拘留室对白大屏有字幕。原画出现片名时仍在大屏模式，片名本身未取到大屏像素。人物已跑进走廊，左眼 51.11%、右眼 51.09% 的像素全黑，天花板和墙面严重缺色。 |

所有结果只覆盖指定入口和短时操作。尚未验证实体头显显示、实体手柄回正、连续通关或全部剧情分支。原版存档、游戏截图和私有测试组件均留在本机。

## 第 18 章游艇对白

测试在游艇开场的同一个原版检查点分别启动。每轮观察约 120 秒，显示为大屏，未进入双目。测试器将模拟摇杆方向映射到游戏自己的键位。这里的 A 和 S 对应画面上的键盘提示，玩家继续使用原手柄上的游戏操作。

| 轮次 | 模拟操作 | 首轮选项 | 接下来的原画 |
| --- | --- | --- | --- |
| 845 | 不操作 | 65.726 至 79.580 秒的五次取样可见，82.908 秒已收起 | 约 86 秒的字幕追问对方身份。 |
| 835 | 向左一次，映射到 A，180 毫秒 | 69.417 秒实收大屏可见两个选项。73.147 秒派发，游戏读到 2 次按下。74.071 秒观察到提示收起 | 约 77 秒的字幕同样追问身份。约 97 秒可见下一轮回答选项。 |
| 849 | 向下一次，映射到 S，180 毫秒 | 67.986 秒实收大屏可见两个选项。71.116 秒派发，游戏读到 2 次按下。71.970 秒观察到提示收起 | 约 72 和 73 秒的两张原画中，角色都在询问幕后客户。约 78 秒看到对方回答。 |

时间均相对本轮首次 OpenXR 提交。原画列按截图请求的开始时间标记，各轮载入与动画进度不同。第 845 轮的实际大屏像素取于 60.564 秒，当时仍是两人坐在甲板上的镜头。五次选项取样来自原画，首尾请求相隔 13.854 秒。无输入也会走到身份问题，单看选项消失或这一句字幕不能确认选择了不同的回答。 选择 S 后的问答与另外两轮不同，支持该轮选择有效。没有继续验证结局或长程分支。输入后的字幕取自原画，未逐句读回大屏像素。

## 第 21 章墓园与片尾

第 848 轮从墓园检查点单独启动。观察 231.54 秒，全程不发送输入。第 31.520 秒实际读回的大屏能看到墓碑边的两人近景和中文字幕。逐张核对 36 张定时原画，约 146 秒出现圆形构图和走动的人物，159 秒可见英文短句，171 秒可见中文片名，178 至 228 秒的九张图中均可见演职员名单。

本轮有 20,785 次大屏提交，55 次空提交，没有双目提交。空提交中 54 次在开头约 8 秒内，另一次在 166.831 秒。大屏提交可能包含重复画面。片尾文字的依据为原画，未读回这一段的大屏像素。观察截止时仍在播放名单，未核对片尾返回标题。

## English

**Build .26** has individual samples in all 21 chapters. The game read simulated input in each of the first 20. Chapter 21 was observed without input. The movement table above covers 15 chapters. The [separate movement report](movement-24.md#english) covers underwater input, office doors, loadout navigation and L3 timing. We have not completed the campaign in VR.

**Chapter 21, cemetery and early credits.** Run 848 started independently at the cemetery and ran without input for 231.54 seconds. The theatre image at 31.520 s showed the two speakers and Chinese subtitles. The 36 scheduled desktop captures included the circular transition, the title and nine samples of credits, ending at about 228 s. The runtime received 20,785 quads with possible repeats, 55 empty submissions and no projection. One empty submission occurred at 166.831 s, the rest in the first 8.1 s. This run did not read back the credit text from the headset layer or reach the title menu.

**Chapter 18, yacht dialogue.** Each run started at the same checkpoint and stayed in theatre for the approximately 120-second observation. In run 845, five desktop captures requested between 65.726 and 79.580 s showed the first two choices. At 82.908 s they were gone, with no user input. The following subtitle asked about identity. The runtime pixel readback came earlier, at 60.564 s. In run 835 the submitted quad at 69.417 s showed both choices. A single simulated left-stick deflection mapped to the A key at 73.147 s. The game sampled the 180 ms hold twice. By 74.071 s the prompt had closed. The desktop showed the same question about identity and later the next set of choices. Reading the key is confirmed. The first subtitle alone cannot distinguish this response from the timeout. In run 849, the actual theatre image at 67.986 s showed the choices. A downward deflection mapped to S at 71.116 s produced two held reads. The prompt had closed by 71.970 s. The next two desktop images showed a question about the client behind the speaker. This verifies a different immediate line. It does not establish a different ending. The post-input subtitles were checked on the desktop only.

A private test fixture mapped one 2.20 second forward stick hold to the game's keyboard input in each eligible scene. The mod ships without the fixture. Each row in the first table lists the chapter, run, number of periodic desktop captures, time of captured theatre picture, first projection, time of captured stereo views, shared native render serial, held input reads and distance in game coordinates. The clock starts at the first runtime submission. Missing or rejected samples have a dash. The original screen, simulator readbacks and independent native samples can have different timestamps.

- **Chapter 2** The theatre image showed the entrance. The character advanced to the gate. Both eyes showed the reception counter and gates with a dark ceiling patch. Crossing the gate remains unverified.
- **Chapter 3** The dismount title faded in the desktop picture during the theatre interval from 123.376 to 128.509 s. The actual theatre readback was taken earlier in the vehicle. Forward movement triggered a Shift tutorial. Roughly 65% of each moving eye was pure black.
- **Chapter 4** The office theatre picture showed subtitles. The character moved a short distance at the open lift door. Both eyes showed the companion, frame and THEIA lobby. Clothing and flooring were bright. Exiting the lift remains unverified.
- **Chapter 5** The retest loaded the apartment and the character walked along the corridor. The left wall and parts of the ceiling disappeared into black, covering 46.34% of the left image and 45.77% of the right.
- **Chapter 6** The theatre readback showed the group at the table. The character moved into the crowd. A strong red cast covered the floor and people looked blue. The objective and status icons were absent.
- **Chapter 8** The forest road failed. The car and road were almost black in both eyes. The vehicle was already moving.
- **Chapter 10** The subtitled meeting led into an office. The character reached the open-door prompt on the original screen. Both eyes showed a brighter rug and room with no objective marker. No interaction was attempted in this run.
- **Chapter 11** The desert vehicle moved during the intro, slowed almost to a stop and moved again on input. Its rear panel and spare tyre were nearly black in both eyes.
- **Chapter 12** Office dialogue led into the street sequence. Two isolated empty submissions occurred around the cut. The stopped car moved forward on input. Both eyes showed bright headlights and road surfaces without the objective or distance marker.
- **Chapter 13** The car moved from a standstill after the subtitled street sequence. The road looked much brighter in stereo. The distance marker and subtitles were missing.
- **Chapter 15** The character approached the reception desk. A blue cast covered the ceiling and jacket in both eyes. No theatre image was captured.
- **Chapter 16** The dossier appeared in theatre with subtitles. The boat was already moving. Parts of the hull, pier and cliffs were deeply shadowed and the water looked transparent in both eyes. This run loaded without crashing.
- **Chapter 17** The theatre picture showed the speaker and subtitles. The character walked towards the stairs. The floor and jacket were bright and the cyan waypoint was missing in both eyes.
- **Chapter 19** The character ran along the ice shore after a subtitled film. Both eyes showed dark patches along the left shoreline and lacked the objective and subtitles.
- **Chapter 20** The theatre capture showed the detention scene with subtitles. The desktop title appeared while theatre was active. The title itself was not captured in the theatre layer. The character ran down the corridor. Black pixels covered 51.11% of the left eye and 51.09% of the right eye.

A separate Chapter 3 run ended when the foreground window changed. A separate Chapter 5 attempt crashed during loading with `0xC0000005` before any controller action. The faulting module alone cannot establish the cause. Both attempts restored the player setup and are excluded from the table.

These are independent short tests on a simulated 90 Hz OpenXR headset at 3840 × 3552 per eye. A complete playthrough, every story branch and a physical headset remain unverified. Press **F9** for the original screen if the road, objective or subtitles are missing.
