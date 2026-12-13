# OpenXR .25 和 .21 章节标题

[中文安装](../README.md) · [逐章观察](survey-21.md) · [English](#english) · [上一版的实测和时间戳](office-20.md) · [21 章入口记录](campaign-19.md)

## .25 第 3 章下车片名

**试验改动**　第 3 章下车后，原版片名可能已经叠在可操作画面上。两眼相机看不到这层字。新版在基础训练开场和初遇学员这两个检查点，尝试让原画短暂回到大屏。只在 OpenXR 启用原有大屏检测时生效。若漏掉标题或看不清，请按 **F9** 切到游戏原画，再按一次恢复自动切换。

- 在同一画面来源，至少三次新鲜的全幅原画取样都识别到标题，且第一和最后一次相隔至少 240 毫秒才允许切换。一般每 150 毫秒检查一次，片名开头有短暂延迟。只检测 16∶9 SDR 主画面，其他显示模式、语言和字体仍待核验。
- 标题消失约 450 毫秒，或约 600 毫秒没有新的命中，回到原有模式判断。失去检查点信号或画面来源变化也会结束。单次最多保持 8.5 秒，同一游戏场景代次最多主动触发一次。大屏期间游戏继续运行。
- 查看日志中的 `Basic training title entered` 与 `Basic training title released`。这些行说明标题规则是否触发。要验证头显实际显示的内容，还需检查提交图层和画面。
- 本改动不会把任务提示或字幕叠加到两眼，也没有解决第 3 章眼图的黑块。第 6、20 章保留过场结束时延长大屏的原有处理。

### 历史画面复查

从 21 章的 23 次 .21 独立运行取出 736 张原画，用 .24 的单张画面检测函数复查。每张都是 1920 × 1080，复用了原有的上下边缘与全幅网格抽样位置。293 张符合宽银幕特征，6 张带对话选项，1 张符合圆形取景特征，340 张为全幅画面，其余 96 张无法单独判断。在 293 张宽银幕原画的取样时间窗及相邻的提交中，290 处只有大屏，另 3 处还有空提交。这些是离散时间窗，未覆盖整段演出。

17 张全幅画面还命中了标题检测。第 6 章 3 张、第 20 章两轮各 2 张，附近均为大屏。第 3 章第 679 轮有连续 10 张，取样时间窗覆盖约 124.49 至 129.50 秒，附近均为双目。期间独立读回的眼图没有片名。该轮在下文的旧记录中也有统计，两个样本集存在重叠。

把这 23 组单张判断按固定 150 毫秒间隔送入新的切换逻辑，人为给第 3 章指定有效检查点，每组末尾再补四次无标题全幅采样。第 3 章在第三次命中进入标题保护，在第三次无标题采样结束。禁用检查点的同一组和其他 22 组没有进入。以上是离线回放，实际游戏时间与画面见下文。

### .25 打包后复查

在 Windows Retail 1.4.0.0 上测试[这份 .25 构建](https://github.com/gjc9620/007-first-light-vr/tree/ff03031104e5ba64283585e0b7f4fa8e85d211e6)。原安装为 .11，每轮从已验证的 ZIP 临时加载 .25 场景插件。测试使用独立存档、后台静音桌面和模拟 OpenXR 运行时，90 Hz，每眼 3840 × 3552，桌面原画 1920 × 1080。DLAA、高路径追踪、关闭帧生成。每轮均核对退出后的恢复记录。

下表时间相对该轮 OpenXR 的首个提交。大屏区间从首个大屏提交到下一次双目提交。原画和实际提交的画面分别读取，无法证明两者属于同一游戏帧。

| 第 3 章轮次 | 下车片名大屏区间 | 大屏提交次数 | 画面证据与限制 |
| --- | --- | ---: | --- |
| 763 | 未到达 | — | 约 36 秒时前台窗口变化，测试中止。 |
| 766 | 123.309–129.009 秒 | 513 | 正常观察 165 秒。6 张原画有片名，采集工具没有匹配到较早的字形，错过了大屏像素及切回后的眼图。 |
| 767 | 122.453–127.586 秒 | 462 | 123.009 秒的实收大屏能看到片名。130.420 秒收到两眼，人物与地面有大面积黑块。取样后用户使用桌面，测试中止。仅记录中止前的独立证据。 |
| 769 | 122.020–127.165 秒 | 463 | 正常观察 165 秒。123.577 秒收到带片名的大屏。130.288 秒实际收到双眼。画面、提交、退出和还原核验均通过。 |

第 769 轮的原生左右眼在片名前取样时同为渲染序号 6338，切回后再次取样时同为 9755。下车片名大屏的前后均为投影，切换时未见空提交。较早在约 106.498 秒有一次空提交。切回后的实收双眼有 2,486,530 个像素的 RGB 不同。左眼 60.64%、右眼 60.92% 的 RGB 像素全零。周围建筑和天空可辨，人物和近处地面明显发黑，附近原画左上方的目标提示也未见。

第 767 轮片名前后的原生眼图分别来自渲染序号 5987 和 9254，每组两眼序号一致。切回后另取的 OpenXR 投影中，左眼 60.08%、右眼 60.34% 的 RGB 像素同时为零。该比例包含场景本身的黑色。附近的原画中能看清人物衣服和路面。过场切换没有解决这个问题。

第 766 轮后只调整了采集工具。片名淡入时不同字距和大小使单个末期参考图容易漏检。补入同一段历史画面的四个时刻后，旧版 726 张非目标画面均未达到 0.55 的匹配阈值，第 766 轮的 6 张原画全部达到阈值。游戏插件和检测规则保持不变。实际大屏画面仍需单独读回并核对。

**第 14 章配装**　第 765 轮用游戏进程内的模拟手柄确认一次，Y 映射为 F，持续 220 毫秒。游戏读到 3 次按下，原生菜单仍然打开。操作期间持续提交大屏，随后连续两张原画和实际收到的 OpenXR 大屏均显示 1/3 槽位页。本轮正常退出。换装、退出和实体设备仍待验证。

本次打包包含 56 个文件，其中 11 个为许可文件。40 项自动化检查通过。ZIP SHA-256 为 `ba15cf8238e21640df3941ac4552dc3afa7b638f26039d57ed12f53083266f1f`。本节为打包后的测试补充，ZIP 内仍为打包时的说明。

## .21 原有标题保护

本次处理第 6 章夜店和第 20 章拘留室两段开场。原版主画面里有章节标题，游戏为左右眼另外绘制的场景里缺少这层文字。自动模式延长开场大屏的显示时间，标题消失后继续按同一帧分别渲染左右眼。需要手动查看原画时按 **F9**，再按一次恢复自动模式。

## 适用范围

- 使用 OpenXR、16∶9 SDR 主画面。启动等待与标题判断分开处理。只有在游戏报告上述两个开场检查点、主画面可读且启动等待尚未结束时，才启用额外的启动保护。
- 遇到连续全屏画面，启动保护可等到当前主画面源启动满 3.5 秒。此前第 20 章的两次短暂误切都出现在开场。缺少完整画面采样时仍按 1.8 秒的超时规则处理，已确认的黑场仍可等待最多 12 秒。已经恢复正常双目后，同一相机会话里更换光学参数不会重新启用这段额外等待。
- 识别到上述检查点、在大屏上已确认至少 4 秒的宽银幕片段之后，检测器会给淡入的标题留出时间。全屏画面连续出现、但还没识别到标题时，通常在约 3.9 秒后放行。若识别到标题，最后一次看到标题后至少等待 450 毫秒，再根据连续全屏画面恢复双目。大屏的普通全屏确认条件仍然生效。
- 检测器沿用已经读回的两行像素，检查大号浅色笔画和下方留白。没有额外的整帧复制。持续读到相同标题时，距离最后一次宽银幕等证据超过 8.5 秒会结束这次延长。超过 650 毫秒没有新采样时会清除原来的宽银幕状态。

**局限**　这是对上述两次过场交接的处理。跳过过场或标题未被识别时，可能会多看几秒大屏。字幕、任务提示、人物和场景照明属于其他问题。第 3 章下车后出现的标题位于已经进入双目的片段，本版没有主动切回大屏。其他桌面比例、HDR 和不同语言的标题排版仍需验证。

## 如何检查

1. 从开场启动，检查夜店卡座对白、拘留室隔窗对白是否一直在大屏。特别留意开场黑场和载入后的头几个镜头。
2. 确认「A NIGHT OUT」和「FOR ENGLAND」在大屏可见。随后确认夜店舞池和走廊切回双目。红色警示灯会闪烁。
3. 日志中的 `Chapter title startup protected` 表示启用了开场保护，`Chapter title on original screen` 表示检测到了标题。日志只证明程序判断，实际显示需核对 OpenXR 图层和画面。
4. 若出现问题，请记录游戏版本、章节、桌面画面比例、HDR 状态、OpenXR 运行时及 F9 前后的变化。反馈前去掉日志里的个人路径。

## 打包后实测

[打包源码](https://github.com/gjc9620/007-first-light-vr/tree/4e80cdc5e254b88721db9a3bc16ae505aa036bf9) · [上一版的同场景观察](office-20.md)

ZIP SHA-256 为 `2ee88383a3ffb112d107636395920b8dc2472be3a310f431dcd57e1e6872302b`。以下为打包后的补充记录，沿用包里的场景插件，其他运行文件来自 .11 安装基线，另加载本地测试工具。39 项自动测试均通过，包含安装与卸载。游戏测试使用 Windows x64 Retail 1.4.0.0，隔离桌面与存档，游戏音频静音，退出后校验还原。没有操作角色。

### 开场到标题

按模拟运行时的首次提交计时。逐次记录大屏、双目投影与空提交。每轮在标题时刻从运行时读回一张大屏，在恢复双目后读回一次双眼。前后原画来自相邻时刻。下表各列的时间单位为秒，提交次数含重复画面。

| 章节与轮次 | 实收大屏标题 | 首次双目 | 实收左右眼 | 大屏次数 | 空提交 | 此后连续双目次数 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 6 · 647 | 64.514 · A NIGHT OUT | 67.892 | 70.581 | 6,053 | 56 | 4,303 |
| 20 · 648 | 146.809 · FOR ENGLAND | 147.864 | 150.476 | 13,253 | 55 | 4,710 |
| 20 · 649 | 146.509 · FOR ENGLAND | 147.564 | 150.565 | 13,226 | 55 | 4,742 |

- 三次均能读到完整的英文标题。每次取样前后两张原画都带有标题，它们之间只提交了大屏。.20 在第 6、20 章相同过渡处抽到的两组眼图都没有标题。
- 第 20 章两次独立启动的前 50 秒各记录了 4,446 次大屏和 55 次空提交。上版约 16 秒的误切在这两轮没有重现。三次记录的无效图层计数均为零，未发现缺失的日志区段，仍有启动和载入空提交。每轮首次双目后一直投影至该轮观察结束。
- 每轮分别抽取两组游戏原生眼图，左右眼渲染序号相同，眼图像素有差异。第 6 章两组序号为 7669、9140，第 20 章两轮分别为 10137、12253 和 10326、12451。序号用于检查左右眼配对。投影次数包含复用，无法用来计算新画面速率。
- 第 6 章舞池与人物可见，地面与灯光颜色仍和原画有差异。第 20 章两次实收双眼可见人物和窗户，墙面与天花板大面积发黑，未看到任务提示。警示灯快速闪烁，不能用不同时间的取样直接归因色差。按 **F9** 可临时回到原画。
- 这些测试截取了两段开场和随后约 48 至 53 秒的双目。三轮共采集 101 张主画面、3 张大屏和 3 对实收眼图，图片只保存在本机。未覆盖完整关卡、所有过场或实体头显。

### 第 14 章行政楼层走廊

在 RTX 5090 D 上分别从同一检查点冷启动。保留 1920 × 1080 主画面，双眼各 3840 × 3552。采用最高画质测试配置，DLAA、高路径追踪，关闭帧生成。计时前后读取了 19 项图形设置，核对了三个走廊地标、视场角及裁切参数。每次静止记录 30 秒。

| 模拟时钟 | 30 秒新眼对 | 新眼对/秒 | 主画面 Present/秒 | 新眼对间隔 P95 | 运行时投影（含重复） |
| --- | ---: | ---: | ---: | ---: | ---: |
| Dream Air 90 Hz | 1,163 | 38.77 | 38.77 | 33.72 ms | 29.201 秒内 2,628 次 |
| 独立实验 120 Hz | 1,156 | 38.53 | 38.53 | 33.45 ms | 29.142 秒内 3,497 次 |

新眼对按前进的原生渲染序号去重。投影列仅计入完全落在 30 秒内的运行时统计窗口，约为每秒 90 和 120 次。两轮逐帧记录均完整，1,162 和 1,155 个相邻间隔全部超过 8.33 ms。**未达到原生 120 FPS**。120 Hz 用于实验对照。每挡仅测一次，在其他场景和实体设备上的表现仍待测量。[逐帧计时口径](stereo-pacing.md)

两次计时前的原生眼图预览中，人物、墙面和天花板都很暗，未见原画的界面提示。这里查看的是调色前的原生纹理经测试工具转换得到的预览，与最终提交的 OpenXR 图层有区别。

### 第 21 章墓园至标题页

第 653 轮从墓园独立启动，未输入或跳过名单。软件 OpenXR 运行时逐次记录了 105,740 次大屏、56 次空提交，双目投影和无效提交均为零。留下 59 张定时原画与一次实际大屏读回。时间从首次运行时提交算起。

- 182.600 秒开始采集的原画能读到演职员名单。285.630 秒的实收大屏能辨认关卡设计、界面设计等部门和人员。
- 约 1,111.904 秒的原画出现较暗的标题页。1,132.096 和 1,152.190 秒的两张原画均清晰显示「开始游戏」，最后一张取样仍在标题页。
- 从上述第一张名单原画的取样开始，至 1,152.190 秒开始的标题页取样结束，观察区间为 970.284 秒。期间共 87,324 次大屏和 1 次空提交，无双目。该空提交出现在 1,100.663 秒，位于授权文字与标题页的两张采样之间。下次提交约 11 毫秒后恢复大屏。仅凭这些原画无法判断肉眼能否察觉。
- 其余空提交包括前 10 秒内的 54 次和 167.608 秒的 1 次。记录内未检出丢失的统计窗口或超过 250 毫秒的提交停顿。第 550 至 555 秒收到 450 次大屏，相邻提交最大间隔 11.95 毫秒。[.20 旧记录](office-20.md)同一时间范围缺少约 1.01 秒的数据。两次独立启动，不能补证旧记录中发生的情况。

**部分验证**　最后一个常规统计窗口结束于关闭请求后约 128 毫秒，未留下可单独识别的短窗口来证明运行时销毁前已写入最后一次提交。游戏正常退出，存档与配置通过还原检查。片尾滚动内容仅定时取样，未逐帧检查文字。

### 第 3 章下车后的片名

.21 的两处开场保护没有覆盖这次片名。第 654 轮约 24.065 秒首次进入双目。108 秒左右经过拱门时，短暂出现 2 次空提交和 148 次大屏，109.620 秒恢复双目。

- 128.795 至 129.005 秒和 129.206 至 129.436 秒采到的两张原画都显示「THE NEEDLE'S EYE」。二者之间的 129.042 秒，运行时实收两眼均未见该标题。人物和地面大片发黑。两眼分别有 60.31% 和 60.22% 的像素三个颜色通道全零。后续独立取样的两眼原生渲染序号均为 9331。
- 145.464 和 151.141 秒分别出现空提交，随后两次各短暂恢复双目，又各切到大屏 14 次。最早的一段连续空提交有 27 次。两处开始时间均落在原画读回请求范围内。仅凭此轮无法判断读回操作对切换有多大影响。
- 需要看清标题时，可在角色下车时按 **F9** 临时看原画，标题消失后再按一次恢复自动模式。

第 679 轮冷启动后重复读取标题，并在第二张原画保存后停掉定时截图。第 129.133 秒收到的左右眼均未见片名，前后两张原画都有。两眼的纯黑像素占比为 59.71% 和 59.75%。约 50.776 和 107.821 秒仍曾短暂退出双目。第 109.765 秒恢复后连续 4,976 次投影至记录结束，第 145 和 151 秒附近未重现上轮的回切。每种条件仅测一次，未确认截图与回切的因果关系。

### 第 1 章水下提示

第 680 轮从海面及机舱过场进入水下。两张原画分别采集于 193.212 至 193.388 秒、193.593 至 193.769 秒，均能读到 W。两张原画之间，193.432 秒实际读回的 OpenXR 大屏同样显示 W，左上角可以读到「调查坠毁物体」。这只验证了提示的显示，没有发出游泳指令或验证上岸。

从首次提交至最后一条记录共 244.521 秒，21,955 次大屏、53 次空提交、零双目投影和零无效提交。记录比计划短 0.479 秒。提示出现时的记录连续，整轮标为部分验证。更早的一次启动因前台窗口变化而提前终止，未计入结果。

### 片名取样复查

用打包源码中的 `chapter_title` 函数离线复查了 478 张 1920 × 1080 原画。样本来自第 1 至 9、20、21 章的 13 轮观察，包括第 647 至 649、653 至 654、656 至 661、679 及 680 轮。每张只提取从零起算的 735 和 765 两行。这项检查不改变游戏中的自动切换规则。

| 章 | 取样张数 | 识别出片名的张数 | 人工检查 |
| --- | ---: | ---: | --- |
| 3 | 99 | 20 | 两次下车后各 10 张，原画均有字。两组实际眼图都漏掉了片名。 |
| 6 | 23 | 3 | 舞池前的原画有字，实收大屏样本可读。 |
| 20 | 78 | 4 | 走廊原画有字，实收大屏样本可读。第 648 轮另有一张淡出中的片名未检出。 |
| 其余 8 章 | 278 | 0 | 此处只统计识别结果，不能由零次命中推断游戏里没有片名。 |

人工逐张看过 27 张命中图，均能看到片名。抽样间隔不均匀，无法由此推算识别率。第 3 章片名出现之前就已进入双目，当前规则不会在正常双目游戏中途仅凭两行文字主动切回大屏。

## English

**.25** The Chapter 3 title can appear after the game is already in stereo. OpenXR can return to the original picture once per live scene at the two arrival checkpoints. It requires three fresh full-frame title matches spanning at least 240 ms. A missing or stale match releases the hold in about 450–600 ms. The maximum hold is 8.5 seconds. The title can appear late. Press **F9** for the original picture if needed. A replay of 736 archived stills across 21 chapters used simulated checkpoint and timing information. One .25 test recorded a theatre interval of 5.70 seconds. A second run captured the actual title on a theatre layer at 123.009 seconds and both eyes at 130.420 seconds, before desktop activity interrupted the run. A further 165-second run completed normally. The software runtime received the title at 123.577 seconds and both eyes at 130.288 seconds. Parts of the character and road remain black. A separate, normally completed Chapter 14 check confirmed the slot page in the runtime's actual theatre image after a simulated confirm press.

This build extends automatic theatre mode for the opening films of Chapter 6 (nightclub) and Chapter 20 (holding cells). The original screen carries a chapter title that was absent from both sampled eyes in .20. When an opening checkpoint is recognized, the mod can keep the original picture on the screen until the title fades, then resume same-frame stereo. Press **F9** to keep the original picture manually and press it again to return to automatic mode.

The detector uses two rows of the existing 16:9 SDR primary readback in OpenXR. It only extends an established opening film. If the title is skipped or missed, the screen can stay up for several extra seconds. The additional hold is bounded and cannot start a screen transition during established stereo play. HUD, subtitles, lighting and dark surfaces remain separate issues. Different languages and desktop aspect ratios need further testing.

Check the initial film, the title and the return to stereo. The log entries `Chapter title startup protected` and `Chapter title on original screen` record decisions. Verify the delivered image separately.

### Results recorded after packaging

The [build commit](https://github.com/gjc9620/007-first-light-vr/tree/4e80cdc5e254b88721db9a3bc16ae505aa036bf9) passed 39 automated tests. Retail trials loaded its scene plugin into the .11 baseline with local observers. Each run used isolated saves and a private, muted desktop. A software OpenXR runtime requested 3840 × 3552 per eye.

The three screen images delivered at 64.514 s (Chapter 6) and 146.809 / 146.509 s (Chapter 20) all contained the English title. Stereo first appeared at 67.892, 147.864 and 147.564 s respectively and continued to the end of each recording. Neither Chapter 20 cold start repeated the early projection seen around 16 s in .20. There were 56, 55 and 55 empty submissions during startup and loading. The corridor still had very dark walls and ceilings in both submitted eyes. The nightclub lighting differed from the original scene.

Two 30-second stationary runs at the same Chapter 14 landmark yielded 1,163 and 1,156 distinct pairs, or **38.77 and 38.53 fresh pairs/s**, under the 90 Hz simulated clock and the separate 120 Hz lab clock. These runs used an RTX 5090 D, DLAA, high path tracing and no frame generation. All adjacent pair intervals exceeded 8.33 ms. Repeated projections let the runtime reach the selected cadence. Native 120 FPS remains unmet. No hardware headset or complete playthrough was verified.

In Chapter 21 the game played from the cemetery through the credits and returned to the start screen without input. The runtime screen sampled at 285.630 s contained the credits. The 970.284-second interval bounded by the first clear credits sample and the second clear start-screen sample contained 87,324 screen submissions, one empty submission and no projections. The previous logging gap near 552 s did not recur. There were no gaps between recorded windows, but the final write at runtime teardown could not be confirmed separately. This remains a partial check.

Chapter 3 reproduced a separate missing title after the car ride. Two original samples on either side of the 129.042 s readback showed “THE NEEDLE'S EYE”. Neither delivered eye showed it. The all-zero RGB share was 60.31% on the left and 60.22% on the right. Two later brief interruptions started within primary capture windows. A second cold start reproduced the absent title and dark foreground, even though the later interruptions did not repeat after periodic screenshots were stopped. The cause remains uncertain.

In Chapter 1, the original images on both sides of the 193.432 s runtime screen sample and the screen itself showed the underwater W prompt. The final recorded submission was at 244.521 s, 0.479 s short of the planned duration. Swimming and reaching shore remain untested.
