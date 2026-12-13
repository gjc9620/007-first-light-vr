# 逐关过场复查

[.19 全 21 章的入口和检查点](campaign-19.md) · [逐轮数据](campaign-19.csv)　下方保留跨版本复测、旧版对照与未通过的项目。

**.14 夜景复测**　第 12、13 节各跑两次，检查办公室到夜路的过渡、原画大屏和投影层亮度。第 13 节有一轮在进入双目后短暂回到大屏。[四轮数据与图像差异](eye-lighting.md)

## .19 实机复测

测试用实际 Windows 游戏和软件模拟的 OpenXR 头显，模拟时钟 90 Hz。双眼各 3840 × 3552，DLAA、高路径追踪，关闭帧生成。启动检查点用隔离的存档副本。未接入实体头显。

第 5 节马耳他训练。603 轮观察约 245 秒，604 和 608 轮各约 100 秒。603 和 604 的大屏实收是室内的「七月」标题，608 则读到屋顶旗帜前的「七月」标题。三轮均无统计窗口缺失，未记录到过场期间误切双目。603、604 约第 28 秒仍分别有连续 70 和 66 次空提交，约 0.78 和 0.73 秒。恢复后继续大屏。608 轮有 7,732 次大屏、56 次空提交，未遇到同样长的连续空提交。无法从软件模拟器判断实体头显是否闪黑。

603 的 135.12 秒原画仍有上下黑边，138.087 秒开始双目，140.45 秒原画已出现任务提示和字幕。其后未回到大屏，总计 8,677 次投影。首个实际眼图能看到人物、箱子和城墙，但夜色接近白天，未见任务标记、小地图和字幕。需要这些信息时按 **F9**，再按恢复自动切换。

第 19 节到第 20 节。605 轮从冰岸结尾开始，原画从快艇和对白切到拘留室、警报红灯和走廊。约 111 秒交接附近有三次空提交。242.254 秒开始连续 6,325 次双目投影。首个实收图可辨认走廊和人物，顶面很暗，地面偏白。实收左右眼全黑像素比例为 4.35% 和 4.56%。另一对稳定期原生眼图同为序号 15320，左眼 49.36%、右眼 49.20% 的像素全黑。245.93 至 246.70 秒间采到的原画显示章节标题，和首个实收投影相差数秒，不能据此确认同一时刻眼图内有无标题。警报灯颜色交替，未把不同阶段的色差算作偏色。

本轮没有操作角色。约 312.55 秒结束投影，空提交一次，随后连续 10,280 次大屏。315.36 秒和 321.45 秒原画分别是任务失败和重试选项。此次大屏像素读回属于冰岸。末尾在菜单，无法取得计划中的第二对原生双眼，未通过双眼持续至观察结束的原定检查。

第 2 节办公室。606 轮通过游戏内导航移动 0.890 米，移动中两眼的原生渲染序号均为 10073。25.153 秒开始连续 6,790 次投影。30 秒诊断窗口完整，未丢计时记录，收到 1,434 对来自不同渲染帧的双眼画面，平均每秒 47.80 对，最长接收间隔约 201 毫秒。定时截图也会给游戏增加负担。此结果未达到原生 120 FPS。未验证实体手柄。

第 3 节乘车。607 轮先在约 52.98 秒短暂回到大屏 16 次。110.076 秒再次回到大屏，连续 158 次。实际读回是拱门下的车内镜头。111.831 秒恢复后的首个实收投影中，左眼 59.78%、右眼 60.29% 的像素为纯黑，车体和乘员只剩轮廓。120.47 秒的定时原画才看到下车，128.41 秒出现标题。此前对大屏切换位置的推测已据此修正。眼图取自下车前，不能证明标题在双目中可见。

第 20 节重试菜单。609 轮从同一冰岸结尾进入，再次自然转到拘留室和走廊。242.397 秒起连续 6,295 次双目投影，首个实收画面为红灯亮起的走廊。312.352 秒空提交一次，312.364 秒转回大屏。原画中先出现任务失败，随后出现重试选项。328.064 秒的实际大屏图层与简体中文原画匹配，可见「从检查点重新开始」「更改难度」「返回菜单」等文字。菜单持续到本轮最后一张原画。本轮没有选择菜单项，未验证重新载入。

