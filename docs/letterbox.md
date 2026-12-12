# 过场大屏 · Cinematic theatre

第 11 节开场时，原画可以仍在播放有字幕的任务简报，而两个额外游戏相机已经看到了沙漠里的车。只看双眼是否都在实时更新，无法判断玩家是否错过简报。dev.openxr.2 通过主画面上下黑边识别这类过场。OpenXR 默认启用，SteamVR 默认关闭。

OpenXR 在新场景、光学设置或主画面交换链发生变化时，先保留大屏。至少连续三次确认全幅画面且持续 300 毫秒后可放行双目。启动时一直缺样或处于全黑画面，最多等待 1.8 秒。若已确认宽银幕画面，仍使用原有的过场结束条件。

dev.openxr.4 还会在黑底出现单个圆形取景窗口时保留原画。第 1 节开场用实际游戏验证了圆形取景后的恢复路径。规则每约 150 毫秒读取少量 8 位 SDR 像素，识别居于画面内部、边角为黑的小圆形区域。常规暗场、全黑、分屏和细长区域不会因这条规则切换模式。取景结束后的转场仍可能出现短暂的偏暗双目。此规则只在 OpenXR 模式生效。

dev.openxr.5 会在已确认的大屏中核验连续上下黑边及紧邻的画面内容。对话中一侧较暗时，仍可据此维持大屏。第 9 节 Retail 冷启动确认带字幕的镜头及随后有黑边的镜头在 181 秒观察窗内始终保留大屏。

dev.openxr.6 增加了对上下黑边内侧的核验。两条黑边仍需保持纯黑，两条相邻内容行均要可见，其中至少一条要有延伸至左右两侧的画面。此规则可在下缘较暗时建立大屏。归档的 64 张原画回放中，多识别出第 10 节办公室和第 18 节游艇各一张带黑边的镜头。19 张无目标黑边的样本均未触发新规则。归档样本的连续性仍需在真实场景中验证。

## 第 18 节的全屏对话

dev.openxr.8 会在游戏线程上检查已知对话对象的 `m_isShown` 标记。确认选项可见，且最近 350 毫秒内读到有效主画面时，使用原画大屏。读到隐藏、场景切换或超过 250 毫秒没有新确认时，旧标记失效。此检查不依赖文字语言或按键名称。没有找到兼容对象时，其他大屏规则仍生效。

另一条规则利用 OpenXR 已经读取的两行像素，识别上下错开的两个键盘图标。连续两次命中且间隔至少 110 毫秒，可从双目切回大屏。如果大屏已经在显示，第一次命中就会打断恢复双目的倒计时。确认图标消失后，正常全幅画面仍需稳定至少一秒才恢复双目。此检查无需增加 GPU 拷贝。

回放 1,324 张原画，按尺寸和 RGB 去重后有 710 张。两次游艇对话中的 6 张键盘选项画面全部命中，其余 704 张均未触发。将每张正例按 960、1280、1920、2560、3840 五种宽度等比采样也都命中。缩放回放无法验证游戏在其他分辨率下对界面的重新排版。

图标识别的第一版在第 18 节读回了一张包含两行回答和计时环的 1920 × 1080 OpenXR 大屏。按游戏内标记划定两段选项显示时间，在完全落入这两段的统计窗口中仍分别出现了 31 和 25 次双目提交。后台诊断记录的可见标记在两轮问答时均先于图标识别生效。本包加入了这条判断，最终切换时序仍需实机复测。普通字幕、手柄图标、改键和不同的 HUD 缩放仍可能需要手动按 F9。

## 启用与恢复

退出游戏，打开 `Retail/mods/FirstLightSceneStereo.ini`，将下面两行设置放进已有的 `[rendering]` 节，保留其余设置。下次启动时生效。

```ini
[rendering]
compact_desktop=false
letterbox_theatre=true
```

- 适用于受支持的 16:9、8 位 SDR 主窗口。建议保留原始桌面窗口尺寸。HDR、非 16:9 和无法确认的交换链不启用此识别。
- 持续出现目标黑边时显示原版画面及其字幕。双目相机继续运行，恢复满幅画面后，等待新的一对眼图成功提交再自动切回。该功能不改变游戏音频设置。
- F9 切换手动大屏和自动模式。自动模式仍会检测黑边。在 XInput 手柄上双击 L3 或按 F8 回正大屏。若遇到可操作场景误判，退出游戏把 `letterbox_theatre` 设为 `false`，随后重启。
- 没有黑边的影片、黑边大小不同的片段或很暗的镜头可能漏检。带相同黑边的可操作场景也可能显示大屏。该选项无法判断当前角色能否移动。

## 诊断

在 `Retail/ZKntSDK.log` 查找 `Letterbox theatre entered` 和 `Letterbox theatre released`。这两项记录的是显示模式选择。可再检查 `Native theatre companion displayed primary Present` 和随后恢复的 `liveSignal=1`、持续增加的 `acceptedPairs`，分别核实大屏回执和同帧双目的恢复。大屏期间的原生双目提交会暂时停止。

