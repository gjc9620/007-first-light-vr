# 宽银幕过场大屏 · Letterboxed scenes

第 11 节开场时，原画可以仍在播放有字幕的任务简报，而两个额外游戏相机已经看到了沙漠里的车。只看双眼是否都在实时更新，无法判断玩家是否错过简报。开发版 dev.briefing.2 提供按主画面上下黑边切换大屏的实验选项，默认关闭。

## 启用与恢复

退出游戏，打开 `Retail/mods/FirstLightSceneStereo.ini`，将下面两行设置放进已有的 `[rendering]` 节，保留其余设置。下次启动时生效。

```ini
[rendering]
compact_desktop=false
letterbox_theatre=true
```

- 适用于受支持的 16:9、8 位 SDR 主窗口。建议保留原始桌面窗口尺寸。HDR、非 16:9 和无法确认的交换链不启用此识别。
- 持续出现目标黑边时显示原版画面及其字幕。双目相机继续运行，恢复满幅画面后，等待新的一对眼图成功提交再自动切回。该功能不改变游戏音频设置。
- F9 切换手动大屏和自动模式。自动模式仍会检测黑边。在 XInput 手柄上双击 L3 或按 F8 回正大屏。若遇到可操作场景误判，退出游戏把 `letterbox_theatre` 设为 `false` 或删除这一行，随后重启。
- 没有黑边的影片、黑边大小不同的片段或很暗的镜头可能漏检。带相同黑边的可操作场景也可能显示大屏。该选项无法判断当前角色能否移动。

## 诊断

在 `Retail/ZKntSDK.log` 查找 `Letterbox theatre entered` 和 `Letterbox theatre released`。这两项记录的是显示模式选择。可再检查 `Native theatre companion displayed primary Present` 和随后恢复的 `liveSignal=1`、持续增加的 `acceptedPairs`，分别核实大屏回执和同帧双目的恢复。大屏期间的原生双目提交会暂时停止。

每次取样从已验证的主交换链异步读取 12 行，间隔至少 150 毫秒。每行比较 64 个位置，检查两端约 12% 的黑边、边缘内侧的可见内容和横向覆盖。至少两次独立采样确认宽银幕。启动时若首张样本命中，现有大屏最多额外保持 350 毫秒，等待第二张确认。满幅画面持续至少一秒后才恢复双目。全黑或难以判断的画面不会单独开启大屏。已确认宽银幕后，连续不明确的结果最多保留六秒，读回停止超过 650 毫秒则清除判定。采样内容仅用于当下判断，不写入文件。共享测光选项可以保持关闭。

64 张归档原画的静态核对中，45 张有目标形状的上下黑边，识别出 42 张。漏检包括两张第 10 节昏暗办公室和一张第 18 节海面。其他 19 张未误触发。这是小样本的单图判定结果，部分图片用于确定阈值。它不能代表整段剧情、控制权判定或实体头显体验。

## English

In development builds, set `letterbox_theatre=true` under the existing `[rendering]` section of `Retail/mods/FirstLightSceneStereo.ini` and restart the game. Use the original desktop size and a 16:9 SDR output. The option defaults to off. It lets sustained black bars at the top and bottom of the primary image trigger the theatre, so the original briefing and subtitles can remain visible while the two scene cameras see a different scene. A fresh submitted eye pair returns the headset to stereo once the bars clear.

F9 toggles between the theatre and automatic selection. Double-click L3 on one XInput controller or press F8 to place the theatre in front of you. The detector cannot distinguish gameplay with the same bars from a cinematic. It may miss unletterboxed or very dark scenes. If it switches at the wrong time, set `letterbox_theatre=false` and restart. The detector reads sparse SDR rows in memory and saves no images.
