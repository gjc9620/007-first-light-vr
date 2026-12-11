# Windows setup

**0.1.0-preview.4 provides a SteamVR theatre for 007 First Light.** Menus, cutscenes and missions appear on a virtual screen. The game uses its original controls. Live same-tick gameplay stereo and Ultra at 120 new eye pairs per second remain in development.

## Install the theatre

1. Prepare Windows 10 version 1903 or later, SteamVR and a tracked headset. Run the game in SDR in a window or borderless window.
2. Extract the complete Windows x64 ZIP to its own folder. Keep `bin/FirstLightVR.exe` and `bin/openvr_api.dll` together.
3. Start SteamVR and the game, then run `bin/FirstLightVR.exe`. Wait for valid headset tracking and a game frame. The companion places a 3.2 m screen about 2.4 m ahead. Look towards the desired position and press **F8** to recenter.
4. Minimize the game to hide the screen. Restoring the window resumes capture. Press **Ctrl+C** in the companion console to exit. Remove the extracted directory to uninstall.

## Upgrade an older native preview

Exit the game. If you previously installed `Retail/mods/FirstLightNativeStereo.dll`, remove it or replace it with the same-named compatibility module under `integrations/zknt/mods/` in preview.4. This module reads the executable to report compatibility. The old F9 path crashed in Iceland before its first accepted eye pair. The theatre works independently of ZKntSDK.

Developers running the optional diagnostic with ZKntSDK can use the tested upstream build `e4af600`. If the build artifact has expired, build the pinned source. [Pinned loader ZIP](https://nightly.link/OrfeasZ/ZKntSDK/actions/artifacts/11543069704.zip) · [Upstream build](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759) · [Pinned source](https://github.com/OrfeasZ/ZKntSDK/tree/e4af60005b340b6b36c6fc3d532766b5396de7f8)

## Troubleshooting

Run `bin/FirstLightVR.exe --probe` to check capture support, SteamVR and the game window. Follow with `--test-game-capture` to read back a game frame and `--test-theatre` to check the overlay with the headset tracking. An open, unminimized game window is required. Include the output, game build, headset model, Windows version, GPU and driver when reporting a problem.

## Performance and testing

On an RTX 5090 D, driver 617.14, the stationary Iceland ravine desktop view averaged 73.63 application presents/s over 9.93 seconds with High path tracing, DLSS frame generation Off and 1920 × 1080 game content. P95 frame interval was 15.78 ms. The SteamVR Null HMD accepted theatre textures. Four synthetic D3D12 updates delivered eight distinct eye submissions in a separate integration test. Mission eye pairs, physical-headset comfort and full campaign coverage still need validation. [Detailed test results](verification.md) · [Native renderer investigation](native-stereo.md)