每次取样从已验证的主交换链异步读取 12 行，间隔至少 150 毫秒。每行比较 64 个位置，检查两端约 12% 的黑边、边缘内侧的可见内容和横向覆盖。至少两次独立采样确认宽银幕。启动时若首张样本命中，现有大屏最多额外保持 350 毫秒，等待第二张确认。满幅画面持续至少一秒后才恢复双目。全黑或难以判断的画面不会单独开启大屏。已确认宽银幕后，在缺少黑边边界证据且画面连续不明确时最多保留六秒。读回停止超过 650 毫秒则清除判定。采样内容仅用于当下判断，不写入文件。共享测光选项可以保持关闭。

64 张归档原画的静态核对中，45 张有目标形状的上下黑边，识别出 42 张。漏检包括两张第 10 节昏暗办公室和一张第 18 节海面。其他 19 张未误触发。这是小样本的单图判定结果，部分图片用于确定阈值。它不能代表整段剧情、控制权判定或实体头显体验。

## 第 11 节实测

[dev.briefing.2 源码](https://github.com/gjc9620/007-first-light-vr/tree/6f15f4fc8719c439c6e27e7cedc44c877cd7acb8) 在两个独立启动的 SteamVR Null 会话中保持了简报大屏，随后恢复双目。两次分别有 58 和 59 条原画显示回执。自动识别前分别提交了 3 对和 0 对眼图。最初几帧在实体头显中仍可能闪现。此前版本在简报期间提前放行过两次双目。

第二轮通过两次停车点主画面匹配和计时后眼图匹配。主屏 1920 × 1080、每眼 1500 × 1100，DLAA、高档路径追踪、无帧生成。开启本选项，30 秒内提交 1,921 对不同渲染帧的双目图像，平均每秒 64.03 对。1,920 个相邻提交间隔中位数为 15.477 毫秒，第 95 百分位为 17.811 毫秒，全部超过 120 Hz 对应的 8.33 毫秒预算。首次复测在计时前结束。两轮都未验证实体头显，未单独测量黑边检测的 GPU 成本。

同帧双眼仍有光照差异。另一组同步诊断中，备胎中心每眼 48 × 48 个像素都能与主屏和对侧眼的不透明深度匹配。眼图调色前的 RGB 全部为零，主屏仍能看到字样。此选项只调整显示时机，不修复材质或光照。

## English

In dev.openxr.8 the OpenXR path checks a reflected response visibility flag on known conversation handlers. The signal requires a valid primary sample within 350 ms. A hidden response, session change or 250 ms without confirmation clears that signal. The plugin can also recognize the staggered keyboard buttons seen in chapter 18 on two rows already copied for the primary image. Two hits at least 110 ms apart can restore the theatre. The normal full-screen release delay still applies after confirmed button detection.

The image check found all six known keyboard prompts among 710 distinct primary images from a 1,324-file collection. All six examples came from two runs of the yacht conversation. Five scaled widths per positive matched, including the original width. In-game UI reflow, controller buttons and remapped keys remain unverified.

An image-only prototype captured the actual 1920 × 1080 theatre layer with both answers and the countdown ring. Complete runtime intervals inside the two response windows still contained 31 and 25 projection submissions respectively. The game-side flag changed earlier in both cases. This build uses that signal as well. Final in-game transition timing still needs verification. Use F9 to keep the primary picture visible between prompts or during unrecognized dialogue.

In dev.openxr.2 the initial OpenXR handoff waits for three full-frame samples spanning at least 300 ms. Without conclusive evidence, the startup hold expires at 1.8 seconds. A confirmed briefing keeps its existing exit conditions.

In development builds, set `letterbox_theatre=true` under the existing `[rendering]` section of `Retail/mods/FirstLightSceneStereo.ini` and restart the game. Use the original desktop size and a 16:9 SDR output. OpenXR enables this by default. The SteamVR path defaults to off. It lets sustained black bars at the top and bottom of the primary image trigger the theatre, so the original briefing and subtitles can remain visible while the two scene cameras see a different scene. A fresh submitted eye pair returns the headset to stereo once the bars clear.

Development build dev.openxr.6 checks both opaque margins and their neighboring content rows. Either boundary can supply the horizontal detail needed to establish the theatre. A static replay of 64 archived primary images recovered two letterboxed shots, one in the chapter 10 office and one on the chapter 18 yacht. All 19 images without the target bar pattern stayed outside the new rule.

F9 toggles between the theatre and automatic selection. Double-click L3 on one XInput controller or press F8 to place the theatre in front of you. The detector cannot distinguish gameplay with the same bars from a cinematic. It may miss unletterboxed or very dark scenes. If it switches at the wrong time, set `letterbox_theatre=false` and restart. The detector reads sparse SDR rows in memory and saves no images.

Two runs of the chapter 11 briefing in the simulated headset each kept the theatre up from first detection to the return of gameplay. Before detection the two runs submitted three stereo pairs and zero pairs, respectively. One completed 30-second parked test averaged 64.03 unique stereo pairs per second. All 1,920 intervals exceeded the 120 Hz frame budget. Physical headset behavior and full campaign coverage remain unverified.
