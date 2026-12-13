# OpenXR .21 章节标题

[中文安装](../README.md) · [English](#english) · [上一版的实测和时间戳](office-20.md) · [21 章入口记录](campaign-19.md)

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

## English

This build extends automatic theatre mode for the opening films of Chapter 6 (nightclub) and Chapter 20 (holding cells). The original screen carries a chapter title that was absent from both sampled eyes in .20. When an opening checkpoint is recognized, the mod can keep the original picture on the screen until the title fades, then resume same-frame stereo. Press **F9** to keep the original picture manually and press it again to return to automatic mode.

The detector uses two rows of the existing 16:9 SDR primary readback in OpenXR. It only extends an established opening film. If the title is skipped or missed, the screen can stay up for several extra seconds. The additional hold is bounded and cannot start a screen transition during established stereo play. HUD, subtitles, lighting and dark surfaces remain separate issues. Different languages and desktop aspect ratios need further testing.

Check the initial film, the title and the return to stereo. The log entries `Chapter title startup protected` and `Chapter title on original screen` record decisions. Verify the delivered image separately.
