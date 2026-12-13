# First Light VR

[简体中文](README.md) · [Download ZIP](https://github.com/gjc9620/007-first-light-vr/releases/tag/v0.1.0-dev.openxr.26)

| Item | Version |
| --- | --- |
| VR mod | `0.1.0-dev.openxr.26` |
| Compatible game | 007 First Light, Windows x64 Retail `1.4.0.0` |

The installer checks the game executable. Use the game build listed above.

## Install

1. Close the game. Check that headset tracking and OpenXR are ready. On Pimax, select **Pimax OpenXR**. Turn off HDR in Windows and in the game.
2. Download `ZKntSdk-0.0.0-e4af600-Release` from **Artifacts** on the SDK build page. Extract it into the game directory and keep the archive's folder structure. [SDK download](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759)
3. Extract the full mod ZIP into a separate folder and open PowerShell there. Change the example path to your game directory containing `Retail` and `Runtime`.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Install -GameDirectory 'D:\Games\007 First Light' -Runtime OpenXR -EyeResolution Headset -DesktopWindow Original
```

4. Launch the game as usual. The install command keeps the original desktop window size.

## Controls

- Press **F8**, or quickly **press, release and press L3 again** on the same controller, to recenter the theatre screen.
- Press **F9** to show the original game picture, including subtitles and prompts. Press it again to restore automatic switching.

## Uninstall

Close the game. Run this from the extracted mod folder with your own game path.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Uninstall -GameDirectory 'D:\Games\007 First Light'
```
