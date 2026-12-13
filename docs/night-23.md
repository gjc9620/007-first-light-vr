# OpenXR .23 夜景补偿与交换链

[安装和控制](../README.md) · [.22 马耳他复测](malta-22.md) · [手动补偿记录](eye-lighting.md) · [English](#english)

## 使用

OpenXR 在第 5 章马耳他训练和第 13 章夜路的指定检查点自动检查曝光。从第 12 章进入夜路时，需要游戏已切换到同一个夜路检查点。补偿只影响双眼，不改变主画面、菜单或过场大屏。若不希望使用，退出游戏，在 `Retail/mods/FirstLightSceneStereo.ini` 已有的 `[rendering]` 节设置 `auto_night=false`。恢复自动模式时改成 `true`，同时关闭 `night_stereo` 并重新启动游戏。

**Ctrl + Shift + F5** 切换到手动控制。默认首次按下强制降低 2.25 EV，再按一次回到 0 EV，自动判断在本次进程内停止。已有 `night_stereo=true` 的安装仍从手动减光开始。看不清时按 **F9** 查看完整原画，随后再按一次恢复自动切换。

## 如何判断夜景

1. 复用已读回的 SDR 主画面采样行，按实际通道顺序和 sRGB 曲线解码。选择中央 52 × 26 个样点，检查线性亮度的中位数和第 80 百分位数。只接受已确认的全屏画面。
2. 使用现有的 16 × 16 双眼原色样本，要求两眼有同一原生渲染序号，主画面和眼样本来自同一次 SDK Present。检查相机、场景、双眼资源、光学配置和主画面来源。主画面的最终游戏生产序号不可查询，无法证明三个画面在同一模拟时刻完成。
3. 估计原有双眼测光的稳定增益，比较两个视野中央区域的亮度分布。两眼必须都有细节、差异合理，且都明显亮于原画。主画面和眼图的视野与采样密度不同，这一步只估算亮度差。两个相近的有效结果才会触发，平滑调整同一个系数，最多降低 2.25 EV。读数过期后回到原有曝光。切换相机、场景或大屏会重置测光。
4. 保留原来的两台相机、同帧要求和全尺寸眼图。没有增加 GPU 读回或复制原画到双眼。旧的 `reference_exposure` 路径在 OpenXR 中仍然禁用。

在 `Retail/ZKntSDK.log` 查看 `xrNightMatchedPresent` 和 `xrNightEV`。前者记录最近配对成功的主画面编号，后者是自动补偿的 EV 值。匹配成功也可能因画面条件不符而保持 0 EV。手动模式另看快捷键日志。补偿不会恢复缺失的材质、照明、字幕、任务提示，也不能修正第 8 章原生眼图三通道全零的区域。

## 交换链缓存

每次枚举 OpenXR 交换链图像时验证目标并创建渲染目标视图。每只眼使用自己实际取得的图像索引。菜单尺寸改变时排空旧命令并重建目标表。原有的像素转换、光学裁切、源图校验和跨队列同步仍然执行。

WARP 离线测试对两张目标图轮换传送 12 对画面。旧路径在传送时验证目标和创建视图各 24 次。预建路径在初始化时各执行 2 次，后续传送时均为零。计数来自独立测试副本，不能据此推算帧率。若驱动连续拒绝 GPU 栅栏信号且设备仍报告正常，退出时的资源回收行为尚未实测。

## English

Automatic night metering is limited to the Malta training and Pepper night drive checkpoints. It compares sparse, matching primary and eye samples, then smoothly attenuates both eyes together by up to 2.25 EV. Set `auto_night=false` under `[rendering]` to disable it. **Ctrl + Shift + F5** takes manual control until the game exits. **F9** shows the original screen. The cache builds render target views once per swapchain image. CPU call counts do not predict the resulting frame rate. Black geometry and missing HUD layers remain unresolved.
