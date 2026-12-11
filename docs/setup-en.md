# Windows setup

**Developer preview for 007 First Light Retail 1.4.0.0.** The game-side path is experimental. The headset view and 120 FPS at maximum settings have not been verified in a mission.

**Known crash in preview.3.** Arming stereo before loading the Iceland prologue caused the game to exit before its first accepted eye pair. The theatre works with F9 left off. [Test results](verification.md)

1. Extract the complete mod ZIP to its own folder. Download the upstream ZKntSDK Release build for commit `e4af600` and copy its `Retail` contents to the game's `Retail` folder. If the build artifact has expired, build the same commit using the upstream instructions. The verification record gives the game and loader fingerprints. [Pinned loader ZIP](https://nightly.link/OrfeasZ/ZKntSDK/actions/artifacts/11543069704.zip) · [Upstream build](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759) · [Pinned source](https://github.com/OrfeasZ/ZKntSDK/tree/e4af60005b340b6b36c6fc3d532766b5396de7f8) · [Verification record](verification.md)
2. Copy `integrations/zknt/mods/FirstLightNativeStereo.dll` from the ZIP into the game's `Retail/mods/` directory. Keep the ZIP's `bin` directory outside the game.
3. Start SteamVR with a tracked headset, use SDR and windowed or borderless mode, and start the game. Run `bin/FirstLightVR.exe`. The companion shows the game window on a 3.2 m screen. Look towards the screen's desired position and press **F8** to recenter. Minimize the game to hide the screen.
4. Open the ZKntSDK menu with the key below Escape, enable **FirstLightNativeStereo** and close the menu. Press **F9** while the game has focus to arm stereo. The plugin requests native stereo during gameplay and signals the theatre to hide after the compositor accepts both eyes. Press **F9** again to disable stereo. Use the game's standard camera and controls. The plugin uses headset IPD; headset rotation and translation do not steer the camera in this preview.
5. To remove, exit the game, delete `Retail/mods/FirstLightNativeStereo.dll` and delete the companion folder. ZKntSDK can stay installed for other mods.

## Save a stereo pair

During stereo play, focus the game and press **Ctrl+Shift+F7** once. The plugin
captures the next pair that SteamVR accepts and writes it locally under
`%LOCALAPPDATA%\FirstLightVR\captures`. The SDK log names the completed folder.
One request can be processed at a time.

Each folder contains **left.png**, **right.png** and **frame.json**. The lossless
PNGs preserve the full-resolution 8-bit RGB and alpha channels submitted with
OpenVR's Gamma color-space setting. They are saved before headset lens
distortion and compositor overlays, with the original channel values intact.
The JSON lists the observed submission serial, engine buffer slot, dimensions
and source DXGI format. Only a capture request schedules a full-resolution GPU
readback. A worker encodes the PNGs, then publishes the complete folder in one
rename. A disk error is logged and stereo continues. Captures stay on your PC
until you choose to share them. Capture outside a performance measurement window.

If the screen stays flat, check the executable version, active plugin, F9 arm state, headset tracking and SDK log. Try `bin/FirstLightVR.exe --test-game-capture` with a visible game window, then `--test-theatre` with SteamVR running. The standalone `tools/FirstLightVR-Sim.exe` and its `--array-enhanced` mode run silently without a headset. Please include the game build, SDK version, GPU/driver, headset, mode transition, runtime errors and per-eye resolution in reports.
