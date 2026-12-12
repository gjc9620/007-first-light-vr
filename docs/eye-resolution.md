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
