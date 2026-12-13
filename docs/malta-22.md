# OpenXR .22 马耳他训练过场

[安装和控制](../README.md) · [本次打包源码](https://github.com/gjc9620/007-first-light-vr/tree/816a72aa6737363560d47db51a0c9dc35045aaf3) · [.21 逐章记录](survey-21.md) · [模拟手柄范围](input-21.md) · [English](#english)

**验证进度**　一次游戏复测中，开场的短暂双目没有重现，空提交与夜景偏亮仍在。遇到提前切换、夜景过亮或提示缺失，可按 **F9** 临时使用原画，再按一次恢复自动模式。

## 第 5 章出现了什么

从马耳他训练检查点单独进入的 .21 测试中，模拟运行时按 90 Hz 工作，每眼 3840 × 3552，主画面为 1920 × 1080 SDR。下表记录第 695 轮。秒数从首次记录到的提交起算。每次提交可能显示重复画面。

| 秒数 | 观察 |
| ---: | --- |
| 28.719 | 起始处连续 143 次空提交，持续约 1.59 秒。 |
| 30.308 | 恢复大屏，连续 18 次。 |
| 30.508 | 切入双目，连续 179 次，约 1.99 秒。前后原画仍是过场，未抓到这段短暂双目的眼图。 |
| 32.497 | 恢复大屏，连续 9,606 次。37.075 秒的实收大屏能看见天台人物。 |
| 139.230 | 开始持续双目。142.764 秒左右的实收眼图能辨认掩体和人物。附近原画是夜景，两眼中却亮如白昼。 |

日志中出现 `Intro startup expired without recent grid`。这表明启动等待结束时缺少近期合格的画面采样。单独保存的主画面与检测器内部采样走不同路径，无法证明检测器当时收到了哪张图。

## 识别变化

马耳他训练开始后的前 7 秒内，如果常规判断无法分类，新规则会检查轻微发亮的黑边、两条明暗分界、左右两侧和中间画面。两种采样网格需要相互印证。仍需至少两次宽银幕采样、相隔至少 110 毫秒才能显示大屏。首次始终缺少完整采样时，保留 1.8 秒超时。

两轮旧记录提供了 30 张和 39 张定时原画。前一轮因前台窗口改变而中止，只用于离线取样。每张图分别模拟两次间隔 150 毫秒的新采样。两轮各新增识别出同一个过场镜头中的一张图，其余 67 张均没有新增命中。这项回放没有模拟真实 GPU 读回时序，也不处理夜景曝光或空提交。

## .22 游戏复测

使用上述 ZIP 的场景插件和原有 .11 安装基线，另加载本地观察工具。第 710 轮从相同检查点独立进入，使用相同的模拟时钟和分辨率。独立存档、后台静音运行，结束后核对还原。共取得 39 张定时原画。没有操作角色。

| 观察项 | .21 第 695 轮 | .22 第 710 轮 |
| --- | ---: | ---: |
| 训练标题附近最长一段连续空提交 | 143 次，约 1.59 秒 | 128 次，约 1.42 秒 |
| 超时释放后到重新进入大屏的主画面 Present 序号差 | 82 | 2 |
| 持续双目开始前的短暂投影 | 179 次 | 0 次 |
| 实收天台大屏 | 37.075 秒 | 37.297 秒 |
| 过场后持续双目开始 | 139.230 秒 | 139.397 秒 |
| 实收掩体处的双眼 | 142.764 秒 | 142.986 秒 |

第 710 轮仍出现采样超时。第 29.130 秒开始有 128 次连续空提交。从第 30.553 秒开始连续收到 9,796 次大屏提交，随后连续 9,647 次双目投影。眼图能辨认角色和掩体。临近原画是夜景，眼图亮如白昼，未见原画中的任务提示。记录没有缺失的日志窗口。空提交指当次没有图层，无法由此推断实体头显上黑屏的时长。

本轮没有重现此前约两秒的提前双目。两版各列一轮，启动时序也有差别，无法保证其他启动都能避免提前切换。仍需复测跳过过场、实际移动和夜景曝光。两组原图均只保存在本机。

## 包和复测

- Windows x64 ZIP 含 53 个文件，其中 11 份为许可证。SHA-256 为 `df598a07bef0d8881879dbf4297d782f5d5b525e83ba8e4c0b384c5e4c1cebfe`。解压前可用 PowerShell 的 `Get-FileHash -Algorithm SHA256` 核对 ZIP。
- 39 项 CTest 全部通过，包括过场识别、前台输入、手柄回正和安装流程。回正检查使用模拟按钮和姿态。实体设备和 120 FPS 仍未验证通过。
- 从同一训练检查点冷启动，核对初始黑场、标题、天台、夜间对话和控制权交接。记录所有空提交和提前投影区间。核实实际大屏像素，随后检查左右眼中角色、掩体和地面是否能辨认。复测还要确认跳过过场后能恢复双目。

## English

This experimental build uses a more tolerant check for textured letterbox bars during the first seven seconds of the Malta training checkpoint. In .21, one run switched to stereo for about 1.99 seconds between film images. A timeout was logged. Replaying stored images offline identified two previously missed frames across two runs. The replay does not establish when GPU samples reach the live detector. One .22 in-game trial showed no early stereo submissions and switched to sustained stereo at 139.397 seconds. A burst of 128 empty submissions and excessively bright nighttime scenery remained. This was a single trial using a simulated headset. Press **F9** for the original screen if needed.