[各版补测数据](cinematic-followups.csv)包含 .14 至 .19 的 29 轮和 796 张定时原画的计数。只发布数值。每行以开始的章节归类，后续自然跨章另在正文中说明。中途被保护程序终止的 598 轮已排除。

- `observation_s` 从测试开始计时。首次投影和最后一段连续投影的开始时刻从运行时首次提交算起，单位为秒。`last_projection_count` 是最后一段的提交数。任何中断都会分段，数值不等于新渲染帧数。
- `gaps` 为记录丢失的时间窗口数。588 轮缺失约 1 秒。空提交指该次没有提供图层，无法由此确定实体头显如何显示。
- `quad_verified` 和 `eyes_verified` 表示核对过的实际大屏和左右眼读回。0 表示没有核实到相应读回。取样不覆盖整段视频。一行里的原画、运行时读回和原生眼图可能来自不同瞬间。
- `first_native_epoch` 和 `last_native_epoch` 只列两眼均有相同原生渲染序号的样本。`first_rgb_zero` 两列为第一对原生眼图的全黑像素百分比。`submitted_black` 两列为模拟运行时实际读回的左右眼全黑像素百分比。空白表示这项没有核验。`unique_pairs_30s` 为独立计时 30 秒内不同来源的双目画面对数。

## 第 5 节训练开场

从马耳他训练检查点直接进入，原画从带有「七月」标题的室内镜头切到屋顶，随后转入夜间对白。.16 的两轮记录都有一段意外投影。592 在 28.63 秒开始，连续 192 次，未抓到该段眼图。593 在 27.71 秒开始，连续 187 次。读回的首个投影显示了器材边的室内侧视图，之后的原画大屏为屋顶演出。这两个窗口都没有覆盖整场训练。

内部测试版 .17 在 595 轮仍有 116 次提前投影，持续约 1.31 秒。该轮读回的左右眼是屋顶远景，随后大屏才回到人物近景。因此 .17 没有作为分享版发布。

内部测试版 .17 在 596 轮从室内切到屋顶，约 135.09 秒出现任务提示，136.51 秒开始连续投影 8,724 次。夜间原画中的人物和箱子在双眼里可以看见，但亮度接近白天，提示和字幕缺失。597 在冰岸结尾检查 75 秒，未记录到提前投影。

内部测试版 .18 的 598 轮因前台窗口变化而被保护程序中止，已核对恢复，不计入完成测试。重跑的 599 轮出现 70 次连续空提交，30.287 秒起有 183 次提前投影，双眼读到的是屋顶旗帜和场地，大屏里是人物近景。32.353 秒恢复大屏。138.798 秒起才进入后续的 8,520 次连续投影。计数包含同一画面的重复提交。600 轮从同一入口观察 100 秒，看到七月片名、训练及夜间对白，7,734 次大屏、55 次空提交、0 次双目。两次结果不同，因此 .18 没有放入分享目录。

.19 针对该入口把采样超时判断放到本帧读回之后，允许短时采样中断。只在这个检查点延长初始等待。[时限与适用条件](letterbox.md)

## 其他 .16 检查点

- 590 从第 20 节工作间载入。看到任务提示和人物，没有自动进入长过场。约 14.86 秒起连续投影。初次原生双眼全黑像素分别占 33.20% 和 33.11%。读回计数恰好在时间窗口切换时归零，前后两个窗口连续，读取发生在前一窗口末次投影后 0.219 毫秒、下一次提交之前。
- 591 从第 3 节基础训练检查点载入。看见海岸、人物与教练，约 20.95 秒开始双目，未观察到完整蒙太奇。原生双眼黑色像素占 25.71% 和 26.00%，墙面、地面与远处建筑出现大片黑块。
- 594 在第 2 节办公室移动 0.890 米。移动中双眼渲染序号同为 9912。30 秒诊断窗口共收到 1,426 对不同来源的双眼画面，约 47.53 对/秒。最长接收间隔约 201 毫秒。没有触发超过 300 毫秒的恢复分支。

