# 双眼逐帧计时

本功能只在开发版提供。启动计时前，模组不采集连续的 GPU 时间戳。无需更改窗口、鼠标、画质或 SteamVR 设置。

## 记录一次固定的 30 秒

1. 退出游戏，使用包含计时功能的开发构建。在 `Retail/mods/FirstLightSceneStereo.ini` 现有的 `[rendering]` 节加入 `frame_timing=true`。没有这个节时才添加节标题。重启游戏。
2. 进入可玩的关卡，等双目稳定后，在游戏窗口位于前台时按一次 **Ctrl + Shift + F6**。随后在同一地点或同一路线保持 30 秒。第二次按键不会重置正在记录的窗口。计时过程中进入菜单、卡顿和退回大屏都占用窗口时间。
3. 输出位于 `%LOCALAPPDATA%\FirstLightVR\timings\pairs-*.tsv`。每份文件只含相对系统时钟的时间戳、分辨率、代次、帧号和阶段信息。运行时在内存里预留 49,152 条记录，到期后后台线程将数据写入临时文件，成功后才改名为 TSV。退出过早的记录标为不完整。状态日志中的 `pacingTrace` 显示录制进度，`gpuMarkers=0` 表示该会话没有 GPU 计时数据。
4. 在解压目录用 Python 3.9 或更新版本分析最新一次记录。Python 仅用于阅读报告。实际游戏和采集都不依赖 Python。

```powershell
$dir = Join-Path $env:LOCALAPPDATA 'FirstLightVR\timings'
$recent = Get-ChildItem -LiteralPath $dir -Filter 'pairs-*.tsv' | Sort-Object LastWriteTime -Descending | Select-Object -First 1
py -3 -B .\scripts\analyze-pacing.py $recent.FullName
py -3 -B .\scripts\analyze-pacing.py $recent.FullName --json
```

测试完毕后删除该设置或改为 `false` 并重启游戏。测试时请同时记录场景、画质、是否开启帧生成、桌面分辨率、双眼源尺寸、头显型号、刷新率及实际使用的运行时。对比两个构建时保持这些条件一致。

## 怎样看结果

| 指标 | 含义 |
| --- | --- |
| `accepted_pairs_per_second` | 完整窗口每秒成功提交的新眼对。OpenXR 记录成功提交的双目投影，SteamVR 记录两眼均成功的 Submit。两者都核对提交代次及光学配置。 |
| `unique_source_pairs_per_second` | 按同代次左右眼共同的原生渲染序号去重。 |
| `desktop_present` | 固定窗口内的游戏 Present 调用次数、速率和间隔。手动按 F9 进入大屏后也可测量。早期追踪文件没有这类事件。 |
| `accepted_intervals` | 相邻成功眼对的实际间隔，含 P50、P95、P99、最大值、严格超过 1/120 秒的次数和最长连续超时次数。窗口首尾的空档单列。 |
| `mean_rate_reached_120` | 固定时间内平均提交率是否至少为 120 对/秒。 |
| `stable_application_120` | 严格的应用层判据。窗口必须完整，唯一源速率达标，首尾空档和逐对间隔不能超过预算，不能有记录缺失、重号、错误、换代、切换分辨率或大屏回退。精确边界按整数纳秒判断，系统时钟量化和调度抖动可能使接近 120 Hz 的结果超限。 |
| `positive_nonunit_steps` | 前后渲染序号、游戏更新计数或 Present 序号的正向跳变次数。它们反映被跳过的中间编号，可能发生在供给速率高于提交速率时。 |

## 时间戳的范围

- `offered` 使用 CPU 单调时钟。覆盖 SDK 的 OnDraw2D 回调入口到尝试入队、取得锁、开始录制转换命令，直至命令提交和信号排队返回。这里不含回调入口之前的游戏渲染。
- `accepted` 同样使用 CPU 单调时钟。记录转换入队、等待帧或姿态、投影提交。OpenXR 的 `wait_get_poses` 是沿用的字段名，覆盖 `Session::begin`，包括 `xrWaitFrame`、`xrBeginFrame` 和视图定位。`both_submits` 覆盖选定眼图的队列同步、交换链复制调用和 `xrEndFrame`。SteamVR 对应 `WaitGetPoses` 和两次眼图提交，结束时间取自第二眼返回处。SteamVR 工作线程可能在等待姿态时改选更新的一对，因此一些阶段存在重叠。
- `gpu` 的五个标记都来自原生眼队列。各段对应进入采样与内容检查、原有双眼曝光、可选 SDR 测光、颜色转换及恢复源布局。可选测光关闭时对应区间只含标记开销。主画面的独立队列工作和等待在首个标记之前。相邻转换之间还包含其他 GPU 工作、队列等待和空闲。只能在同一时钟域内相减。GPU 标记本身会带来开销。
- CPU 仅在槽位原有信号已完成后读回 GPU 标记。窗口尾部尚未回读的数据不会延长统计窗口。不要把前后阶段的百分位数直接相加。
- 当前记录无法证明实体头显每次都显示了新画面。头显扫描输出、合成器丢帧和重投影还需另行测量。旧版约两秒一次的心跳可以用 `measure-stereo.ps1` 估算平均速率，无法还原逐对间隔。

## Dream Air 分辨率下的实际计时

第 11 节停车点的 30 秒 OpenXR 记录使用 RTX 5090 D、每眼 3840 × 3552、DLAA、高路径追踪、关闭帧生成。dev.openxr.4 提交了 1,426 对新眼图。游戏 Present 间隔中位数为 **20.95 毫秒**。有 1,424 对匹配到 GPU 标记，其中模组在原生眼队列上的内容检查、曝光、眼图转换及恢复资源布局合计 **P50 0.176 毫秒，P95 0.181 毫秒**。眼图转换单项中位数 0.129 毫秒。这些 GPU 标记位于游戏渲染之后。相邻标记之间包含游戏绘制、其他队列活动和空闲，当前轨迹无法给每个游戏渲染阶段归因。

dev.openxr.5 在第 14 节行政楼层的静止机位维持相同的眼图尺寸和图形设置。30 秒内取得 1,160 对新眼图，平均 38.67 对/秒。游戏 Present 间隔中位数为 25.817 毫秒。28 个有效的进程 GPU 计数区间给出 3D 引擎占用中位数 92.06%，P95 92.67%。该场景的模组 GPU 标记段中位数为 0.157 毫秒，位于原生眼源生成之后。这里记录了双目阶段的完整窗口，同机位大屏计时待测。[Windows GPU 引擎计数口径](https://devblogs.microsoft.com/directx/gpus-in-the-task-manager/)

## 离线复核

`FirstLightVR-FrameTraceTest --synthetic <新目录>` 会在真实的 30 秒窗口内写出一组**合成时间戳**，用来核对整条记录与分析流程。这组数据刻意交替使用约 5 和 11.67 毫秒的间隔。总数是 3,600 对，平均达到 120 对/秒，但持续判据必须失败。这个测试无需游戏或头显，不能用于报告游戏性能。
