# First Light VR for Windows

Preview.5 displays menus and pauses on a SteamVR theatre screen. During eligible gameplay, two separate game cameras render the left and right views for the same engine render epoch. Play with the game's usual mouse, keyboard or controller.

## Install and launch

1. Prepare SteamVR, a tracked headset and the Windows x64 Retail 1.4.0.0 game. Use an SDR window or borderless window so the theatre can capture menus. The plugin checks the supported game build.
2. Close the game. Extract the matching upstream ZKntSDK release into the game installation directory, keeping the archive layout. Verify that `Retail/ZKntSdk.dll` sits beside `Retail/007FirstLight.exe`. The plugin targets commit `e4af600`. [Upstream build](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759) · [Pinned source](https://github.com/OrfeasZ/ZKntSDK/tree/e4af60005b340b6b36c6fc3d532766b5396de7f8)
3. Download and fully extract the Windows x64 ZIP. Open PowerShell in the extracted directory and run the command below. Replace the path with the directory containing the game's `Retail` and `Runtime` folders.

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Install -GameDirectory 'D:\Games\007 First Light'
```

4. Start SteamVR, wait for tracking and launch the game. The in-game plugin starts the theatre companion. Its 3.2 m wide screen is placed about 2.4 m ahead. **F8** recentres the theatre. **F9** toggles gameplay stereo. **Ctrl + Shift + F7** requests one readback of the two scene camera color buffers in `%LOCALAPPDATA%\FirstLightVR\captures`.
5. Moving the headset changes your view of the menu screen. In gameplay, turn and aim using the game's original controls. The release does not currently apply six-degree-of-freedom head tracking or motion-controller gestures to the player.

## Check or remove

With the game closed, run:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Status -GameDirectory 'D:\Games\007 First Light'
powershell -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Uninstall -GameDirectory 'D:\Games\007 First Light'
```

The installer records its files and backups under the game directory's `.FirstLightVR`. Keep that directory until uninstallation. An occupied game patch slot or unsupported manifest is reported before installation. If you use other game mods, keep their install records so you can identify any conflict.

## Troubleshooting

- **Menus appear but the mission stays on the screen.** Check `Retail/ZKntSDK.log` for `FirstLightSceneStereo`, game-build compatibility, advancing paired views and the last left and right SteamVR error codes. Press F9 once if you previously disabled stereo.
- **The theatre is missing.** Keep the game window visible and the headset tracked. Face the intended screen position and press F8. From the extracted folder, run `bin/FirstLightVR.exe --probe` and then `bin/FirstLightVR.exe --test-game-capture`.
- **An image or control looks wrong.** Report the game build, mission and checkpoint, GPU and driver, headset and the relevant log lines. First compare the same checkpoint with F9 toggled. Watch for differences in exposure, menu transitions and eye alignment.
- **Theatre only.** With the in-game integration uninstalled, running `bin/FirstLightVR.exe` supplies the standalone theatre. Close it with Ctrl+C.

## Performance and coverage

An RTX 5090 D on driver 617.14 delivered 720 accepted stereo pairs over 12.00 seconds in Iceland's A2 interior at High path tracing with DLSS frame generation off. Each game eye was 960 × 704 in this test. Real-mission checks used Valve's Null HMD and the SteamVR compositor. Physical headset comfort, every campaign mission and sustained 120 new pairs per second at maximum settings still require testing. [Verification record](verification.md)
