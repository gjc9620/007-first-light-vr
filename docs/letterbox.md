# 过场大屏 · Cinematic theatre

第 11 节开场时，原画可以仍在播放有字幕的任务简报，而两个额外游戏相机已经看到了沙漠里的车。只看双眼是否都在实时更新，无法判断玩家是否错过简报。dev.openxr.2 通过主画面上下黑边识别这类过场。OpenXR 默认启用，SteamVR 默认关闭。

OpenXR 在新场景、光学设置或主画面交换链发生变化时，先保留大屏。通常至少连续三次确认全幅画面且持续 300 毫秒后可放行双目。普通启动最多等待 1.8 秒。dev.openxr.13 在连续两次有效取样都接近全黑时，将启动保护上限延长至 12 秒。每次 64 × 36 网格中最多允许 12 个采样点超过亮度码值 4。最近一次有效采样须在 350 毫秒以内。缺少读回时仍使用普通上限。若已确认宽银幕画面，仍使用原有的过场结束条件。

dev.openxr.19 会识别第 5 节马耳他训练开场。在这个检查点启动或重新初始化原画检测时，先让大屏保留最多 7 秒，避免片名附近的全幅镜头露出错误视角。光学配置、交换链、队列或尺寸变化可能重新计时。检测在本帧读回完成后判断是否超时。若一直没有合格的完整原画采样，1.8 秒后放弃这项保护。曾经收到完整采样时，允许的中断时间也从最后一份合格采样起算，最长 1.8 秒。连续近黑仍按原有的 12 秒上限处理。正式识别到宽银幕后继续用常规大屏逻辑。若该检查点直接进入游戏，切入双目可能多等约 6.7 秒。

dev.openxr.16 增加了一个例外。第 19 节冰岸结尾的快艇演出前，双眼曾短暂显示空旷的冰面。仅在游戏报告当前检查点是这段结尾、相机代次吻合且启动保护仍有效时，首次全幅确认才延长到 1.5 秒。若此时直接进入可操作画面，可能多等约 1.2 秒。缺失采样和持续黑场仍沿用原来的上限。识别到影片后按正常规则判断结束。

dev.openxr.4 还会在黑底出现单个圆形取景窗口时保留原画。第 1 节开场用实际游戏验证了圆形取景后的恢复路径。规则每约 150 毫秒读取少量 8 位 SDR 像素，识别居于画面内部、边角为黑的小圆形区域。常规暗场、全黑、分屏和细长区域不会因这条规则切换模式。取景结束后的转场仍可能出现短暂的偏暗双目。此规则只在 OpenXR 模式生效。

dev.openxr.5 会在已确认的大屏中核验连续上下黑边及紧邻的画面内容。对话中一侧较暗时，仍可据此维持大屏。第 9 节 Retail 冷启动确认带字幕的镜头及随后有黑边的镜头在 181 秒观察窗内始终保留大屏。

dev.openxr.6 增加了对上下黑边内侧的核验。两条黑边仍需保持纯黑，两条相邻内容行均要可见，其中至少一条要有延伸至左右两侧的画面。此规则可在下缘较暗时建立大屏。归档的 64 张原画回放中，多识别出第 10 节办公室和第 18 节游艇各一张带黑边的镜头。19 张无目标黑边的样本均未触发新规则。归档样本的连续性仍需在真实场景中验证。

## 第 18 节的全屏对话

dev.openxr.12 增加开场保护。插件必须依次识别圆形取景、连续宽银幕镜头和几乎全黑的主画面。随后仅在原有大屏仍生效、同一画面来源持续提供有效样本时延长保持。暗处零星的目标文字不会单独触发切换。足够明亮的全幅画面连续稳定约 1 秒后恢复双目。额外保护最多持续 90 秒，采样中断或场景变化会提前清除。未识别到开场顺序时仍沿用普通规则。

识别暗场时同时检查两套采样网格，要求上下边缘都有黑边、画面内部有可辨的亮部。保存图标例外仅适用于靠近右下角的两列采样点，还需在多行观察到图标，且内侧画面横跨两边。单侧受光、亮度过低或图标位置变化时仍可能漏检。

