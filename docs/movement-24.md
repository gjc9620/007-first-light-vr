# OpenXR .25 与 .24 手柄、过场与移动画面

[安装和快捷键](../README.md) · [第 10 章与帧率](night-23.md) · [以前的手柄检查](input-21.md) · [English](#english)

**在第 5 章公寓走廊，移动时仍会看到大片黑墙。** 如果看不到提示或路面，可按 **F9** 在大屏查看游戏原画，再按一次恢复自动切换。大屏回正可双击 **L3** 或按 **F8**。

## .25 游戏实测

沿用下文的 Windows Retail 游戏、软件运行时和隔离方式，临时加载 [.25 场景插件](https://github.com/gjc9620/007-first-light-vr/tree/ff03031104e5ba64283585e0b7f4fa8e85d211e6)。玩家不需要安装模拟手柄。测试器在独立游戏进程内生成摇杆和按钮状态，再转换为原版游戏可读取的键盘动作。

### 移动与过场

每轮前推 2.20 秒。取样时间相对游戏收到动作的时刻。位移沿用游戏坐标单位。投影次数包括重复显示，原生眼图在另一时刻按渲染序号独立取样。下表的黑色比例包括正常的纯黑像素。

| 章节和位置 | 轮次 | 按下读取 | 位移 | 投影次数 | 取样时刻 | 左右眼 RGB 不同的像素 | 全黑像素占比，左 / 右 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 4 B4 电梯 | 764 | 40 | 2.2500 | 270 | 0.864 秒 | 9,911,194 | 27.62% / 27.68% |

- **第 4 章**　办公室对话大屏显示字幕，约 72.23 秒开始双目。前推后主角靠近轿厢墙壁，同行者走出电梯。这轮没有证实主角离开轿厢。双眼中的衣服和地面偏亮，天花板发黑，未看到附近原画里的青色目标提示。另一次原生眼图取样的左右渲染序号同为 5399。
- **第 7 章**　第 770 轮在办公室简报途中因桌面输入退出。截图可见不同机位的会话与字幕，尚未发出移动指令。本轮不计入移动验证。
- **第 3 章**　另测了[下车片名出现和结束时的切换](titles-21.md)。该轮没有模拟移动。

### 第 14 章配装槽位

第 765 轮在配装总览确认后，连续两张游戏原画及 OpenXR 实收大屏均显示 1/3 槽位页。模拟手柄的 Y 映射为 F，按下 220 毫秒，游戏读取到 3 次按下。操作期间保持大屏，之后原生菜单仍打开。没有验证配装完成或下一处电梯。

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

The private controller fixture translated stick and button states into keyboard input inside the isolated game process. The shipped mod uses the game's normal input. Tests used a 90 Hz software OpenXR runtime at 3840 × 3552 per eye, with a 1920 × 1080 desktop picture. A physical headset, physical L3 double press, full missions and all cinematics remain unverified.

**Build .25** showed subtitles on the Chapter 4 briefing screen. A 2.20-second forward input in the B4 elevator moved the player 2.25 game units toward the cabin wall. The passenger left the elevator. Both eyes showed bright clothing and flooring, a dark ceiling and no visible objective marker. In Chapter 14 the slot page appeared in the actual OpenXR theatre image after a single confirm press. Equipment selection remains unverified.

**Build .24** In the Chapter 5 apartment corridor a 2.20-second forward press moved the character. The runtime sample about 0.885 seconds into the press showed missing wall and ceiling detail in both eyes. The nearby desktop capture was recovered from the game's screenshot sequence after an initial collection timeout. The two captures have independent timing. Press **F9** for the original picture if details or prompts are missing.

In Chapter 14 one confirm press opened the slot page in two successive desktop captures. The runtime showed the overview before the press and continued receiving theatre layers throughout the action. This run did not read back the updated layer's pixels. [Separate frame-rate measurements](night-23.md#english) remain well below the native 120 FPS target.
