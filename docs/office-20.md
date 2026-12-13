# 第 12 章办公室开场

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

## English

The .20 OpenXR build adds a short startup hold at the Chapter 12 office checkpoint. With a supported 16:9 SDR primary and fresh samples, apparently full-screen images cannot end this additional hold before the current primary reaches three seconds. Confirmed letterbox footage and the existing black-transition rules can keep the screen longer. Missing full-grid samples have a separate 1.8-second timeout. Once full-screen gameplay is confirmed and released, changing optics within that live session will not arm this office hold again.

One .19 run submitted three early projections during office dialogue. Three further short runs did not repeat it. Check both the office dialogue and the subsequent drive. The log entry `Office intro startup protected` confirms activation only. Use **F9** for the original screen when text or scene detail is missing.
