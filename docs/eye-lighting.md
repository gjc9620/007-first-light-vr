# OpenXR 双眼照明核查

[返回安装说明](../README.md) · [逐关过场](cinematic-tests.md) · [辅助测光](reference-exposure.md) · [.19 林道与试走](checkpoints-19.md)

## 第 12、13 节夜景

[dev.openxr.14](https://github.com/gjc9620/007-first-light-vr/tree/e07db23a15d13b181f8e3db12a756cd4404bb250) 以相同插件分别运行两次第 12 节和两次第 13 节。每眼 3840 × 3552，模拟运行时 90 Hz，DLAA、高档路径追踪、关闭插帧。每次都保留旧的 `reference_exposure=true`，检查启动日志确认新版 OpenXR 跳过了该实验测光。通过 `night_stereo` 配置切换补偿。隔离桌面没有测试实体键盘组合键。

| 节 | 运行 | 补偿 | 首次双目 | 左 / 右线性亮度中位数 | 大屏 / 双目 / 空提交次数 |
| --- | --- | --- | --- | --- | --- |
| 12 | 570 | 0 EV | 77.553 秒 | 0.087607 / 0.087607 | 6,923 / 6,430 / 57 |
| 12 | 569 | −2.25 EV | 76.754 秒 | 0.019973 / 0.019926 | 6,850 / 6,493 / 58 |
| 13 | 567 | 0 EV | 58.588 秒 | 0.089191 / 0.089159 | 5,233 / 4,752 / 67 |
| 13 | 568 | −2.25 EV | 58.687 秒 | 0.020406 / 0.020406 | 5,226 / 3,595 / 56 |

时间相对模拟运行时记录的首次提交。各类提交包含重复显示，不能据此计算原生 FPS。四轮都正常退出，未出现设备丢失，已核对存档、显示设置和游戏音频恢复。没有由此确认旧版设备丢失的根因。

- **第 12 节**　定时原画覆盖办公室、黑场、车旁过场和夜路。运行时实际读回的大屏显示办公室人物。两轮在约 56 至 58 秒的黑场附近分别有 2 次、4 次空提交。首次转入双目后一直保持双目。
- **第 13 节**　大屏读回可见近距离车身，随后双目能看到街道、车流和路面。第 567 轮约 97.73 秒起依次出现 10 次空提交、3 次双目、2 次空提交和 15 次大屏，约 98.07 秒恢复双目。大屏回切与末次原生读回请求时间重叠，未确定原因。第 568 轮没有复现这次回切。
- **可见差异**　开启补偿后两眼中的天空和车辆明显变暗。路面仍比原画亮，部分材质、反射、任务提示和字幕仍与原画不同。请在回到正常照明时再次按 **Ctrl + Shift + F5** 关闭补偿。

亮度来自实际提交给软件运行时的 RGBA16F 双眼图。横纵坐标从索引 4 起每 8 个像素取一点，计算线性 Y = 0.2126 R + 0.7152 G + 0.0722 B，再对每张图取中位数。第 12 节约在启动观察后的第 151 秒请求读回，第 13 节约在第 101 秒。每次另取两对原始眼图，两眼渲染序号均一致。这些独立读回和投影层之间没有可核实的共同帧号。每轮关卡启动独立，交通和灯光可能不同，不能用中位数差值衡量色彩准确度。

## 第 8 节林道

**车身和路面仍有大面积黑块。经过这里时可按 F9 用大屏查看原画。** 在原始双眼纹理中，部分区域的红、绿、蓝三个通道全部为零。调高曝光无法从这里找回纹理。关闭整个游戏的路径追踪后仍有明显黑块。单独改动一只眼渲染目标的阴影属性也没有解决问题。玩家版保留原画质选项。

### 复测记录

在 Retail 1.4.0.0 的第 8 节林道入口冷启动四次，使用模拟 OpenXR 运行时和每眼 3840 × 3552 的推荐尺寸。全程保留 DLAA 和关闭插帧的配置。前两轮使用开发包 dev.openxr.13，后两轮使用以同一代码为基础的专用诊断版。表中数字是左右眼分别测得的 **RGB 全零像素百分比**。

| 运行 | 唯一测试改动 | 首次原生眼图 | OpenXR 收到的眼图 | 末次原生眼图 | 末次原图下方中央 |
| --- | --- | --- | --- | --- | --- |
| 561 | 路径追踪设为 0 | 62.83 / 62.79 | 62.074 / 61.949 | 57.09 / 56.88 | 79.86 / 80.20 |
| 562 | 路径追踪设为 2，最高档对照 | 71.85 / 71.97 | 72.478 / 72.609 | 74.26 / 74.02 | 99.91 / 99.91 |
| 564 | 最高档，仅将眼目标 0 的阴影属性置为关 | 73.25 / 73.28 | 73.482 / 73.520 | 72.03 / 71.66 | 100 / 100 |
| 565 | 最高档，仅将眼目标 1 的阴影属性置为关 | 66.82 / 66.88 | 66.825 / 66.876 | 74.09 / 73.86 | 100 / 100 |

原生图来自色调映射前的两个独立渲染目标。每一对都核对了渲染序号。OpenXR 图取自软件运行时收到的投影层，采样时间接近首次原生图，两次采集之间没有共同帧号。下方中央按从零开始的列 1050–2789、行 2150–3199 统计。车辆在移动，各次启动的机位略有不同，百分比不用于推算某个开关改善了多少。真实黑色物体也会计入，需结合主画面和眼图查看。

每轮在两次原生采集之间另取一份渲染记录。按完整名称统计，第 561 轮没有 `TracePathTracing`、`NRD - Denoise` 和 `DLSS RR Evaluate`，其余三轮各一次。四份记录里 `DeferredShadows`、`ResolveCSM`、`Shade Deferred` 各三次。第 564、565 轮读回确认了两个目标的 `m_bDrawShadows` 属性，且主目标保持开启。计数无法确定各步骤实际作用于哪个视图，也无法证明眼图已经移除了阴影。

另一轮因前台窗口变化在约 59 秒中止，已核验恢复，没有纳入上表。私测插件和游戏截图均不随仓库分发。

## English

**Chapters 12 and 13 on dev.openxr.14.** The table above compares the same plugin with manual night mode off and on. It reports the first projection time, median linear luminance of each submitted eye, and totals for quad, projection and empty submissions. The latter include repeated images. The darker offset reduced brightness in both eyes. The road still appeared too bright and some prompts, subtitles and reflections were missing. All four runs ignored the old experimental meter preference and exited normally. The shortcut was not exercised on a physical keyboard.

Chapter 12 kept the screen through the office scene and night-drive introduction apart from short gaps with no layer. In one Chapter 13 run, 15 quad submissions briefly interrupted stereo near the final diagnostic capture. This did not recur in the other run. The cause is unknown. These are software-runtime observations, with no physical headset or mission completion claim.

**Chapter 8 still has missing road and vehicle detail in stereo. Press F9 to use the original screen.** Each row shows the percentage of exact RGB zeros in the left and right images. The columns cover early native sources, the submitted projection layer, late native sources and a lower central crop of those late sources. The two eyes in each native capture have matching render serials. There is no shared serial across different capture methods.

Neither disabling path tracing nor swapping a per-target shadow property between eyes restored the missing color. The property readback succeeded, but the number of recorded shadow passes stayed the same. These moving scenes differ between launches. The measurements do not establish a cause or quantify a gain from lowering quality. No diagnostic toggles are shipped.
