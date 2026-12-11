# Glacier camera and render-target probe

This optional developer module asks Glacier to spawn two cameras and two texture destinations. It helps identify where the engine writes an off-screen camera's color image in a GPU capture. The native stereo plugin uses a separate rendering path.

## Run a capture

1. Build with `-DFLVR_BUILD_ZKNT_PLUGINS=ON`. The `FirstLightCameraProbe` target produces a Windows x64 DLL. Use the matching ZKntSDK host from commit `e4af600`. The upstream project provides the host and loader. [ZKntSDK build artifacts](https://github.com/OrfeasZ/ZKntSDK/actions/workflows/build.yml)
2. With the game closed, copy `FirstLightCameraProbe.dll` into the SDK's `Retail/mods` directory. Enable the plugin in the SDK menu. Run the probe separately from the native stereo plugin so the extra off-screen camera work does not affect its performance measurements.
3. Load a mission and give the game window keyboard focus. Press **F10** to spawn the camera pair. Both cameras follow the active main camera with a lateral offset of ±0.032 game units and copy its vertical field of view.
4. Capture a frame with a D3D12 GPU debugger. Look in the SDK's `ZKntSDK.log` for `[FirstLightCameraProbe]`. A successful source binding produces a log message. The first passes whose render targets match 928 × 704 and 992 × 704 also produce log messages. These two diagnostic sizes identify candidates for inspection.
5. Inspect both target textures in a single game frame. Check the camera position, parallax at a foreground edge, opaque and transparent geometry, lighting and post-processing. Use the frame capture to trace the final color resource and its state. The log records only sizes and pass labels. Matching sizes can occur independently and observations may span different frames.
6. Press **F10** again to destroy the probe's entities. Scene cleanup also releases the entities. To uninstall, close the game and remove `Retail/mods/FirstLightCameraProbe.dll`.

## Version evidence

The 1.4.0.0 Retail archives contain the `ZRenderDestinationTextureEntity` factory with resource ID `015F065FF2E90F74`. Its property table includes unsigned 32-bit `m_nWidth` and `m_nHeight`. Multiple scene templates reference the factory. For this build the SDK pattern for `ZCameraManagerMain_GetActiveMainCamera` matches the executable once.

The probe uses the SDK's typed entity factory, property setter and `IRenderDestinationEntity::SetSource`. It observes render targets through `SPassExecution_ExecutePass`. Rendering has to be verified on a running game. The probe sends no textures to a headset.

This module is licensed under GPL-3.0-or-later. Pinned build dependencies and their license notices are listed in the project's CMake module.