## 第 16 节结尾到第 17 节

用 .15 从原作第 16 节的结尾单独进入。首轮（583）观察了约 165 秒，结束时仍在播放对白。第二轮（586）延长到 440 秒，看到对白结束、淡黑、第 17 节新闻和行动室简报，再回到跟随视角。各次试验以模拟运行时第一条提交为计时起点。

- 三个淡黑原画的采集窗口（约 220、226、232 秒）均只有大屏提交。约 228.02 和 228.63 秒各有一次空提交。
- 约 342.74 秒进入双目，此后连续记录 7,850 次投影。其中包含重复提交，不能据此推算新渲染的帧率。
- 读回的左右眼可辨认人物、环形墙面与办公区，画面比原画亮，未见原画上的任务标记。没有完成后续跟随任务。

## 冰岸结尾与拘留室

第 19 节的结尾和冰岸开场是两个不同的检查点。用 .15 单独载入结尾，观察到两次提前切换。

| 运行 | 首次投影 | 提前投影次数 | 实际读回与后续画面 |
| --- | ---: | ---: | --- |
| 584 | 15.688 秒 | 69 | 快艇原画的采集窗口跨两种图层，未取得这段双眼的读回。稍后大屏读到快艇。冰岸对白结束后自然转到第 20 节拘留室，交接附近有 3 次空提交。 |
| 585 | 14.765 秒 | 54 | 启动时就请求读回首个投影。双眼里是空旷的冰面、水和天空，随后实收大屏显示靠岸的快艇与人物。 |

.16 在同一检查点做了三轮复测。每次从启动时就请求读回第一个投影，也核对了大屏内容。记录内没有提前投影。

| 运行 | 观察目标 | 大屏提交 | 空提交 | 观察结果 |
| --- | --- | ---: | ---: | --- |
| 587 | 75 秒 | 5,558 | 55 | 快艇和对白在大屏，记录连续 |
| 588 | 165 秒 | 13,532 | 58 | 进入拘留室。第 72.45 秒起缺约 1 秒记录，缺失时段的图层未知 |
| 589 | 165 秒 | 13,532 | 57 | 自然进入拘留室，记录连续。启动约第 1 秒处连续空提交 50 次。跨章附近另有 3 次空提交 |

第 20 节另有一次 .14 的独立载入（582）。监控室里有任务提示，警报灯亮度随时间变化，房间内没有自动播放长过场。约 15.90 秒进入双目。两眼能看到人物和房间，但地面偏白，任务提示缺失。原画和眼图没有同步到同一灯光相位。

## .14 关卡中段

**补测**　第 2 节办公室再次试走 0.890 米（580）。首个双目提交后连续记录到 6,712 次投影。30 秒诊断窗口内收到 1,445 对不同来源的双眼图，约 48.17 对/秒。相邻两次接收最长相隔约 200 毫秒。此窗口包含图像采集，不能用作无采集的性能基准。上次的闪回未复现。

第 13 节另从公寓门口载入（581）。原作空走廊和进门演出显示在大屏。首个投影约在 34.13 秒，之后记录到 6,436 次连续投影。大屏和两眼都已读回。双眼里能看到鞋架、墙上挂物和地板，走廊比原画明显偏亮。没有从夜路连续开到公寓。