dev.openxr.10 在游戏线程读取当前检查点。仅当检查点是游艇对话的 `Buttercup_Cine_Start`、实体代次有效且读取前后引用一致时，才发出大屏信号。即使已预载下一节也能保留字幕。确认检查点改变或切换场景时立即清除信号。短暂读取失败时沿用上次确认的剩余时间，距上次确认超过 250 毫秒即失效。从 dev.openxr.11 起，进入大屏时要求最近 350 毫秒内采到有效主画面。之后只要同一主画面的身份和检查点都有效，就能容忍异步采样延迟。其他大屏规则独立生效，因此第 19 节的宽银幕片头仍可留在大屏。

在 SDK 日志里，`Yacht dialogue entered` 表示已识别这段对话。`Conversation responses hidden` 仅表示本轮回答结束。查看实际模式时请找 `Letterbox theatre`。未识别的场景可以用 **F9** 手动保持大屏。

dev.openxr.8 会在游戏线程上检查已知对话对象的 `m_isShown` 标记。确认选项可见，且最近 350 毫秒内读到有效主画面时，使用原画大屏。读到隐藏、场景切换或超过 250 毫秒没有新确认时，旧标记失效。此检查不依赖文字语言或按键名称。没有找到兼容对象时，其他大屏规则仍生效。

另一条规则利用 OpenXR 已经读取的两行像素，识别上下错开的两个键盘图标。连续两次命中且间隔至少 110 毫秒，可从双目切回大屏。如果大屏已经在显示，第一次命中就会打断恢复双目的倒计时。确认图标消失后，正常全幅画面仍需稳定至少一秒才恢复双目。此检查无需增加 GPU 拷贝。

回放 1,324 张原画，按尺寸和 RGB 去重后有 710 张。两次游艇对话中的 6 张键盘选项画面全部命中，其余 704 张均未触发。将每张正例按 960、1280、1920、2560、3840 五种宽度等比采样也都命中。缩放回放无法验证游戏在其他分辨率下对界面的重新排版。

### 游艇复测

