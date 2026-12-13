# OpenXR .21 后台手柄操作记录

[返回安装说明](../README.md) · [逐章开场和过场](survey-21.md) · [性能与构建校验](titles-21.md) · [English](#english)

游戏在独立测试存档和非活动桌面运行。测试器只在该游戏进程内把模拟左摇杆前推、右移和 Y 按钮映射到 W、D 和 F。没有创建系统级手柄、移动桌面鼠标、发送系统按键或启用真实头显。发布包不包含测试器。使用者照常使用游戏原有的手柄或键鼠。

测量使用 .21 场景插件、原桌面 1920 × 1080、DLAA、高路径追踪、关闭帧生成。模拟 OpenXR 运行时为 90 Hz，每眼 3840 × 3552。计数来自模拟运行时。本文只列正常退出并核验还原的操作。

## 操作和画面反馈

| 章节与轮次 | 操作 | 读到按下状态的次数 | 角色直线位移 | 操作窗口的双目投影 | 原画和场景反馈 |
|---|---|---:|---:|---:|---|
| 2 · 690 | 前推 2.20 秒 | 38 | 1.1784 | 266 | 角色转身并向门禁移动，读卡器靠近画面下沿。任务仍为跟随女士。 |
| 10 · 691 | 前推 2.20 秒 | 35 | 3.7521 | 248 | 角色走到木门旁，出现开门提示。 |
| 10 · 691 | 交互 0.22 秒 | 3 | 0 | 79 | 原画显示门扇打开，能看到门后的走廊。 |
| 10 · 691 | 再次前推 2.20 秒 | 34 | 0 | 256 | 角色停在门口左侧，单独向前无法通过。 |
| 10 · 692 | 前推 2.20 秒 | 34 | 3.7548 | 255 | 到达门左侧。 |
| 10 · 692 | 交互 0.22 秒 | 3 | 0 | 78 | 原画再次显示木门打开。 |
| 10 · 692 | 右移 0.90 秒 | 14 | 1.7728 | 137 | 沿门前横移到右侧墙边，仍未穿门。 |
| 10 · 692 | 两次前推，各 2.20 秒 | 33、34 | 0、0 | 255、254 | 两次都没有穿过门口。 |
| 10 · 693 | 前推 2.20 秒 | 42 | 3.7734 | 258 | 抵达木门。 |
| 10 · 693 | 交互 0.22 秒 | 4 | 0 | 78 | 门扇打开。 |
| 10 · 693 | 右移 0.36 秒 | 7 | 0.8169 | 93 | 对准门口。 |
| 10 · 693 | 前推 2.20 秒 | 40 | 3.7146 | 255 | 通过第一道门，走到第二道门前。 |
| 10 · 693 | 再次前推 2.20 秒 | 42 | 0 | 254 | 第二道门仍然关闭。 |

## 证据范围

- 位移是引擎角色坐标起点与终点之间的三维直线距离，按游戏坐标单位记录。原画在每次操作之前和之后分别采集。没有改写人物位置或移动编辑相机。
- 每个窗口从请求操作开始，到观察到游戏端动作结束为止。期间含通信开销、按下和松开后的观察时间。双目投影包含多次显示同一眼图的情况。请用[单独的走廊计时](titles-21.md)查看新渲染画面对数。
- 手柄试走中的双目取样在第一次切到投影时进行。操作期间核对了提交模式，未逐帧读取两眼。即使游戏接受了按键，角色也可能停在门框或其他障碍物前。
- 前两次输入测试未能识别设备，没有请求动作。修正私有测试程序的设备识别后才记录到上表所列的动作。尚未验证真实手柄、连续模拟摇杆速度、手柄回正或完整通关。

## English

These local tests used a private controller mapping inside the isolated game process. They covered forward movement, a door prompt, opening the door, lateral movement and walking through the first doorway. The controller fixture is excluded from the public ZIP. Each row combines game-side state reads with separate before and after images and player position samples. Projection counts include repeats. These trials do not verify physical controller compatibility, double-clicking L3 to recenter, headset comfort or full chapter completion.
