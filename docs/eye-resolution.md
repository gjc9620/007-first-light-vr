# Headset-recommended eye resolution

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

Offline geometry tests covered 340 profiles and budget combinations with 43,520 sample points. Maximum projected error was 0.000263 source pixels. A software WARP test verified the two visible regions bit for bit with a fixed gain and with the production matched automatic meter. These inputs modeled the same source pixels. The game can still change visibility, effects near screen edges, temporal filtering or lighting when given a new camera aspect. Actual in-game allocation, rendering fidelity and performance remain unmeasured for this option.

A separate software replay used 25 previously captured HDR pairs from the game. Each pair started with fresh meter history. The gain from the original width with 192-pixel insets matched the fitted width exactly in all 25 R16 results. Switching from the old full-width grid to the new inset grid changed the gain by a median absolute 0.279 EV, with a maximum of 0.856 EV. Use the same metering area on both sides of a performance comparison. The replay uses identical stored scene pixels and cannot reveal changes caused by re-rendering the scene at the new aspect ratio.
