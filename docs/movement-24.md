# OpenXR 水下大屏、模拟手柄与移动画面

[安装和快捷键](../README.md) · [第 10 章与帧率](night-23.md) · [以前的手柄检查](input-21.md) · [English](#english)

**在第 5 章公寓走廊，移动时仍会看到大片黑墙。** 如果看不到提示或路面，可按 **F9** 在大屏查看游戏原画，再按一次恢复自动切换。大屏回正可双击 **L3** 或按 **F8**。

## .26 水下大屏

第 1 章开场水下近景中的按键提示只在原画可见。识别该镜头时，OpenXR 会尝试让大屏保持到下一段宽银幕过场。继续用游戏原有按键操作。看不到提示时，按 **F9** 保持大屏，恢复游戏后再按一次。此功能沿用 `letterbox_theatre`，发生在游戏进程内，无须安装虚拟手柄。

- 范围限定为当前检查点 `Clover_Intro` 和 `Clover_Water_Corridor`。每次利用已有的 64 × 36 原画采样，比较上沿、暗水背景和人物亮部。不会识别按键文字，也不会替玩家操作。
- 至少三份不同的连续样本符合近景特征且跨度达到 240 毫秒后启用。允许短暂看不到图标。最后一次命中后，最多保持 16 秒，让气泡、黑场和火光过渡到宽银幕。宽银幕检测可以独立延续大屏。停止收到原画 950 毫秒、替换画面源、已知离开这两个检查点或失去有效检查点信号会取消水下保护。再次符合条件时仍可恢复。
- 离线复核使用 226 份网格，去重后有 204 份。59 张水下近景、2 个早期提示参照均命中。75 张开场对照、56 张山脚对照、7 张后续镜头参考均未命中。另有 27 张入水过渡图中 10 张命中，说明大屏可能提前出现。该判断对亮度变化敏感。截图不能证明所有帧均判断正确，也不能代表实体头显显示。

### .26 第 1 章实测结果

第 796 轮使用[第 1 章大屏版源码](https://github.com/gjc9620/007-first-light-vr/tree/91c484e54d2a2f3c0cdf674753d2ab1727fd6af7)构建的 Windows x64 ZIP，SHA-256 为 `d9e5d2bcd998fec23774bd8cc0f19267f9acaae02bac2662364d9bed912eb601`。本机 Windows Retail 1.4.0.0、模拟 OpenXR 90 Hz、每眼 3840 × 3552、桌面 1920 × 1080。剧情从原版开场独立启动，持续观察 287.96 秒。游戏进程内模拟左摇杆前推并转换为 W，实际手柄和头显待测。

| 版本与轮次 | 三次前推期间的提交 | 各次按下读取 | 首次双目 |
| --- | --- | --- | ---: |
| .25 第 792 轮 | 大屏、从大屏切到双目、双目 | 48 / 51 / 51 | 217.176 秒 |
| .26 第 796 轮 | 大屏、大屏、大屏 | 60 / 59 / 60 | 278.786 秒 |

每次前推 2.20 秒。第 796 轮在 193.330 秒实际读回的大屏上能看到 W。后两次的 W 由原画确认，大屏状态由运行时提交记录确认。三次前推、气泡、黑场与出水过场期间没有切到双目。入水前保护曾提前触发并解除一次，同期本来就在大屏，不影响这轮的显示模式。两轮剧情进度与输入时刻有差异，不能把首次双目时间差当作性能指标。

**出水后仍有画面差异。** 在 282.075 秒实收的两眼都能看到人物、礁石和水面，但天空过亮，原画里的“使用 [W] 移动”和左上角任务提示缺失。独立取样的两眼原生渲染序号同为 11104，运行时提交图与这次原生取样之间没有共同帧号。尚未确认继续向岸边移动。

第 802 轮重测时，游戏分别读取三次水下前推 60、56 和 59 次，期间均提交大屏。首次双目为 279.332 秒。原画可见出水后的移动教程。测试器未能在这一段确认场景，未发送水面前推，也没有读回该轮的实际投影双眼。

第 825 轮的首个大屏读回能辨认白色 W 图标。测试器的背景匹配得分为 0.73549，略低于该轮的 0.74 门限，因此没有发出操作。该轮停在水下，未计为通过。这个分数只用于测试工具，不会影响玩家使用手柄。

### .26 第 7 章办公室

第 805 轮在 18.142 秒收到带中文字幕的会议大屏，112.720 秒开始投影。游戏收到前推、交互和右移，分别读取 36、4 和 6 次，三段输入全程都在双目模式。角色向前移动 4.1509 个游戏坐标单位。门前出现开门提示，交互后可见另一扇门与红毯。随后角色向右移动 0.6406 个单位。第二张侧移后的原画里手臂挡住了部分地毯，未通过最后一次位置核对。没有再次前推，未确认穿过门槛。

首次前推期间，141.730 秒实收的左右眼都可见人物、木门、地毯和窗户。房间和地毯偏亮，原画左上角的任务文字和左下角图标缺失。另取的原生左右眼来自同一渲染序号 6241。开门和侧移只有原画与提交类型可供检查。

第 851 轮先在 24.486 秒看到带中文字幕的会议大屏，115.308 秒开始双目。四个动作全部保持双目提交。

| 动作 | 按住时间 | 游戏读取按下状态 | 起止位置距离（游戏单位） |
| --- | ---: | ---: | ---: |
| 前推至木门 | 2.20 秒 | 33 | 4.0964 |
| 确认开门 | 0.22 秒 | 3 | 0 |
| 向右调整 | 0.36 秒 | 5 | 0.5765 |
| 再次前推 | 2.20 秒 | 31 | 3.8286 |

**这次穿过了第一道门。** 对面的木门从开门时就可见。判断依据还包括约 165.782 秒前推中的近门框、约 167.765 和 168.762 秒落点的两张原画，以及游戏内位置变化。近门框离开视野，左侧出现走廊壁灯，角色停在对面木门前。沿前进方向的位置比第 795 轮卡住时多出 2.5753 个游戏单位。没有尝试打开第二道门。

140.841 秒实际收到的双眼只对应第一次前推。人物、地毯、木门清楚，地面比原画亮，任务和状态图标缺失，另取的同帧眼对渲染序号为 6003。未采到跨越门槛瞬间的双眼像素。

### .26 第 8 章林道未通过

第 799 轮使用同一安装包。原画能看到简报讲解、档案与林道航拍，实际大屏读回是地图和编号。首次双目在 87.265 秒。约 93.420 和 96.909 秒有两次短暂大屏，各 14 次提交。约 95.954 秒处连续 77 次空提交，约 0.86 秒。未确定是否与本轮取样有关。

车辆在前推前已移动，模拟前推 2.20 秒，收到 24 次按下读取，起终点距离 4.3845 个单位。操作观察窗只记录到投影。记录在 109.898 秒附近的两张原始眼图没有通过内容完整性检查。左眼 RGB 全零 10,347,151 像素，占 75.86%，右眼 10,354,891 像素，占 75.92%。能看到部分树木和天空，车辆和路面几乎不可见。另取一对原生眼图的渲染序号同为 5818。这对采样无法证实提交画面可用。**进入林道前建议按 F9 保持原画大屏。**

### .26 第 9 章教堂到办公室

第 801 轮从教堂入口自然播放 440.93 秒，逐张查阅 61 幅游戏原画，并独立核对 OpenXR 模拟运行时收到的一张大屏与一对投影眼图。没有输入操作。55.509 秒的大屏中，两位身穿黑衣的男性在礼堂侧墙旁。对话原画有中文字幕，下一个场景能看到办公室的红色软包门、书架与围坐在桌前的人物。

在约 169.408 和 169.553 秒处各出现一次空提交。284.998 秒首次转为双目，之后至观察窗末尾保持双目。288.631 秒实收的左右眼均可见人物背影、木门和红地毯，未见原画的青色目标。独立取样的左右原生渲染序号同为 13830。此轮只覆盖开场两段演出与恢复控制后的静止状态。

第 826 轮从同一入口启动，查阅 46 张定时原画。第 55.508 秒的大屏能看到礼堂内的两个人。切入办公室期间，169.553 秒有一次空提交，171.353 秒有连续六次空提交，后者约 67 毫秒。287.053 秒开始双目。原画出现“前往 Q 实验室”和距离标记，模拟前推 2.2 秒，游戏读取按下状态 38 次，位置变化 3.7689 个游戏坐标单位。操作后原画出现开门提示。305.742 秒的左右眼能看到角色、地毯和木门，缺少目标标记，衣物和地毯比原画亮。另取的同帧眼对渲染序号为 6700。本轮未按开门键。

### .26 双击 L3 的时间边界

**在同一个手柄上快速按两下，中间松开。建议两次按下相隔约 0.2 到 0.4 秒。** 游戏窗口与 OpenXR 会话均需有焦点。450 毫秒指模组在轮询时记录的两次按下之间的间隔。接近边界时，轮询时机和计时精度都能改变结果。

离线测试使用第 796、826、828 轮的 16 段真实提交顺序与时间间隔，涵盖水下大屏、转入双目、教堂到办公室、配装菜单等。用 .26 的回正和提交代码，在四个模拟 XInput 槽位、12 个起始偏移和四种计时组合上分别测试。每种按法共有 3,072 次组合。输入、时钟、焦点、追踪和 OpenXR 接口由模拟器提供。

| 模拟两次按下的间隔 | 140 毫秒 | 231 毫秒 | 400 毫秒 | 440 毫秒 | 450 毫秒 | 451 毫秒 | 475 毫秒 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 触发一次回正的组合数 | 3,072 | 3,072 | 3,072 | 2,652 | 1,360 | 1,196 | 0 |

长按、两只手柄各按一次、中途失焦、游戏在后台或 OpenXR 仅可见但无焦点的组合共 15,360 次，均未回正。回正只改变大屏放置位置，双目相机偏移保持不变。上述组合用于复核边界，不能估算玩家实际成功率。实体手柄、游戏自身响应和头显延迟仍待实测。

### .26 第 14 章配装菜单

从配装总览进入槽位页时，模拟确认键映射为 F。第 823 轮只取得载入标志或尚未稳定的画面，未发出操作。第 828 轮在第三组总览画面通过检查后，发出一次 220 毫秒的确认，游戏读取按下状态 3 次。按键期间持续提交大屏。操作后的两张原画和模拟 OpenXR 实际收到的大屏都显示 `1/3` 槽位页。测试在这里停止，没有挑选或更换装备。

### .26 第 14 章行政楼层行走

第 852 轮因摄像机位置与参考图不同而未操作。第 855 轮在同一原版检查点用两种已确认的固定构图复核。通过后，测试器模拟了一次 2.20 秒前推。游戏读取按下状态 40 次，起止位置相距 5.5933 个游戏单位，角色走过标牌，停在发光墙体前。按住期间仅有双目提交。

实收左右眼在 42.420 秒取得，距开始前推约 884 毫秒。能看到人物、楼层标牌和电梯，但地面反光缺失，右侧地面过亮，天花板与通道偏黑。左眼和右眼的纯黑像素分别占 26.50% 和 26.02%，包含正常的黑色。原画左下角和底部的提示缺失。另取的原生眼对同属渲染序号 6032。该轮未读回大屏像素，与前述配装和下述静止计时分开启动。

## .26 走廊计时

第 14 章行政楼层走廊静止机位，两次独立启动同一 .26 安装包。RTX 5090 D，主画面 1920 × 1080，每眼 3840 × 3552，原生 DLAA、高路径追踪，DLSS 和 FSR 帧生成关闭。每轮记录连续 30 秒。120 Hz 是单独的实验时钟，不能代表实体头显刷新率。

| 指标 | 第 803 轮，90 Hz 模拟 | 第 804 轮，120 Hz 实验 |
| --- | ---: | ---: |
| 新的同帧眼对 | 1,152 | 1,134 |
| 每秒新眼对 | **38.40** | **37.80** |
| 每秒游戏 Present | 38.43 | 37.80 |
| 每秒运行时投影，含重复画面 | 90.00 | 120.00 |
| 新眼对间隔 P95 | 33.68 ms | 33.54 ms |
| 双眼格式转换 GPU 时间中位数 | 0.116 ms | 0.116 ms |

两轮所有相邻新眼对的时间间隔都超过了目标帧预算 8.33 ms。只消除格式转换也不足以达到 120 FPS。计时不能把其余耗时全部归给某个渲染步骤。此处仅覆盖走廊，配装菜单另测。

## .25 游戏实测

沿用下文的 Windows Retail 游戏、软件运行时和隔离方式，临时加载 [.25 场景插件](https://github.com/gjc9620/007-first-light-vr/tree/ff03031104e5ba64283585e0b7f4fa8e85d211e6)。玩家不需要安装模拟手柄。测试器在独立游戏进程内生成摇杆和按钮状态，再转换为原版游戏可读取的键盘动作。

### 第 1 章水下提示

第 777 轮从直升机镜头进入水下，原画能看到 W。由于剧情自动下坠，控制器脚本没有通过位置检查，本轮没有操作。第 783 轮改为识别同一段连续下坠，核对水下构图、原画提示和实际大屏后再前推。

第 783 轮约 193.286 秒，运行时收到的原版大屏中可以看到 W。模拟前推持续 2.20 秒，游戏读到 51 次按下状态。动作观察窗的 249 次提交均为大屏。紧接着的一张原画没有 W，之后的截图又出现提示，244.549 秒的原画仍在水下。整段 245.56 秒没有双目投影。剧情里角色的高度读数一直在变化，不能用它证明游泳距离。本轮没有证实角色浮出水面或上岸。

第 788 轮在 194.564 秒收到带 W 提示的大屏。两次前推各 2.20 秒，各读到 56 次按下。第一次操作期间只有大屏，第二次操作期间在 217.009 秒转入双目。220.786 秒实收的两眼能看到远处的人物和发白的岩石，未见 W。约 221.2 秒的原画仍是水下人物近景，可以看到 W。两幅眼图中 RGB 全零的比例为 71.35% 和 74.05%，其中也包括场景自身的暗处。独立取样的两眼渲染序号同为 9053。在这段提示里建议按 **F9** 保留大屏，解决提示后再按一次。246.38 秒的观察结束时仍未确认出水。

第 792 轮依次执行三次 2.20 秒的前推。游戏分别读取 48、51、51 次按下。首次切入双目在 217.176 秒。221.009 秒实收的两眼里缺少原画的 W 提示。第三次前推时全程是双目。原画约 239.67 秒显示人物和气泡，244.26 秒变黑，之后能看到起火的水面，253.97 至 258.81 秒能看到人物浮出水面。从 244.653 至 246.931 秒还出现了 205 次双目提交。随后保持大屏到约 281.976 秒。最后一张原画可见海面、礁石和人物背影，截图略晚于提交记录，无法与最后一对眼图对应。没有验证上岸。

### 双击 L3 回正

另外把第 783、769、772、785 轮各一段的提交时间和图层顺序送入离线测试。用 .25 的 OpenXR 回正与提交代码，在四个 XInput 槽位上分别模拟同一手柄两次按下，中间松开，间隔 231 毫秒。四段共 16 次都只触发一次回正。测试包括水下大屏、片名前后的双目切换、办公室短暂回切和电梯大屏转双目。双目相机位置保持不变，大屏重定位到模拟头部朝向。另有 15 组测试覆盖 450 毫秒边界、断连与失焦等情况。输入、前台状态、姿态、时间和 OpenXR 接口由测试程序提供，未测实体手柄、游戏对 L3 的响应或头显延迟。

### 移动与过场

每轮前推 2.20 秒。取样时间相对游戏收到动作的时刻。位移沿用游戏坐标单位。投影次数包括重复显示，原生眼图在另一时刻按渲染序号独立取样。下表的黑色比例包括正常的纯黑像素。

| 章节和位置 | 轮次 | 按下读取 | 位移 | 投影次数 | 取样时刻 | 左右眼 RGB 不同的像素 | 全黑像素占比，左 / 右 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 2 大堂闸机 | 791 | 38 | 1.1171 | 260 | 0.860 秒 | 12,451,279 | 8.33% / 8.32% |
| 6 夜店 | 794 | 31 | 4.2479 | 261 | 0.852 秒 | 11,934,253 | 13.12% / 13.00% |
| 4 B4 电梯 | 764 | 40 | 2.2500 | 270 | 0.864 秒 | 9,911,194 | 27.62% / 27.68% |
| 7 办公室 | 772 | 41 | 4.0686 | 260 | 0.862 秒 | 13,535,845 | 0.07% / 0.06% |
| 17 行动室 | 771 | 24 | 4.0824 | 258 | 0.895 秒 | 12,856,993 | 3.04% / 3.04% |

- **第 2 章**　大屏可见大门附近的人物，49.787 秒转入双目。前推时两眼均显示保安和闸机，天花板部分发黑，未见左上角目标。未确认通过闸机。另取的原生眼图渲染序号同为 4220。
- **第 6 章**　夜店过场后 71.965 秒转入双目。前推走入人群。两眼里的地面偏红、人物偏蓝，原画的任务提示和左下图标缺失。独立原生眼图渲染序号同为 5640。
- **第 4 章**　办公室对话大屏显示字幕，约 72.23 秒开始双目。前推后主角靠近轿厢墙壁，同行者走出电梯。这轮没有证实主角离开轿厢。双眼中的衣服和地面偏亮，天花板发黑，未看到附近原画里的青色目标提示。另一次原生眼图取样的左右渲染序号同为 5399。
- **第 7 章**　第 770 轮在办公室简报途中因桌面输入退出。截图可见不同机位的会话与字幕，尚未发出移动指令。本轮不计入移动验证。第 772 轮重新开始，18.485 秒的大屏有简报和字幕，约 113.163 秒切入双目。移动时能看到地毯、人物和木门，未见原画里的左上任务目标和左下图标。前推后的原画出现了 F 开门提示。这轮没有按下交互键。独立原生眼图取样序号同为 6534。
- **第 17 章**　第 771 轮在 54.943 秒的大屏能看到发言人和中文字幕。约 140.932 秒转入双目。主角朝楼梯方向走动，衣物和地面偏亮，未看到原画中的任务文字和楼上的青色目标标记。原生眼图取样序号同为 7190。没有验证上楼。
- **第 3 章**　另测了[下车片名出现和结束时的切换](titles-21.md)。该轮没有模拟移动。

第 772 轮约 123.952 秒和 126.051 秒有两次短暂的大屏提交，分别连续 12 次和 16 次，持续约 0.13 秒和 0.18 秒。两次切换附近另有 21 次空提交。原画仍在办公室，附近的状态记录没有新的宽银幕过场，无法确认原因。约 126.230 秒恢复投影。三轮前推动作窗口内均只收到投影。

第 787 轮前推期间，游戏读取了 36 次按下状态，角色移动了 4.3205 个单位。两张原画中木门都显示 F「打开」，但停靠位置略有差异，脚本没有按下 F。

第 790 轮在 17.564 秒实收的大屏能看到办公室简报与中文字幕，113.287 秒切换双目。前推 2.20 秒，游戏读取 34 次按下，位移 3.9571 个单位。开始前推约 847 毫秒时，两眼能看到红地毯和仍然关着的门。停稳后两张原画都显示 F「打开」。脚本模拟一次确认，持续 220 毫秒，游戏读到 3 次按下。操作后的原画能看到门后的红地毯和对面另一扇门，已确认开门。两次动作观察窗内均仅提交双目。运行时眼图采自前推期间，无法据此确认开门时双目中的具体画面。角色还没穿过门。

### 第 14 章配装槽位

第 765 轮在配装总览确认后，连续两张游戏原画及 OpenXR 实收大屏均显示 1/3 槽位页。模拟手柄的 Y 映射为 F，按下 220 毫秒，游戏读取到 3 次按下。操作期间保持大屏，之后原生菜单仍打开。没有验证配装完成或下一处电梯。

### 第 4 章电梯门口

第 780 轮，电梯到达 B4 后角色在左门框附近，落点离第 764 轮的前推起点约 1.99 个游戏单位。控制脚本停止，本轮没有操作。第 785 轮在这个位置看到写有 THEIA 的外墙、同伴与开着的门，随后模拟向右推杆 360 毫秒。游戏有 7 次按下读取，起终点水平距离为 0.7329 个单位。前后的原画显示门框从画面中部移到左边。主角是否已完全走出电梯仍待确认。

第 785 轮约 17.486 秒实收大屏显示办公室对话和字幕，71.587 秒转入双目。右移开始后约 64 毫秒，两眼均可见人物、轿厢、门外的同伴和通道。门外地面明显偏亮，夹克颜色发白。独立原生左右眼的渲染序号同为 5062。另一次检查原画的时间与取得眼图的时间不同。

第 789 轮同样右移 360 毫秒，收到 5 次按下。角色向右移动 0.5202 个单位，停下后能看到 THEIA 外墙。右移距离短于先前观察，脚本没有继续前推。

### 第 5 章公寓的纯黑区域

在第 778 轮，独立诊断工具取得主画面、左眼和右眼各自的原生颜色与深度，三台相机的渲染序号同为 11624。每眼 3840 × 3552，主画面 1920 × 1080。两眼相对主相机分别偏移约 31.50 毫米。此次在公寓内静止取样，检查点与马耳他训练不同。

| 眼图 | RGB 三通道全零 | 占整幅眼图 | 有有效深度的全零像素 | 其中落在主相机视场外 |
| --- | ---: | ---: | ---: | ---: |
| 左 | 6,313,601 | 46.29% | 6,313,601 | 5,410,497 |
| 右 | 6,228,141 | 45.66% | 6,228,141 | 5,317,406 |

纯黑像素包含正常黑色，也包括走廊中可见的大块缺色。主相机垂直视场为 40°，双眼约 105.75°。将深度点投向主相机后，左右眼分别约 85.70% 和 85.38% 的纯黑像素落在主画面以外。三视图整体比对的右上区域缺少有效对照边缘，因此没有采用主相机颜色来判断相同位置的材质。深度存在说明该处已有几何信息，仍无法确认缺色发生在哪道渲染工序。此处仅统计调色前的原生眼图，实际提交给 OpenXR 的画面另行采集。

### 走廊计时

第 14 章配装和走廊计时使用不同入口。下表来自行政楼层走廊同一位置的两次独立冷启动，每次静止计时 30 秒。以 RTX 5090 D、最高画质预设、DLAA、高路径追踪运行，关闭 DLSS 和 FSR 帧生成。两轮核对了相同的 19 个图形设置、1920 × 1080 主画面和每眼 3840 × 3552 的原生眼图。90 Hz 使用小派 Dream Air 模拟配置，120 Hz 是单独的实验时钟。

| .25 指标 | 90 Hz · 774 | 120 Hz · 775 |
| --- | ---: | ---: |
| 不同原生眼对 | 1,150 | 1,147 |
| 每秒新眼对 | **38.33** | **38.23** |
| 逐秒最低至最高 | 37–39 | 37–39 |
| 游戏每秒 Present | 38.33 | 38.23 |
| 含重复的每秒投影 | 89.996 | 120.000 |
| 游戏 Present 间隔中位数 | 25.983 ms | 26.058 ms |
| 新眼对间隔 P95 | 33.675 ms | 33.507 ms |
| 超过 8.33 ms 的间隔 | 1,149 / 1,149 | 1,146 / 1,146 |
| 已标记的眼图后处理 GPU 时间中位数 | 0.1574 ms | 0.1572 ms |

帧率只数两眼序号一致、相对上一对递增且提交成功的新眼对。模拟器的投影统计取完整落在窗口内的 29 个时间段，两轮分别有 2,626 和 3,496 次投影，这些时间段内均未观察到大屏或空提交。两轮都未达到原生 120 FPS。GPU 计时标记仅覆盖生成眼图之后的一部分工作，无法由此独立测得三个场景视图各自的开销。

计时前的独立原生眼图预览中，人物和走廊较暗。这些画面取自颜色转换之前，无法判断最终头显亮度。计时用的两个模拟时钟不能代替实体头显验证，也无法凭各一次运行推断相对 .24 的性能提升。

## .24 手柄操作

在 Windows Retail 1.4.0.0 上临时加载 [dev.openxr.24 的场景插件](https://github.com/gjc9620/007-first-light-vr/tree/79d4f88f7a8525cdc906e9eb47318ed1e35efdcf)。每个场景使用独立的存档副本和后台静音游戏进程。模拟手柄只把操作送到该游戏进程内的键盘输入接口。测试代码、存档和截图不随模组发布。玩家仍用原版手柄或键鼠。

游戏原画为 1920 × 1080。按小派 Dream Air 的模拟配置运行 OpenXR，每眼 3840 × 3552，运行时 90 Hz。游戏端读取次数、角色起终点、画面和图层记录分别核对。未测试实体头显、实体手柄、完整关卡或全部过场。实体手柄的 L3 连按仍待验证。

### 双击 L3 的离线测试

补充测试直接编译 .24 的 OpenXR 回正与提交函数体，模拟 XInput、窗口焦点、时钟、追踪姿态和图层接收端。15 组序列通过，覆盖四个手柄槽位、双击间隔 450 毫秒和 451 毫秒、切出游戏、断连、短暂失去追踪及 F8。双目期间触发回正后，模拟接收端看到原有两眼位置保持不变，下次大屏出现在新的正前方。实体输入、真实运行时和最终显示仍待验证。

### 移动期间的投影

每次把左摇杆向前推 2.20 秒。下表的时间从游戏收到动作时算起，表示软件运行时获取这对眼图的时刻。位移是两次角色坐标的直线距离，单位沿用游戏坐标。投影次数统计整个动作观察窗口，含重复显示，不能用来估计原生帧率。

| 章节和位置 | 轮次 | 按下读取 | 位移 | 投影次数 | 取样时刻 | 左右眼 RGB 不同的像素 | 全黑像素占比，左 / 右 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 5 公寓走廊 | 752 | 24 | 3.5755 | 265 | 0.885 秒 | 7,939,858 | 46.54% / 45.97% |

- 第 5 章的大屏取样能看到电梯里的人物。切入双目后，角色背着行李往前走。原画能看到左墙和天花板，左右眼大面积纯黑，人物、地面和右侧走廊仍可见。附近原画的任务提示也没有在两眼中看到。这是公寓入口，马耳他训练属于另一个检查点。

全黑像素指实收投影中 RGB 三通道同时为零的像素，包括场景本身的黑色。每眼共 13,639,680 像素。左右眼存在差异，单凭这一点无法证明视差正确。游戏相机的渲染序号另行检查，无法把独立抓取的桌面原画和投影配成同一帧。

另一次独立取样中，第 752 轮左右眼的游戏渲染序号均为 8981。色调映射前的原生眼图也有大面积纯黑，左眼约 46.35%，右眼约 45.67%。这两张原生眼图与前推期间的投影取样时刻不同。

第 752 轮的原画写盘耗时超过最初的采集时限。初次审计缺少移动中原画，保留了该失败记录。随后核对了同一进程内前后两张截图及其摘要、游戏日志顺序和中间截图，找回第 15 张原画。该图在前推开始约 1.078 秒后写完，包含编码时间。另从游戏输入日志和实收图层时间确认了投影取样落在前推期间。

### 第 14 章配装

第 758 轮在配装总览显示 1/3 时，用模拟手柄确认一次。测试器把 Y 映射成 F，持续 220 毫秒，游戏读到 3 次按下状态。原画由总览切换到槽位页，后续连续两张原画均显示 1/3 槽位。原生菜单仍然打开，操作期间持续提交 OpenXR 大屏。

这轮在操作前读回了第 57 次提交的大屏，可见人物、字幕和配装总览。操作后的大屏仅记录了图层类型，未读回像素。没有验证配装完成、退出菜单和后续电梯流程。

## English

**.26 underwater theatre.** During the opening of Chapter 1, the game may omit the current input prompt from both eyes. OpenXR can now keep the original picture visible while the character is under water. Use the regular game controls. Press **F9** to hold the theatre manually if needed. Press again afterwards.

Only the current Clover intro or water corridor checkpoint can enable this check. It uses three consecutive matching samples of the existing 64 × 36 primary grid spanning at least 240 ms. It recognises the lighting pattern of a close-up. It does not read or press the indicated key. The hold can bridge up to 16 seconds of fresh pictures after the last match while the game cuts to the surfacing film. A 950 ms readback gap, lost checkpoint signal or surface replacement releases it. The normal widescreen detector operates independently. Offline checks matched 59 close-ups and two reference images. They rejected 138 control pictures and also matched 10 of 27 approach frames. Brightness can affect the results.

The private controller fixture translated stick and button states into keyboard input inside the isolated game process. The shipped mod uses the game's normal input. Tests used a 90 Hz software OpenXR runtime at 3840 × 3552 per eye, with a 1920 × 1080 desktop picture. A physical headset, physical L3 double press, full missions and all cinematics remain unverified.

In .26 run 796, the 90 Hz software runtime received the first W prompt on the theatre screen at 193.330 s. The game sampled three forward holds 60, 59 and 60 times. All three and the surfacing film remained in theatre. The first projection arrived at 278.786 s. At 282.075 s both submitted views showed the character, rocks and water, with a bright sky and no movement prompt or mission text. A separate native readback recorded epoch 11104 for both eyes. No walk to shore was verified.

The .26 Chapter 1 retest (run 802) kept all three underwater holds in theatre. The first projection arrived at 279.332 s. The surface tutorial was visible on the original picture. The test fixture withheld further input and did not capture the submitted eyes on this run.

The theatre readback in run 825 contained a visible W prompt. The private test fixture rejected the background match, withheld input and stayed underwater. This test check does not run in the player build.

In .26 Chapter 7 (run 805), the meeting appeared with Chinese subtitles on the theatre screen. After stereo started at 112.720 s, the character moved forward 4.1509 game units, opened the wooden door and stepped right 0.6406 units. Both submitted eyes during the first movement showed a brighter room and rug, without the original objective and status icons. The fourth action was withheld after the second alignment image failed verification. Crossing the doorway remains unverified.

Chapter 8 failed the .26 forest road check. The submitted image files were too dark to pass the content test. About 75.86% and 75.92% of the left and right pixels were exactly black. Trees and sky were visible, but the car and road were almost entirely missing. The car had already started moving before input. Use **F9** for the original view before this section.

In .26 run 801 the Chapter 9 funeral led naturally into the office. All 61 desktop captures were reviewed. Two single empty submissions occurred around the transition. The first projection arrived at 284.998 s. At 288.631 s both eyes showed the character, wooden door and red rug without the objective marker visible on the original screen. No input was sent.

**.26 L3 timing.** Click the same left stick twice, releasing it between presses. Aim for about 0.2 to 0.4 seconds between presses. The code compares the two times at which it sampled a new press. An offline test replayed 16 recorded OpenXR layer sequences from runs 796, 826 and 828 with simulated controllers, timing, focus, head poses and runtime calls. Each of the 140, 231 and 400 ms spacings triggered exactly one recentre in all 3,072 combinations. At 450 ms, 1,360 combinations triggered. At 451 ms, 1,196 still triggered due to polling and clock resolution. At 475 ms none triggered. Holding L3, using different controllers or losing focus produced no recentres in 15,360 cases. These are test combinations, not hardware success rates. Eye positions stayed unchanged.

In .26 Chapter 7 run 851 the game read a forward hold, an open-door interaction, a short sidestep and a second forward hold. All four stayed in stereo. The second hold moved the character 3.8286 game units. The near jamb passed out of view. The hallway sconce and opposite door appeared at the landing, 2.5753 units beyond the earlier stopping point along the forward axis. This confirmed passage through the first doorway. The test stopped at the next door. Runtime eye pixels at 140.841 s were captured on the initial approach only. The floor appeared bright and the objective was missing.

In a separate .26 Chapter 14 corridor test (run 855), the game sampled a 2.20 s forward hold 40 times. The player moved 5.5933 units past the floor sign toward the lit wall. The submitted eyes about 884 ms into the hold showed the character, sign and elevator. Floor reflections and HUD elements were missing. The right side of the floor was too bright. Exact black covered 26.50% and 26.02% of the eyes, including natural shadows. No theatre pixels were inspected in that run. It did not continue from the loadout or performance tests.

In .26 Chapter 14, the loadout test waited for a stable overview. Run 823 stopped before input. In run 828 the third pair of captures matched. The game sampled one 220 ms confirm press three times. Theatre stayed active throughout the press. Two subsequent desktop captures and the submitted OpenXR quad showed the `1/3` slot page. The test stopped before choosing an item.

In .26 run 826, theatre showed two people in the church. The cut to the office included one empty submission and a separate burst of six, about 67 ms. Stereo began at 287.053 s. After the objective appeared, a 2.2-second hold produced 38 game-side reads and 3.7689 units of movement. The door prompt appeared on the desktop. Both submitted eyes at 305.742 s showed the character and door, without the waypoint. A separate native pair shared render serial 6700. No open-door action was sent.

In .26 runs 803 and 804 the same static Chapter 14 corridor yielded 1,152 and 1,134 fresh stereo pairs over 30 seconds each. The simulated 90 Hz and experimental 120 Hz clocks delivered **38.40 and 37.80 new pairs per second** respectively. Runtime submissions include repeats. The 95th percentile gap between fresh pairs reached 33.68 and 33.54 ms. Every measured gap exceeded 8.33 ms. The RTX 5090 D ran with DLAA, high path tracing, frame generation off, a 1920 × 1080 desktop view and 3840 × 3552 per eye.

In .25 Chapter 1 the runtime displayed the underwater W prompt. The game sampled a 2.20-second forward press 51 times. The prompt disappeared in one capture, then returned. The 245-second window stayed in theatre and did not verify surfacing.

In a repeat run the game received two 2.20-second presses, with 56 held samples each. During the second press the display switched to stereo at 217.009 s. The eyes at 220.786 s showed a distant person and bright rocks without the W prompt. The desktop view around 221.2 s still showed a close-up with W. Use **F9** to keep the theatre visible during this sequence. In a third .25 test (run 792), three presses with 48, 51 and 51 held samples were followed by a close-up, bubbles, a fade and the character surfacing among burning wreckage in the desktop images. Stereo appeared briefly again from 244.653 to 246.931 s before the widescreen film. Reaching the shore remains unverified.

Chapter 2 showed the lobby guard and gates in both eyes with a partially black ceiling. The Chapter 6 club showed a red floor and blue figures. Both lacked mission text. A forward input produced 1.1171 and 4.2479 game units of travel respectively.

An offline test replayed four .25 layer sequences with synthetic XInput, focus, clock, tracking and OpenXR calls. Two L3 presses 231 ms apart on the same pad produced one recentre in all four slots for all four sequences. Projection views kept their original eye offsets. The test also ran 15 cases including the 450 ms limit, disconnection and loss of focus. Hardware and the game's response to L3 remain untested. A separate Chapter 5 diagnostic found valid depth for all exact-black pixels in both native eyes. About 85% of those points fell outside the primary camera's field of view.

**Build .25** showed subtitles on the Chapter 4 briefing screen. A 2.20-second forward input in the B4 elevator moved the player 2.25 game units toward the cabin wall. The passenger left the elevator. A separate 360 ms rightward input moved the player 0.7329 units near the open doors. The test did not confirm that the player cleared the threshold. Both eyes showed bright clothing and flooring, a dark ceiling and no visible objective marker. In Chapter 14 the slot page appeared in the actual OpenXR theatre image after a single confirm press. Equipment selection remains unverified.

In a second Chapter 4 test the same 360 ms rightward input produced 0.5202 units of motion. The test stopped short of the proposed forward move.

In Chapter 7 the player reached a closed office door. A prompt appeared in the original picture. Two brief returns to theatre occurred before movement. In run 790 the player advanced 3.9571 units. The game sampled a single 220 ms confirm press three times after the open prompt appeared. Subsequent desktop captures show an open doorway, a carpeted hall and a second door opposite. Both actions stayed in stereo. The captured eye images came from the approach, before the door opened. The character remained in the office.

In Chapter 17 the runtime showed the speaker and subtitles on the briefing screen. The player walked toward the stairs after stereo resumed. The jacket and floor looked too bright. Both chapters lacked visible mission prompts in the sampled moving views.

Two separate 30-second measurements of the Chapter 14 executive corridor on an RTX 5090 D with DLAA, high path tracing and frame generation off yielded **38.33 and 38.23 fresh pairs per second** at the 90 Hz simulated Dream Air and 120 Hz experimental clocks respectively. Every interval between fresh pairs exceeded 8.33 ms. The 120 Hz clock included repeated frames. The loadout and corridor tests used separate entry points.

**Build .24** In the Chapter 5 apartment corridor a 2.20-second forward press moved the character. The runtime sample about 0.885 seconds into the press showed missing wall and ceiling detail in both eyes. The nearby desktop capture was recovered from the game's screenshot sequence after an initial collection timeout. The two captures have independent timing. Press **F9** for the original picture if details or prompts are missing.

In Chapter 14 one confirm press opened the slot page in two successive desktop captures. The runtime showed the overview before the press and continued receiving theatre layers throughout the action. This run did not read back the updated layer's pixels. [Separate frame-rate measurements](night-23.md#english) remain well below the native 120 FPS target.
