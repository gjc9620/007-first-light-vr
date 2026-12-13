# OpenXR 双眼照明核查

[返回安装说明](../README.md) · [逐关过场](cinematic-tests.md) · [辅助测光](reference-exposure.md)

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

**Chapter 8 still has missing road and vehicle detail in stereo. Press F9 to use the original screen.** Each row shows the percentage of exact RGB zeros in the left and right images. The columns cover early native sources, the submitted projection layer, late native sources and a lower central crop of those late sources. The two eyes in each native capture have matching render serials. There is no shared serial across different capture methods.

Neither disabling path tracing nor swapping a per-target shadow property between eyes restored the missing color. The property readback succeeded, but the number of recorded shadow passes stayed the same. These moving scenes differ between launches. The measurements do not establish a cause or quantify a gain from lowering quality. No diagnostic toggles are shipped.