这些场景从原版的永久检查点单独载入。测试使用 [dev.openxr.14 打包版本](https://github.com/gjc9620/007-first-light-vr/tree/e07db23a15d13b181f8e3db12a756cd4404bb250)，夜景补偿关闭。每次先读回实际提交的投影层，另取前后两对原始双眼。试走时单独请求游戏的原生导航动作向前移动一米。只有在该动作生效、坐标确实变化、读回请求位于移动时间内且两只眼的原始渲染序号一致时，才记录行走中的序号。

| 节与位置 | 运行 | 实际位移 | 行走中双眼序号 | 画面核查 |
| --- | --- | --- | --- | --- |
| 1 山脚 | 571 静止，574 试走 | 0.890 米 | 5425 | 能看到人物和岩壁。原画较暗，双目天空和地面过亮，岩缝有黑块，任务提示缺失。未验证从水下连续到达这里。 |
| 2 庞森比的办公室 | 576 | 0.890 米 | 10038 | 门、书桌、人物与地毯清晰，浅色衣物和地毯偏亮。约 68 秒时连续 44 次空提交，随后是 2 次双目、1 次空提交、14 次大屏，再恢复双目。原因未确认。 |
| 8 城堡入口 | 572 静止，575 试走 | 0.843 米 | 8098 | 原画可见外套和车身，两眼中仅能辨出轮廓。移动前两眼原始 RGB 全零比例为 46.68% 和 46.71%，末次仍有 46.01% 和 46.03%。未验证从林道连续驾驶至入口。 |
| 11 市场 | 579 | 0.890 米 | 7581 | 摊位和建筑可见。近处地面发黑，左上角任务提示缺失。早期原始全零比例为 31.08% 和 31.33%，末次为 19.46% 和 19.67%。早期与末次的视角和物体位置有变化。 |

以上 6 次运行都正常退出并核对了设置和存档恢复。另一次市场测试（578）因采集器仍在查找停车点标识而未取得眼图，已剔除。试走只能证明这一次导航动作与眼图生成可以同时发生。测试没有操作系统级虚拟手柄。定时原画、软件运行时收到的投影和移动中的原始双眼是分开取样的。实机手柄、镜头操控与整关通关仍待验证。

## 章节入口记录

测试使用 Windows x64 Retail 1.4.0.0，本机实际运行游戏。OpenXR 软件运行时按 90 Hz 运行，每眼推荐 3840 × 3552，原画 1920 × 1080。使用 DLAA、高路径追踪，关闭帧生成。游戏在隔离桌面运行，使用单独存档。这里没有实体头显的显示、延迟或舒适度结论。

**覆盖范围**　[dev.openxr.11](https://github.com/gjc9620/007-first-light-vr/tree/77fe6398fcbffc8832b00cbe1c39dfa33eae8178) 从 21 个章节入口或检查点启动，24 次运行有完整的退出与还原记录。另有 3 次中止，分别因桌面输入、采集时文件占用和载入异常退出，均已还原。整关通关计数为 0。自行选择的剧情、可跳过的其他过场、关卡中后段和各类结局仍有遗漏。

**.13 复测**　26 次运行覆盖 21 个启动入口，合计观察约 86 分钟。另有两次因主桌面前台窗口变化由守卫中止，存档和设置都已恢复。未验证整关通关。第 1 节水下 W 与第 14 节配装选择未能通过隔离输入推进。

**读表方法**　第三列为 .11 的初次观察，末列列出 [dev.openxr.13](https://github.com/gjc9620/007-first-light-vr/tree/279836badcddbf1eb033fd0d1c0c8bec443dc5d0) 在同一启动入口的复测。两个版本都覆盖 21 个章节入口。时间相对首次 OpenXR 提交，包含加载时间。每次启动的加载时长不同。大屏保留原画和字幕，切入双目后可能缺少文字、图标、灯光和反射。按 **F9** 可暂时保留原画。

| 节 | 观察到的内容 | .11 结果与问题 | .13 复测 |
| --- | --- | --- | --- |
| 01 | 圆形取景、机舱、水下 | 淡黑时双目提前显示天空 | 两次各约 246 秒，启动有空提交，均未投影。大屏可见水下 W，定向按键未推进 |
| 02 | 大厅接待台和闸机 | 约 47 秒切双目，顶部偏黑，未经过闸机 | 约 48 秒切双目，能辨认人物、接待台和闸机，天花板偏黑，目标文字缺失 |
| 03 | 沿岸乘车、停车和拱门 | 末次原生眼图约 55% 纯黑，车身与乘员细节丢失 | 乘车后已下车，看到章节标题。途中两次短暂回到大屏。末次原生眼图约 61% 纯黑 |
| 04 | 办公室对白、进电梯、9 楼至 B4 开门 | 约 71 秒切双目，最初人物偏亮，倒影缺失 | 从书房跟到 B4 开门。约 72 秒切双目，人物偏亮，倒影和字幕未见 |
| 05 | 公寓门口对白和走廊 | 眼图左侧有大块暗区 | 第二轮读回大屏成功，约 55 秒切双目。仍有连续 37 次空提交，眼图纯黑占 46.36% 和 45.73% |
| 06 | 卡座对白和舞池 | 能切双目，色彩和雾效与桌面差异明显 | 补测读回卡座大屏，约 63 秒切双目。章节标题横跨切换，雾效弱，地面偏红 |
| 07 | 办公室简报 | 大屏有中文字幕，约 111 秒切双目 | 约 112 秒切双目。可见角色和室内细节，任务说明及左下图标缺失 |
| 08 | 档案、林路俯拍和车辆 | 路面和车身严重缺失，双目图层约 67% 纯黑 | 简报保持大屏，约 86 秒转双目。眼图纯黑约 73.5%，路面和车身严重缺失，建议 F9 |
| 09 | 葬礼自然转入办公室 | 过渡时出现 297 次投影，约 302 秒处另有 1 秒记录缺口 | 约 285 秒进入双目，过渡区未投影，仍有两次空提交。记录连续，目标标记缺失 |
| 10 | 门口演出与办公室 | 208 次提前投影期间有一张原画仍带黑边 | 首次投影约 133 秒，提前投影未复现 |
| 11 | 任务简报、沙漠俯拍和车后画面 | 约 136 秒切双目，车尾偏暗，未验证操车 | 任务卡、沙漠俯拍保持大屏，约 136 秒切双目。车尾和备用轮胎过暗，字幕未见 |
| 12 | 办公室对白转夜路 | 从办公室进入夜路前有一段共 476 次的投影 | 首次投影约 77 秒，夜景偏亮，过渡时有 2 次空提交 |
| 13 | 直接进入夜路 | 车旁对白转车后双目，夜景过亮 | 成功读回大屏，夜景仍偏亮 |
| 14 | 配装菜单 | 保持大屏，高亮可移动，计数停在 1/3，未从此处进入电梯 | 大屏读回通过，选项和按钮高亮有响应。短按与长按后仍是 1/3，未继续到电梯 |
| 15 | 大厅 | 进入双目，蓝色灯光明显，未取到独立长过场 | 约 14 秒进入大厅双目，左侧蓝光和顶棚暗区复现。未观察到长过场，缺少有效大屏读回 |
| 16 | 档案对白、水面转场和快艇 | 一次加载异常退出。重启后简报结束前有一段共 747 次的投影 | 约 102 秒才切双目。本次正常退出，岩壁偏黑，未验证靠岸 |
| 17 | 新闻画面、简报和跟随目标 | 约 128 秒切双目，任务标记缺失 | 补测成功读回带中文字幕的简报。约 130 秒转双目，行动室偏亮，跟随标记缺失 |
| 18 | 游艇三轮回答和两段间隙 | 一次试验的五段共 11,108 次大屏提交。另一次自然衔接冰岸 | 首次交接后有一秒日志缺口。重跑记录连续，三轮选项与两段间隙均为大屏，跨关附近仍有 3 次空提交。冰岸约 380 秒恢复双目 |
| 19 | 冰岸演出和跟随目标 | 单独启动约 82 秒切双目。从游艇进入约 380 秒切双目，字幕缺失 | 标题仍在大屏，约 82 秒恢复双目，岸线偏暗。字幕、标记和提示缺失 |
| 20 | 拘留室对白、红灯和走廊 | 约 143 秒切双目，章节标题未见，灯光需要同步核对 | 约 143 秒切双目。读回眼图强烈偏红，须在警报灯同一阶段核对 |
| 21 | 墓园、片尾标志和滚动制作名单 | 441 秒内没有投影，采样结束时名单仍在滚动 | 观察约 527 秒，墓园至滚动名单无投影。约 168 秒有一次空提交，名单滚完及返回菜单待验 |

## 证据与限制

[逐次测试 CSV](cinematic-tests.csv) 只列出完成恢复及校验的运行。同一入口可能有多次记录。`build` 为 OpenXR 开发版末尾的版本号，`entry` 为启动章节，`trial` 为本地试验编号。`observation_s` 包含运行时首次提交前的等待时间，`first_projection_s` 从首次提交开始计时，留空表示记录中未出现双目投影。`gaps` 表示计时缺口数，计数不含缺失段。`primary_other` 为不能完整归入大屏或双目的定时原画。`quad_verified` 和 `eyes_verified` 为 1 表示实际读回通过，0 表示未能取得有效图层。`rgb_zero` 两列是单次读回的纯黑百分比，空白表示没有样本。

- .11 记录了 375,007 次提交，包括 285,155 次大屏、88,449 次双目和 1,403 次空提交。空提交主要在启动期，游艇转冰岸附近也有 3 次。重复提交会计数，不能据此推算原生帧率。
- .11 的 754 张定时原画中，574 张的完整截取区间处于大屏，169 张处于双目，另有 11 张跨阶段或无法归段。原画和运行时画面分别取自桌面交换链与 OpenXR 应用图层。截图仅用于本地复查，不随代码或压缩包发布。
- .11 的 19 次大屏读回通过图像及所在整秒的图层检查。另有 4 次过暗或同一秒内存在其他提交类型。19 次双目读回的每对左右图像都有 RGB 差异。
- .11 独立检查的原生眼图具有相同渲染序号和不同的左右眼资源。原生取样请求与图层提交时刻相差约 −7 至 +49 毫秒。图层读回没有携带原生序号。读回次数也不等于章节数量，例如从游艇启动的双目读回发生在冰岸。
- .13 共记录 429,636 次提交，其中大屏 331,125 次、双目 96,982 次、空提交 1,529 次，记录内无无效提交。第一次游艇长测有约 1 秒缺口，重测记录连续。统计保留了两轮，缺失部分没有补算。
- .13 共 864 张定时原画，其中 666 张处于大屏，185 张处于双目，13 张无法可靠归段。22 次有效大屏读回覆盖 20 个启动入口，第 15 节只见启动黑场后进入双目。22 对有效双目读回覆盖 18 个启动入口，未在第 1、14、21 节读到双目。第 18 节启动的眼图均取自转场后的第 19 节。原生眼图取样请求与实际提交相差约 −8 至 +59 毫秒。
- .13 每个问题场景的复测仅能说明这次运行的情况，不能证明崩溃已消除或所有过场都能正确切换。
- .13 第 21 节记录了 46,033 次大屏、57 次空提交和 0 次双目，其中 56 次空提交在启动阶段。83 张定时原画都在大屏阶段。实际大屏图层的读回在约 76.67 秒，画面是墓园。片尾滚动依据是定时原画中的名单位置变化，以及这些时段的大屏提交记录。最后一张定时原画约在第 510.48 秒，仍是音乐授权名单。

## 第 18 节连续转场

下表按游戏选项出现和收起时刻划分区间，记录各区间内的大屏提交数。三轮选项和两段间隙都没有空提交或双目投影。跨关时的三次空提交发生在这些区间之后。两轮均从游艇自然播放至冰岸，无中途重启。计数不代表手动选择了某个分支。

| .13 试验 | 第一轮 | 间隙 | 第二轮 | 间隙 | 第三轮 | 合计 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 553 | 1,368 | 1,825 | 1,368 | 5,149 | 1,375 | 11,085 |
| 558 | 1,371 | 1,814 | 1,378 | 5,144 | 1,370 | 11,077 |

试验 553 的缺口在 357.342 至 358.343 秒。试验 558 的选项在约 66.05、101.44、173.91 秒出现，分别在 81.28、116.75、189.13 秒收起。约第 310.25 秒切换场景，380.25 秒开始连续提交 4,365 次双目投影。

## English

The .19 Malta screen readbacks show the indoor July title in 603 and 604 and the rooftop title in 608. No early stereo camera appeared in those windows. Runs 603 and 604 still had empty submissions lasting roughly 0.7–0.8 seconds. Only 603 ran through the transition to gameplay. Stereo began at 138.087 seconds. The night scene appeared much too bright and lacked subtitles and objective markers.

Run 605 followed Chapter 19 into Chapter 20 in one process. Stereo resumed at 242.254 seconds and continued for 6,325 submissions. About 49% of each sampled native eye was black. With no input, the game eventually showed mission failure and a retry menu. A single empty submission separated stereo from the screen at 312.55 seconds. The last native pair could not be collected because the session ended in the menu. This run captured the actual screen image at the ice shore.

The Chapter 2 office check used an in-game navigation action to move 0.890 m. Both native eyes shared render serial 10073 during movement. A complete 30-second diagnostic window received 1,434 distinct pairs (47.80 per second) at 3840 × 3552 per eye. Periodic screenshots added load. This falls short of 120 native FPS.

In Chapter 3, run 607 captured the short screen transition **inside the moving vehicle** at the arch. The first actual projection after the screen had 59.78% black pixels on the left and 60.29% on the right. The exit from the vehicle and the title were seen later on the original display.

Run 609 repeated the same transition and reserved the actual screen readback for the retry menu. After 6,295 stereo submissions, the screen returned at 312.364 seconds. The readback at 328.064 seconds matched the Simplified Chinese retry options. It stayed on the screen through the final primary sample. Selecting an option and reloading the checkpoint were not tested.

The [follow-up data](cinematic-followups.csv) cover 29 sessions across .14 through .19. All times except observation duration use the first OpenXR submission as zero. Counts include repetitions. Only the 30-second unique pair column measures distinct rendered frames. Zero in a readback column means that no verified image of that layer was available. Blank fields indicate missing measurements. The submitted black percentages measure the actual projection readback. Native eye samples can come from other moments. The camera, the original display and the submitted views were sampled separately. No complete mission or physical headset has been validated.

The .15 tests observed transitions from the Chapter 16 finale to the Chapter 17 briefing and from the ice shore to the holding cell. The ice transition exposed scenery early in two .15 runs. Two complete .16 recordings of the same opening showed no premature projections. A third recording had a one-second gap. Some frames still carried no layer. The .16 Malta training intro briefly showed a side view of the room during the film. An internal .17 trial still exposed a distant view for 1.31 seconds. An internal .18 run still submitted 183 early projections showing the rooftop flag. The screen returned at 32.353 seconds, followed by continuous stereo from 138.798 seconds. Version .19 processes the current readback before testing the timeout and allows a short interruption at this checkpoint.

**dev.openxr.14 checkpoint checks.** Four short navigation actions moved the player by 0.843–0.890 metres. Each captured two independent native views with the same render serial during the action. The locations were the mountain base in Chapter 1, the office in Chapter 2, the castle entrance in Chapter 8 and the market in Chapter 11. The office showed a brief return to the theatre after a burst of empty submissions. The mountain was too bright, and the castle and market both lacked shadow detail. These checks started from separate checkpoints. Physical controls and full mission playthroughs remain unverified.

The .11 survey covered all 21 starting checkpoints over 24 recorded game sessions. These were entry and transition tests with a simulated OpenXR headset. No mission was verified end to end. The .13 retest also covered all 21 entries. The [numeric log](cinematic-tests.csv) lists each retained trial. Blank fields indicate missing samples. A zero in either verified column means no usable layer readback, including cases where the scene never used that layer. Stereo may lose subtitles, objectives, reflections or large areas of shading. Use **F9** for the original picture. Chapter 16 had a loading crash during an instrumented test. A later successful launch does not establish the cause or rule out recurrence.

We observed all three response windows in the yacht scene, a natural transition from the yacht to the ice shore and rolling credits after the cemetery. The credits were still running at the end of the observation. Vehicle control, all dialogue branches, a full campaign, a physical headset and native 120 FPS remain unverified.
