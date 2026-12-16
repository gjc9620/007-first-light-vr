# SteamVR eye resolution in earlier builds

For OpenXR in build .28, use the [current resolution settings](setup-en.md#choose-the-eye-resolution). The measurements below describe the earlier SteamVR implementation.

The ZKntSDK menu **VR eye resolution** offers **Balanced (960 x 704)** and **Headset recommendation**. Balanced is the default. The recommended mode gives the game two larger render targets. Its cost grows with the number of pixels the game must shade in each eye.

The choice is saved alongside the plugin in `Retail/mods/FirstLightSceneStereo.ini`. You can select the recommended mode before launching the game with these lines.

```ini
[rendering]
headset_density=true
```

Set `headset_density=false` for Balanced. When you change modes during gameplay, the theatre carries the desktop image while the plugin rebuilds the cameras and verifies the two new sources.

## Sizing and validation

SteamVR supplies an eye resolution matched to each headset’s distortion and projection. The plugin enlarges the game’s camera image enough to cover that resolution inside both eyes’ submitted UV bounds. It preserves the existing 15:11 projection and camera poses. For the recorded Null profile, each 960×704 Balanced source contributes about 704×704 pixels inside its lens crop. In the real Iceland tent scene the recommended source was 1500×1100 per eye, contributing about 1100×1100 pixels inside the same crop. The source pixel count increases by 2.44×. [Valve render-target sizing](https://github.com/ValveSoftware/openvr/wiki/IVRSystem::GetRecommendedRenderTargetSize)

The upper limit for this aspect ratio is 2880×2112 per eye. The plugin samples the current process’s local GPU memory budget at the beginning of the stereo session. It leaves 256 MiB in reserve and allows 128 bytes per source-pixel position for the two offscreen cameras, three pairs of compositor textures, and transient renderer work. The allowance is conservative and is kept for the plugin lifetime to prevent allocations from triggering their own resize. If the query fails, the sizing policy uses the Balanced limit. [Microsoft DXGI memory-budget query](https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_4/nf-dxgi1_4-idxgiadapter3-queryvideomemoryinfo)

A revised recommendation must remain stable across game updates for 750 ms before both camera entities are replaced. At Present the plugin verifies two distinct current camera destinations and two GPU resources with the requested size and packed HDR format. Submission retains the engine’s stereo render epoch check, both camera source checks, the optical profile check, and the two-epoch delay following a camera pose change. A failed creation, absent matching pair for 480 advancing gameplay updates, or a permanent stream failure at the larger setting restores Balanced. Choosing Balanced and then Headset recommendation allows a retry.

The offline tests reproduced the Null optical crop, checked 486 asymmetric and canted headset rays, exercised sizing limits and failed-allocation recovery, and read back all 9,900,000 RGB components of two independent synthetic 1500×1100 eyes through the production exposure and color code. Maximum linear error was 0.000320. A separate readback of the real mission pair tested 9,900,000 RGB components with a maximum linear error of 0.000488222. Both eyes inherit the active game destination’s reflected scene-detail switches. Physical headset refresh and equivalence to desktop temporal anti-aliasing and denoising remain unverified.


## Optical fit

**开发版可选功能**　在现有的 `[rendering]` 节启用 `headset_density=true` 和 `fit_eye_bounds=true` 后重启游戏。此选项只改变模组创建的两个眼目标，游戏桌面仍维持原大小。两眼需要的光学视场取并集，只去掉两边同样多的完整像素。每个裁去的方向保留约 8 像素或更多边缘，尺寸按 4 像素对齐。无法确认投影一致时使用标准尺寸。

The default remains `fit_eye_bounds=false`. To compare the same scene at equal eye sampling density, keep these settings for the baseline, then change only `fit_eye_bounds` to `true` and restart.

```ini
[rendering]
compact_desktop=false
headset_density=true
fit_eye_bounds=false
match_eye_meter=true
reference_exposure=false
frame_timing=true
```

Use [fixed-window timing](stereo-pacing.md) in both runs. The matched meter places the original exposure grid on the same scene rays in both configurations. A fitted target enables this behaviour automatically, including if the game requests the full-size fallback. Existing installs with both settings off use their original exposure grid. The optional SDR reference estimator is separate and can still produce different results at different source extents.

The Valve Null profile in the previous run submitted horizontal bounds of approximately 0.133333 to 0.866667 from a 1500 × 1100 eye texture. The new plan requests 1116 × 1100, preserving the central 1100 × 1100 and eight guard pixels at each side. It removes 25.6% of the two source rasters, or 844,800 pixel positions per pair. The camera projection and compositor UVs are both recalculated. The game receives the smaller target size before drawing. This does not reduce the dimensions of the desktop window.

A fit rejected during target creation, size verification, camera setup or stream startup falls back to the full recommended source first. The original Balanced recovery remains available if that fails too. Toggle Balanced and then Headset recommendation to allow another attempt.

Offline geometry tests covered 340 profiles and budget combinations with 43,520 sample points. Maximum projected error was 0.000263 source pixels. A software WARP test verified the two visible regions bit for bit with a fixed gain and with the production matched automatic meter. These inputs modeled the same source pixels. The game can still change visibility, effects near screen edges, temporal filtering or lighting when given a new camera aspect. The chapter 11 test below checks the allocated resources and submission rate on one simulated display.

A separate software replay used 25 previously captured HDR pairs from the game. Each pair started with fresh meter history. The gain from the original width with 192-pixel insets matched the fitted width exactly in all 25 R16 results. Switching from the old full-width grid to the new inset grid changed the gain by a median absolute 0.279 EV, with a maximum of 0.856 EV. Use the same metering area on both sides of a performance comparison. The replay uses identical stored scene pixels and cannot reveal changes caused by re-rendering the scene at the new aspect ratio.

## Chapter 11 parked vehicle

**开发版实测**　同一帧的独立双眼图在 SteamVR Null 中完成了 1,841 次成对提交。裁边后 30 秒平均 61.37 对/秒，完整宽度为 59.73 对/秒。两轮的每个相邻间隔都超过 120 Hz 对应的时间预算。这里统计应用提交。实体头显还需要另测。

The test used the [dev.theatre.2 build](https://github.com/gjc9620/007-first-light-vr/tree/9d811e8ac7ed3006f84ac14aec7ba452c64a6b84). The real game ran at 1920 × 1080 on an RTX 5090 D, using native DLAA, High path tracing, higher simulation quality and no frame generation. SteamVR used a simulated 120 Hz headset. The two physical image resources were distinct. Each had a 90° vertical field of view and the simulated eye centres were 63 mm apart.

The measurement began after two primary images taken 2.985 seconds apart matched the parked Defender, roadside and ridge, with a stable camera generation and increasing submission counts. The primary image and stereo source captures were outside the [30-second timing window](stereo-pacing.md). The performance measurements in the older [compact window test](desktop-window.md) used different desktop sizes and builds.

A second completed run used the full source width. Both runs loaded the same development binaries and used the same metering area. The full-width run repeated the parked-image check at a separation of 2.781 seconds. An intervening attempt ended before the 30-second trace was complete and is excluded from the measurements.

| Application measurement | Fitted sources | Full sources |
| --- | ---: | ---: |
| Per-eye resource | 1116 × 1100 | 1500 × 1100 |
| Visible region per eye | 1100 × 1100 | 1100 × 1100 |
| Accepted pairs / unique engine epochs | 1841 / 1841 | 1792 / 1792 |
| Unique source pairs per second | 61.37 | 59.73 |
| Interval median / P95 / P99 | 16.15 / 18.89 / 20.69 ms | 16.58 / 19.14 / 20.74 ms |
| Maximum interval | 27.98 ms | 25.22 ms |
| Intervals over 1/120 s | 1840 of 1840 | 1791 of 1791 |
| Trace records lost / submit errors / skips | 0 / 0 / 0 | 0 / 0 / 0 |

The engine eye epoch, game update counter and Present counter advanced by one at every step in both traces. Additional heartbeat counts over overlapping windows of about 32 seconds measured 61.19 and 59.70 pairs/s with no stamp mismatches. The 1,840 and 1,791 matched GPU samples had respective medians of 0.054 and 0.057 ms for source checks, exposure and conversion combined. These timestamps exclude the game’s main and per-eye scene rendering. CPU medians from the draw callback to the return of both submissions were 1.073 and 1.084 ms. These stages can overlap.

The fitted source had 25.6% fewer pixels. The observed mean submission rate was 2.73% higher, but the maximum interval was longer. One independent cold launch per setting cannot establish a consistent improvement. Optical fit remains opt-in.

### Image limitations

The fitted post-measurement eye capture showed horizontal displacement ranging from zero on distant features to eight pixels on closer ones across 17 bidirectional block matches in previews scaled to 640 pixels wide. All 17 had zero vertical displacement. This sample cannot establish alignment across all viewing directions or scenes.

The spare wheel had detail in the primary image, but the central 48 × 48 pixels of the spare wheel were exactly zero in RGB in both linear HDR source textures before exposure. The full-width run and two earlier full-width source pairs showed the same loss before colour conversion. Exposure adjustments alone cannot restore missing source values. The upper sky also showed a bright warm spot. Press **F9** for the original game image, including subtitles during mission briefings.