使用 [dev.openxr.8 打包源码](https://github.com/gjc9620/007-first-light-vr/tree/b696c0d2719a261e0853ca7b9367f388cf9ac7f1) 在 Retail 游戏中冷启动第 18 节。90 Hz 软件运行时建议每眼 3840 × 3552。独立观察程序每约 50 毫秒检查对话状态。只统计完全落在各组选项显示时段内的运行时窗口，计数包括重复提交。

| 版本与回答轮次 | 统计时长 | 大屏 | 双目 | 空帧 |
| --- | ---: | ---: | ---: | ---: |
| 仅识别图标，第一轮 | 14.09 秒 | 1,232 | 31 | 5 |
| 仅识别图标，第二轮 | 15.09 秒 | 1,328 | 25 | 5 |
| 打包版，第一轮 | 14.09 秒 | 1,268 | 0 | 0 |
| 打包版，第二轮 | 14.09 秒 | 1,268 | 0 | 0 |

打包版第一轮在黑边消失后继续显示大屏。读回的 1920 × 1080 OpenXR 大屏图层中有两行中文回答、键盘图标和倒计时。第二轮在插件报告选项可见的同一次 Present 切回大屏，比确认键盘图标早 10 次 Present。

第二轮开始时的跨界窗口长 1.011 秒，约 0.575 秒时观察到选项出现。窗口内共 52 次双目、34 次大屏和 5 次空帧。窗口汇总无法确定每个空帧与图标出现的先后。两轮结束后均恢复双目。测试在第 140 秒因桌面输入退出，已核验恢复。普通字幕、手柄图标、改键和不同 HUD 缩放仍可能需要手动按 F9。实体头显表现和整章通关待测。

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

每次取样从已验证的主交换链异步读取 12 行，间隔至少 150 毫秒。每行比较 64 个位置，检查两端约 12% 的黑边、边缘内侧的可见内容和横向覆盖。至少两次独立采样确认宽银幕。启动时若首张样本命中，现有大屏最多额外保持 350 毫秒，等待第二张确认。满幅画面持续至少一秒后才恢复双目。全黑或难以判断的画面不会单独开启大屏。除上述开场保护外，已确认宽银幕后，在缺少黑边边界证据且画面连续不明确时最多保留六秒。读回停止超过 650 毫秒则清除判定。采样内容仅用于当下判断，不写入文件。共享测光选项可以保持关闭。

64 张归档原画的静态核对中，45 张有目标形状的上下黑边，识别出 42 张。漏检包括两张第 10 节昏暗办公室和一张第 18 节海面。其他 19 张未误触发。这是小样本的单图判定结果，部分图片用于确定阈值。它不能代表整段剧情、控制权判定或实体头显体验。

## 第 11 节实测

[dev.briefing.2 源码](https://github.com/gjc9620/007-first-light-vr/tree/6f15f4fc8719c439c6e27e7cedc44c877cd7acb8) 在两个独立启动的 SteamVR Null 会话中保持了简报大屏，随后恢复双目。两次分别有 58 和 59 条原画显示回执。自动识别前分别提交了 3 对和 0 对眼图。最初几帧在实体头显中仍可能闪现。此前版本在简报期间提前放行过两次双目。

第二轮通过两次停车点主画面匹配和计时后眼图匹配。主屏 1920 × 1080、每眼 1500 × 1100，DLAA、高档路径追踪、无帧生成。开启本选项，30 秒内提交 1,921 对不同渲染帧的双目图像，平均每秒 64.03 对。1,920 个相邻提交间隔中位数为 15.477 毫秒，第 95 百分位为 17.811 毫秒，全部超过 120 Hz 对应的 8.33 毫秒预算。首次复测在计时前结束。两轮都未验证实体头显，未单独测量黑边检测的 GPU 成本。

同帧双眼仍有光照差异。另一组同步诊断中，备胎中心每眼 48 × 48 个像素都能与主屏和对侧眼的不透明深度匹配。眼图调色前的 RGB 全部为零，主屏仍能看到字样。此选项只调整显示时机，不修复材质或光照。

第 16 节的档案地图下方很暗。dev.openxr.13 在已经确认过场时，可以用明亮的上缘、多处微亮的下缘和可见的中央画面延续大屏。单凭这组信号不会把游戏切入大屏。

## English

Version dev.openxr.13 can also keep an established dossier shot in theatre when the upper edge is bright, the lower edge has dim but visible detail and the centre remains lit. This check cannot start a new hold.

In dev.openxr.12, a round view followed by a confirmed widescreen film and a near-black fade can extend an existing theatre hold. Continued fresh samples are required. A sustained, sufficiently bright full frame restores stereo after about one second. The extension expires after 90 seconds at most. A source change or missing samples clear it. Dark shots need agreement between both sample grids. The save indicator exception covers only two columns near the lower right and requires several bright marks and a well-lit picture inside both edges.

Starting with dev.openxr.10, the game thread checks the current checkpoint for `Buttercup_Cine_Start`. A valid slot generation and a stable reference identify the yacht dialogue even while the next mission is preloaded. A confirmed checkpoint change or scene change clears the signal immediately. A failed read cannot create a hold or extend it past 250 ms from the last positive sample. As of dev.openxr.11, entering the hold requires a primary picture sampled within 350 ms. A delayed readback on the same primary can no longer cancel a fresh checkpoint hold. The other theatre rules, including the widescreen intro to Chapter 19, remain independent.

Look for `Yacht dialogue entered` in the log. A `Conversation responses hidden` entry only ends the current prompt. Check `Letterbox theatre` for actual mode changes. **F9** lets you hold the original picture manually.

In dev.openxr.8 the OpenXR path checks a reflected response visibility flag on known conversation handlers. The signal requires a valid primary sample within 350 ms. A hidden response, session change or 250 ms without confirmation clears that signal. The plugin can also recognize the staggered keyboard buttons seen in chapter 18 on two rows already copied for the primary image. Two hits at least 110 ms apart can restore the theatre. The normal full-screen release delay still applies after confirmed button detection.

The image check found all six known keyboard prompts among 710 distinct primary images from a 1,324-file collection. All six examples came from two runs of the yacht conversation. Five scaled widths per positive matched, including the original width. In-game UI reflow, controller buttons and remapped keys remain unverified.

The image-only prototype submitted 31 and 25 projections in complete runtime intervals inside the two response windows. In the [packaged dev.openxr.8 build](https://github.com/gjc9620/007-first-light-vr/tree/b696c0d2719a261e0853ca7b9367f388cf9ac7f1), each prompt had 14.09 seconds of complete intervals containing 1,268 theatre submissions, zero projections and zero empty frames. A 1920 × 1080 layer read back from the 90 Hz simulated OpenXR runtime contained both answers and the countdown ring. The real game resumed stereo after each prompt.

The separate 1.011-second interval straddling the start of the second prompt contained 52 projections, 34 quads and five empty frames. Visibility was first sampled about 0.575 seconds into that interval. Aggregate counts cannot resolve individual frame order. Desktop input ended the test after both prompts at 140 seconds. Restoration was verified. Use F9 to keep the original picture visible between prompts or during unrecognized dialogue.

Version dev.openxr.19 guards the first seven seconds of primary detection at the Malta training intro in Chapter 5. A change of optics, swap chain, queue or dimensions can restart detection. The detector checks for a missing readback after processing the current frame. It allows at most 1.8 seconds without a valid full grid, measured from startup or the last valid capture. The 12-second bound for confirmed near-black transitions and the normal rules for a confirmed film still apply. Direct gameplay here can take about 6.7 seconds longer to appear in stereo.

In dev.openxr.16, only the verified ice-shore finale checkpoint in Chapter 19 requests 1.5 seconds of continuous full-frame samples during the initial OpenXR handoff. This covers a short view of empty ice before the boat film. Direct gameplay at that checkpoint can take about 1.2 seconds longer to enter stereo. The existing deadlines for missing samples and dark transitions still apply.

Starting with dev.openxr.13, two consecutive near-black aperture samples can extend the initial OpenXR hold to at most 12 seconds from scene start. At most 12 out of 2,304 cells may exceed brightness code 4. Readbacks must stay fresh within 350 ms. A normal full-frame run releases the hold. Missing readbacks keep the original 1.8 second limit.

In dev.openxr.2 the initial OpenXR handoff waits for three full-frame samples spanning at least 300 ms. Without conclusive evidence, the startup hold expires at 1.8 seconds. A confirmed briefing keeps its existing exit conditions.

In development builds, set `letterbox_theatre=true` under the existing `[rendering]` section of `Retail/mods/FirstLightSceneStereo.ini` and restart the game. Use the original desktop size and a 16:9 SDR output. OpenXR enables this by default. The SteamVR path defaults to off. It lets sustained black bars at the top and bottom of the primary image trigger the theatre, so the original briefing and subtitles can remain visible while the two scene cameras see a different scene. A fresh submitted eye pair returns the headset to stereo once the bars clear.

Development build dev.openxr.6 checks both opaque margins and their neighboring content rows. Either boundary can supply the horizontal detail needed to establish the theatre. A static replay of 64 archived primary images recovered two letterboxed shots, one in the chapter 10 office and one on the chapter 18 yacht. All 19 images without the target bar pattern stayed outside the new rule.

F9 toggles between the theatre and automatic selection. Double-click L3 on one XInput controller or press F8 to place the theatre in front of you. The detector cannot distinguish gameplay with the same bars from a cinematic. It may miss unletterboxed or very dark scenes. If it switches at the wrong time, set `letterbox_theatre=false` and restart. The detector reads sparse SDR rows in memory and saves no images.

Two runs of the chapter 11 briefing in the simulated headset each kept the theatre up from first detection to the return of gameplay. Before detection the two runs submitted three stereo pairs and zero pairs, respectively. One completed 30-second parked test averaged 64.03 unique stereo pairs per second. All 1,920 intervals exceeded the 120 Hz frame budget. Physical headset behavior and full campaign coverage remain unverified.
