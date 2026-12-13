# First Light VR

[简体中文](README.md) · [Download ZIP](https://github.com/gjc9620/007-first-light-vr/releases/tag/v0.1.0-dev.openxr.26)

- **Mod version** `0.1.0-dev.openxr.26`
- **Compatible game** 007 First Light, Windows x64 Retail `1.4.0.0`

## Install

1. Close the game. Check that headset tracking and OpenXR are ready. On Pimax, select **Pimax OpenXR**. Turn off HDR in Windows and in the game.
2. Download `ZKntSdk-0.0.0-e4af600-Release` from **Artifacts** on the SDK build page. Extract it into the game directory and keep the archive's folder structure. [SDK download](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759)
3. Extract the mod ZIP to a separate folder and open PowerShell there. Replace the example path with the game directory containing `Retail` and `Runtime`, then run the command.

   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Install -GameDirectory 'D:\Games\007 First Light' -Runtime OpenXR -EyeResolution Headset -DesktopWindow Original
   ```

4. Launch the game after installation.
