# 菜单期间的双目开销

`dev.theatre.1` 可检查游戏在显示暂停页或配装轮时是否还在更新隐藏的双眼画面。默认保留相机，关闭检查。该功能只针对菜单阶段。正常关卡仍由两台独立的场景相机分别绘制左右眼。

## 对照验证

在 `Retail/mods/FirstLightSceneStereo.ini` 已有的 `[rendering]` 节内添加以下设置，保存后重启。保留原画的桌面窗口尺寸。

```ini
[rendering]
compact_desktop=false
measure_menu_cameras=true
park_menu_cameras=false
```

进入已经显示双目的关卡，打开暂停页或配装轮并保持约十秒，然后回到关卡。检查 `Retail/ZKntSDK.log`。

| 日志片段 | 含义 |
| --- | --- |
| `Menu camera sample` | 最近一次抽样。shown 是伴随程序确认显示的主画面序号，present 是插件观察到的当前主画面序号。renderer 和 eyes 是引擎渲染序号与两个眼目标的序号。缺失、未核实或无效数据不能用来计算帧率。 |
| `Menu ... verified` | 连续至少三秒、多次采样均确认主画面仍在显示且两个隐藏眼目标的渲染序号同步前进。首末序号相减不能直接得到中间绘制次数。 |
| `Releasing both hidden scene cameras` | 已启用释放选项，并通过了菜单、父相机和场景复核。 |
| `Both scene camera sources and texture destinations are ready` | 返回游戏后重新创建了两套相机。需再看新一代渲染基准、投影和 `acceptedPairs` 的增长情况，才能确认双目已经恢复。 |

如果需要比较释放相机的行为，将 `park_menu_cameras` 改为 `true` 后重启，重复同一段操作。该选项自动开启采样。两项均改回 `false` 即退出实验。两次使用相同的游戏存档点、画质、桌面尺寸、头显配置和分辨率，分别记录菜单帧时间、回到双目所需时间与关卡内[固定 30 秒双目提交](stereo-pacing.md)。菜单没有双眼提交，不能把菜单的桌面帧率算作游戏的双目帧率。

## 动作条件

- 只有角色和关卡就绪、已确认目标尺寸、自动切到暂停页或配装轮时才会抽样。单帧时间停止、剧情镜头、加载以及空白眼图触发的大屏不单独满足条件。
- 每 250 毫秒最多抽样一次。需要同一对独立眼目标、同一个大屏请求和同一代共享纹理。请求必须有有效心跳，已显示的主画面最多落后 12 次 Present。没有原生共享纹理回执时保持原行为。
- 左右眼必须属于当前两台自有相机，序号相同且与渲染器相差不超过一。每次有效抽样时，主画面、已显示大屏、渲染器和眼图序号都要前进。缺失、重复、中断或更换来源会重新计算连续区间。至少需要九次有效抽样，覆盖三秒以上。
- 只有开启释放选项且当前主相机仍是两个眼相机共同的父相机时，才调用现有的双眼实体清理流程。保持原版主画面和伴随程序运行。回到游戏后重新取得两个眼目标，按正常流程验证投影、渲染基准与画面。重新创建可能带来延迟。

## 已验证范围

模拟测试覆盖菜单切换、短暂暂停、无效或停滞的序号、相机与大屏更新、共享内存回执的更新和取消。历史配装轮样本在早期版本中出现过菜单可见但眼图序号仍前进的现象。当前开发版尚无游戏内连续菜单样本，未实测节省的 GPU 时间和恢复延迟。

## First-use shader work

The development plugin embeds the vertex and pixel programs for conversion, source sampling and shared exposure, plus the SDR reference downsample compute shader. The build uses the same HLSL, entry points, compiler flags and shader models as the previous runtime path. The verification target rebuilds the bytecode and checks every byte. The software WARP tests exercise the embedded path with separate left and right source images. Pipeline state creation, texture allocation, SteamVR initialization and the game’s own shaders still run on the host. A reduction in compilation work at first use does not establish a sustained FPS gain.
