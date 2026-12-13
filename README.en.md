# First Light VR · OpenXR community test build

[简体中文](README.zh-CN.md) · [Chapter results](docs/chapter-input-26.md#english) · [OpenXR notes](docs/openxr.md#english) · [Source](https://github.com/gjc9620/007-first-light-vr/tree/feature/openxr)

**0.1.0-dev.openxr.26 · Windows x64 · Retail 1.4.0.0**

Menus, pause screens and detected cinematics use a large virtual screen. In supported gameplay scenes, two in-game cameras render the left and right views during the same game frame. Use the original gamepad or keyboard and mouse. The game still controls the camera. Head-controlled aiming and tracked motion controllers are unsupported.

> **Try a short session first.** Press **F9** for the original picture if roads, walls, subtitles or prompts disappear. In the Chapter 8 forest drive, much of the car and road was missing in both eyes. Switch to theatre before driving. Press F9 again to restore automatic switching.

## Install or update

1. Close the game. Use Windows 10 version 1903 or later, an active OpenXR runtime with D3D12 support and a tracked headset. Pimax users can select **Pimax OpenXR**. Disable HDR in Windows and in the game. Use an SDR window or borderless mode.
2. Install **ZKntSDK** separately. Sign in to GitHub and download `ZKntSdk-0.0.0-e4af600-Release` from the Artifacts section of the [tested upstream build](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759). Extract it into the game directory containing `Retail` and `Runtime`, preserving the folder structure. Check that `dinput8.dll`, `ZKntSDK.dll` and `ResourceLib_KNT.dll` are next to the game executable in `Retail`. Skip this step if the matching SDK is installed. [Build verification](docs/verification.md#target)
3. Extract the whole mod ZIP into a separate folder. Open PowerShell there and change the path on the first line. Keep the game's existing `.FirstLightVR` installation record during updates.

```powershell
$game = 'D:\Games\007 First Light'
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Install -GameDirectory $game -Runtime OpenXR -EyeResolution Headset -DesktopWindow Original
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Status -GameDirectory $game
```

4. Check headset tracking and start the game normally. The plugin loads automatically. The initial screen is about 3.2 metres wide, 2.4 metres in front of you. Stereo starts after both views are ready.

## Controls and troubleshooting

| Task | Action |
| --- | --- |
| Recenter the screen | Face the desired direction and use **L3 → release → L3** on the same XInput controller, or press **F8**. Aim for 0.2–0.4 seconds between presses. Losing focus cancels a partial double-click. |
| Read the original HUD | Press **F9** to hold theatre mode. Press it again for automatic switching. The Chapter 1 movement prompt may disappear after surfacing. |
| Restore the desktop window | Close the game and run the install command with `-DesktopWindow Original` to disable automatic shrinking. The game can still capture the pointer. |
| No picture | Check the active runtime, tracking, SDK version and `Retail\ZKntSDK.log`. Keep the game in the foreground for recentering. |
| Low frame rate | `Headset` uses the runtime's recommended resolution. A lower preset is available under **VR eye resolution** in the SDK menu. [Measure frame pacing](docs/stereo-pacing.md) |

## What was tested

Two 30-second Chapter 14 corridor runs used an RTX 5090 D, DLAA, high path tracing, frame generation off and a simulated Dream Air profile at 3840 × 3552 per eye. The 90 Hz and 120 Hz clocks yielded **38.40 and 37.80 fresh stereo pairs per second**. Repeated submissions count toward refresh rate. Native 120 FPS remains a target.

All 21 chapters have independent samples. The game registered simulated input in Chapters 1–20. Two dialogue choices produced different immediate lines in Chapter 18. Chapter 21 was sampled through the start of the credits. A continuous playthrough, all cutscenes and physical headset and controller checks remain incomplete. Some scenes show missing surfaces, excessive brightness, color shifts or missing HUD elements. Players do not need a virtual controller.

## Uninstall

Close the game, adjust the example path and run this in the extracted mod folder. Keep the installation record until removal finishes. Manage the separately installed SDK using its own instructions.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Uninstall -GameDirectory 'D:\Games\007 First Light'
```

For bug reports, include the headset, runtime, GPU, resolution, chapter, scene and what changes when pressing F9. Remove personal paths and account details from logs.

This community mod requires a separate copy of the game. It is licensed under GPL-3.0-or-later. Third-party licenses apply to their respective components. [Corresponding program source](https://github.com/gjc9620/007-first-light-vr/tree/91c484e54d2a2f3c0cdf674753d2ab1727fd6af7).
