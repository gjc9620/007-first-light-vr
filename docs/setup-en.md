# First Light VR for Windows

[Install](#install-and-launch) · [Recentre](#recentre-using-a-gamepad) · [Resolution](#choose-the-eye-resolution) · [Uninstall](#check-or-remove) · [中文](../README.md)

**Development build dev.openxr.26** uses OpenXR and headset resolution by default on a fresh install. Use a ZIP built from this branch. The published Preview.11 uses SteamVR and predates the new installer switches. [OpenXR setup and Dream Air checks](openxr.md#english) · [Letterboxed scenes](letterbox.md#english)

The game keeps its original camera controls. Head turning does not steer the gameplay camera. Motion controls are unsupported.

| Action | How to use it |
| --- | --- |
| Centre the theatre screen | Face the desired direction. Press, release and press **L3** again on the same controller within 450 ms, or use **F8**. |
| Read the original HUD and subtitles | Press **F9** to hold theatre mode. Press it again to return to automatic switching. |
| Keep the desktop window at its original size | Install with `-DesktopWindow Original` to avoid shrinking the game window. The game can still capture the pointer. |

**Use theatre if visibility drops.** The car and road are nearly black in the Chapter 8 forest. Large dark areas also affect Chapters 3, 5, 16 and 20. [Movement and cutscene tests](movement-24.md#english)

**.26 underwater prompts.** OpenXR can keep the original picture visible during the Chapter 1 underwater close-up and the transition to the surfacing film. In one game run with a simulated headset all three forward inputs and the film stayed in theatre. The sky was too bright and the movement prompt disappeared after stereo resumed. If the prompt disappears, press **F9** for theatre and press it again after the film. Brightness changes can trigger an early switch or a missed detection. [Conditions and controller checks](movement-24.md#english)

[Chapter checks in .26](chapter-input-26.md#english) cover individual samples in all 21 chapters. The game read simulated input in Chapters 1–20. In Chapter 18, two choices produced different lines. In Chapter 21, the theatre showed the cemetery conversation and the desktop showed the early credits. These independent starts do not verify a continuous playthrough. The nighttime road looked too bright on both approaches. The desert vehicle was too dark and the lobby showed a strong blue cast.

[Build .26](movement-24.md#english) averaged **38.40 and 37.80 fresh stereo pairs per second** at the 90 Hz simulated and 120 Hz lab clocks in the Chapter 14 corridor. Tests used an RTX 5090 D at 3840 × 3552 per eye, DLAA, high path tracing and frame generation off. The native 120 FPS goal remains unmet. A .26 test crashed while loading Chapter 5. Earlier tests encountered crashes when loading Chapters 16 and 18. A full playthrough and physical headset tests remain outstanding.

<details>
<summary>Earlier builds, chapter checks and limitations</summary>

**.25 experimental title handling** During the arrival in Chapter 3, three fresh title detections on the original screen can briefly switch the display to theatre. The game keeps running. A 165-second game test captured the title in the actual theatre layer and both eyes after the handoff. The test completed and restored the player setup. The character and road still have dark patches. Chapter 14 also showed the slot page in the actual theatre layer after a simulated confirm press. [Behaviour and limits](titles-21.md#english)

In the .25 Chapter 1 test the original picture still showed **W** after two forward inputs. Both eye views had already switched to a distant underwater scene without the prompt. Press **F9** to keep the theatre visible for the sequence. Press it again afterwards.

[Controller checks](movement-24.md#english) confirmed movement inside the Chapter 4 elevator in .25 and along the Chapter 5 corridor in .24. Both eyes can lose lighting and mission prompts. Press **F9** for the original picture. Physical controllers and headsets remain unverified.

In [Chapter 5 Malta training](night-23.md#english), .25 showed the July title in theatre and logged automatic exposure correction down to −2.25 EV after the film. The ground and clothing still looked too bright. Subtitles and the minimap were missing in the sampled eyes.

**Experimental .22 change** During the first seven seconds of the Chapter 5 Malta training sequence, faint speckles in the bars can prevent the film from being recognized. When a frame is undecided, the new check looks for matching dark edges and a bright picture in fresh samples. The missing-sample deadline is unchanged. One .22 in-game trial showed no early stereo submissions. Empty submissions and overbright nighttime exposure remain. Other chapters below were sampled with .21. [Test results and .22 checksum](malta-22.md#english)

[Chapter checks for .21](survey-21.md#english) cover independent openings in all 21 chapters together with [the separate title and credits checks](titles-21.md#english). A Chapter 5 training film switched to stereo early for about two seconds in one trial. [Simulated controller inputs](input-21.md#english) moved the character in Chapters 2 and 10 and cleared the first doorway in Chapter 10 on three runs. An interaction at the opposite door left it visibly closed. The private test fixture translated controller states to keyboard actions inside the game. Physical L3 recentering and full playthroughs remain unverified.

[Chapter survey for .19](campaign-19.md#english) · [Per-run data](campaign-19.csv) · [Further movement and transition tests](checkpoints-19.md#english). Entry points or individual checkpoints were observed in all 21 chapters. Mission completion, every cinematic, and a physical headset remain unverified.

[Chapters 6 and 20 in .21](titles-21.md#english) keep the original screen through the title after the opening film. The screen can remain for a few extra seconds if the film is skipped. Press **F9** for the original picture and press it again for automatic switching.

[Chapter 12 in .20](office-20.md#english) adds a short theatre hold on the office checkpoint. Missing subtitles and dark surfaces remain open issues.

[Build .24 measurements](night-23.md#english) cover the first door in Chapter 10 and two stationary 30-second samples in Chapter 14. At 3840 × 3552 per eye the simulation recorded 36.90 and 36.60 fresh pairs per second. Native 120 FPS remains a target.

Version dev.openxr.19 checks each new readback before releasing the screen during the Chapter 5 Malta introduction. The initial hold tolerates a short interruption at this checkpoint. Press **F9** if a film cuts to a different camera. [Cinematic test coverage](cinematic-tests.md#english)

Version dev.openxr.16 holds the original picture longer when loading the ice-shore finale in Chapter 19. Earlier builds could briefly show empty scenery before the boat film. See [theatre detection](letterbox.md#english).

Version dev.openxr.15 can resume stereo sooner after a short stall when both native views advance continuously and a new full-screen primary image confirms the scene. The 300 ms deadline for old projection images still applies. A stall can still leave the headset briefly blank.

**Night scenes in OpenXR.** [.23 night metering](night-23.md#english) checks the Malta training and Pepper drive checkpoints. It activated during the Chapter 13 drive. The .23 Chapter 5 training test stayed at 0 EV and the eyes were still too bright. Build .24 also checks the separate post-film checkpoint without asking the movie detector to hold the screen there. Use **F9** to see the original image. Set `auto_night=false` to disable it. Press **Ctrl + Shift + F5** with the game focused to reduce both stereo views by 2.25 EV. Press again for zero compensation. Manual control lasts until exit. To start dimmed, put `night_stereo=true` in the existing `[rendering]` section of `Retail/mods/FirstLightSceneStereo.ini` while the game is closed. The shortcut lasts for the session and leaves the original screen unchanged. OpenXR ignores `reference_exposure` after a device loss during an experimental test in Chapter 13. See the [lighting limits](eye-lighting.md#english).

Version dev.openxr.13 extends the startup hold after two verified nearly black images. Offline replays of the funeral and the transition to the night drive passed. See the [chapter tests](cinematic-tests.md#english) for in-game results and known gaps. Some stereo frames have large black areas in Chapters 3, 5 and 8. Subtitles and objectives may be missing and night lighting can be incorrect. A Chapter 16 loading crash occurred during an instrumented game run. The cause remains unknown. Press **F9** to use the original image when needed.

The helicopter film in Chapter 1 fades to black. The previous build could expose the sky behind that fade. Version dev.openxr.12 extends the theatre hold after the opening scope and film. It also checks for dim widescreen shots and a small save icon in the lower bar. Offline replay passed. In-game transitions on this build and physical headset testing remain pending. Press **F9** to pin the original picture or return to automatic selection. See [validation and limits](openxr.md#english).

In OpenXR mode the plugin also checks the game's response visibility flag on supported handlers and looks for the two keyboard response icons seen on the chapter 18 yacht. If the choices or subtitles disappear, press **F9** to keep the original picture on the theatre screen. Press **F9** again to resume automatic selection. Controller icons and remapped keys still need testing.


Preview.11 aligns the horizontal and vertical image scale in both eyes. In chapter 14, updating both camera projections on every game update restored the previously missing passengers and hallway. Lighting still differs from the primary view. Press **F9** to view the complete primary image.

</details>

The mod shows the game’s original SDR primary output on a theatre screen for menus, pause and fallback. Opening the three-slot gadget loadout in chapter 14 also selects the theatre. This includes HUD text and subtitles. During eligible gameplay, two game cameras render the views for one engine render epoch. The game sometimes draws a bare horizon or a nearly uniform color into both eyes. The mod switches back to the theatre when that condition persists and resumes stereo when distinct scene content returns. Use the game's original mouse, keyboard or controller.

## Install and launch

1. Prepare a D3D12-capable OpenXR runtime, a tracked headset and the Windows x64 Retail 1.4.0.0 game. Use an SDR window or borderless window. The theatre reads the primary game swapchain. Use 8-bit SDR on the monitor and disable HDR in the game. The plugin checks the supported game build.
2. Close the game and sign in to GitHub. Download the original `ZKntSdk-0.0.0-e4af600-Release` artifact from the linked build’s **Artifacts** section. Extract it to the game installation directory, keeping the archive layout. Verify that `Retail/dinput8.dll`, `Retail/ZKntSDK.dll` and its dependency `Retail/ResourceLib_KNT.dll` all sit beside `007FirstLight.exe`. The plugin verifies the binary fingerprint of this SDK host. [Upstream build](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759) · [Pinned upstream instructions](https://github.com/OrfeasZ/ZKntSDK/blob/e4af60005b340b6b36c6fc3d532766b5396de7f8/README.md#building) · [Artifact and host SHA-256](verification.md#target)
3. Fully extract `FirstLightVR-0.1.0-dev.openxr.26-win64.zip`. Open PowerShell in the extracted directory and run the command below. Replace the path with the directory containing the game's `Retail` and `Runtime` folders.

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Install -GameDirectory 'D:\Games\007 First Light' -Runtime OpenXR -EyeResolution Headset -DesktopWindow Original
```

4. Confirm your preferred runtime is active and tracking is ready. Launch the game. One in-game OpenXR session handles menus and stereo projection. Its 3.2 m wide screen is placed about 2.4 m ahead. **Double-click L3** or press **F8** to recentre the theatre. **F9** toggles gameplay stereo. **Ctrl + Shift + F7** requests one readback of the two scene camera color buffers in `%LOCALAPPDATA%\FirstLightVR\captures`.
5. Moving the headset changes your view of the menu screen. In gameplay, turn and aim using the game's original controls. The release does not currently apply six-degree-of-freedom head tracking or motion-controller gestures to the player.

## Recentre using a gamepad

The mod reads up to four XInput controller slots. With the main game window in the foreground, face the intended screen position. Losing session focus or switching to another application stops F8 and controller polling and clears partial double-clicks and pending tracking retries. Release held buttons when returning to the game. Click the left stick, release it and click it again. Aim for about 0.2 to 0.4 seconds between presses. [Polling time affects results near the 450 ms limit](movement-24.md#english). Holding a stick, combining two gamepads or returning to the game with the stick held does not complete a double-click. If tracking drops briefly, the mod retries placement for up to 1.5 seconds.

This places the upright theatre screen about 2.4 m ahead of the headset. In stereo gameplay the updated placement becomes visible when the theatre returns. The game camera and runtime room origin stay unchanged. Original stick actions still reach the game. If your controller is unavailable to the mod through XInput, use F8.

## Optional SteamVR menu camera checks

In the existing `[rendering]` section of `Retail/mods/FirstLightSceneStereo.ini`, set `measure_menu_cameras=true` to sample eye activity in pause and loadout menus. The default keeps the two cameras allocated. The experimental `park_menu_cameras=true` also enables sampling and can release the two cameras after at least three seconds of verified hidden eye rendering and a confirmed active theatre. Returning to gameplay rebuilds both cameras and validates fresh stereo output. Both settings default to false. Restart after changes. This option can delay stereo recovery and has not been measured in the game. [Sampling conditions and diagnostics](theatre-idle.md)

## Development build timing

Set `frame_timing=true` in the existing `[rendering]` section of `Retail/mods/FirstLightSceneStereo.ini` before launch. Press **Ctrl + Shift + F6** while the game has focus to record a fixed 30-second application window, including stalls. The file appears under `%LOCALAPPDATA%\FirstLightVR\timings`. Run `py -3 -B scripts/analyze-pacing.py path-to-pairs.tsv` using Python 3.9 or newer. Use `--json` for machine-readable results. The GPU queries cover work recorded on the eye queue. Physical display, reprojection and end-to-end latency still require headset measurements. [Timing fields and test scope](stereo-pacing.md)

## Optional compact desktop for SteamVR

OpenXR leaves the desktop window at its original size. The following command selects SteamVR and enables its optional companion feature.

The current source build only shrinks a foreground game window on the active input desktop, with a free pointer across the virtual desktop and no mouse capture. Window restoration waits until you return to the game. F8 only recentres while the game has focus. The preview.11 download predates these changes.

If mouse movement becomes restricted, exit the game and select `-DesktopWindow Original` to disable resizing. The companion never changes system cursor bounds. The game or another application may still capture the mouse.

For a standard resizable 16:9 window with a client area of at least 1280 × 720, enable automatic desktop resizing with the game closed.

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Install -GameDirectory 'D:\Games\007 First Light' -Runtime SteamVR -EyeResolution Headset -DesktopWindow Compact
```

When the saved size matches the game client and stereo has stayed active for 1.5 seconds, the companion requests a 960 × 540 desktop client. It restores the original size on returning to the theatre. Recreating the desktop swapchain can briefly interrupt stereo. Maximized, borderless and full-screen windows keep their size. On a normal exit from compact gameplay the companion checks whether it can restore the saved window size. If you quit during the resize itself or force the companion to stop, you may need to reset the size in the game. Use `-DesktopWindow Original` to turn this feature off. A new installation uses the original window by default. Upgrades preserve an existing choice when this option is omitted. [Window measurements](desktop-window.md)

## Choose the eye resolution

**Balanced** renders 960 × 704 per eye. A fresh installation uses **Headset recommendation** to size native game camera targets for the active optical profile and available GPU memory. To select the headset profile for a new installation or an upgrade, close the game and run the following command from the extracted release directory.

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Install -GameDirectory 'D:\Games\007 First Light' -Runtime OpenXR -EyeResolution Headset
```

Replace the last argument with `Balanced` to return to the tested size. An installation with no `-EyeResolution` argument preserves your existing choice. You can also use **VR eye resolution** on the ZKntSDK menu during a game. Your choice is stored in `Retail/mods/FirstLightSceneStereo.ini`. The theatre covers the transition while the game recreates and verifies both eye surfaces.

After a cold upgrade from preview.5, the real Iceland tent scene rendered **1500 × 1100 per eye** using the Valve Null headset profile, with a 90° vertical field of view and 63 mm eye separation. This is 2.44 times the Balanced source pixel count. SteamVR accepted 720 paired images in 12.00 seconds. Other headset profiles can request different sizes. [Headset sizing and validation](eye-resolution.md)

## Check or remove

With the game closed, use the status command to check the installation. Use the uninstall command to remove it.

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Status -GameDirectory 'D:\Games\007 First Light'
powershell -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Uninstall -GameDirectory 'D:\Games\007 First Light'
```

The installer records its files and backups under the game directory's `.FirstLightVR`. Keep that directory until uninstallation. An occupied game patch slot or unsupported manifest is reported before installation. If you use other game mods, keep their install records so you can identify any conflict.

## Troubleshooting

The three-slot loadout wheel at the start of chapter 14 selects the theatre automatically. The mod checks the open state of the game’s gadget menu even while the simulation continues. If another in-game UI is missing, press F9 for the full theatre image. Press F9 again when you want automatic stereo back.

- **A mission stays in the theatre.** Check `Retail/ZKntSDK.log` for `FirstLightSceneStereo`, `stereoContent`, `differentGridSamples` and [OpenXR diagnostics](openxr.md#english). A sustained `stereoContent=0` means the sampled eye images lack enough independent scene detail for presentation. F9 enables automatic stereo again if you disabled it manually.
- **Objects, lighting or prompts are missing in stereo.** Press F9 for the game’s complete desktop view in the theatre. Some scenes have stereo foreground objects but incomplete rooms, daylight lighting at night, or missing HUD prompts. Those images can pass the sampled-content check. [Campaign observations](campaign.md)
- **The theatre is missing.** Keep the game window visible and the headset tracked. Face the intended screen position and double-click L3 or press F8. For SteamVR only, run `bin/FirstLightVR.exe --probe` and then `bin/FirstLightVR.exe --test-game-capture`.
- **An image or control looks wrong.** Report the game build, mission and checkpoint, GPU and driver, headset and the relevant log lines. First compare the same checkpoint with F9 toggled. Watch for differences in exposure, menu transitions and eye alignment.
- **SteamVR theatre only.** With the in-game integration uninstalled, running `bin/FirstLightVR.exe` supplies the standalone theatre. Close it with Ctrl+C.

## Measure stereo on your PC

During steady stereo gameplay run this from the extracted folder and return to the game. It reads only new lines in `Retail/ZKntSDK.log`. Seven consecutive valid reports take about 12 seconds. Append `-Samples 17` for about 32 seconds. A reset, camera change or interrupted submission restarts the sample window.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\measure-stereo.ps1 -GameDirectory 'D:\Games\007 First Light'
```

- **AcceptedPairsPerSecond** counts fresh eye pairs successfully submitted per second. Repeated OpenXR layers are excluded. Display refresh and compositor reprojection require separate measurements.
- **AcceptedWithBothGridsChanged** counts accepted pairs where the sampled content of both eyes changed since the preceding render epoch. A stationary scene can have a lower count.
- **MismatchedSerials** should stay at zero. **BusySkips** reports how often the submission path was busy.

For a useful comparison include the chapter, GPU, graphics settings, eye resolution and desktop size. Check the scene visually as well. Two synchronized eyes can still lack scenery or HUD elements.

## Earlier SteamVR performance and coverage

In chapter 11 at the parked Defender, Preview.11 delivered **83.83 matched pairs/s** on an RTX 5090 D. SteamVR accepted 2,683 pairs in 32.004 seconds with zero render-stamp mismatches and zero busy skips in that interval. Both sampled grids changed in 1,474 pairs. The desktop ran at 960 × 540 with DLAA and the game cameras rendered 1500 × 1100 per eye. High path tracing and higher simulation quality were enabled. Frame generation was off. [Details and frame times](verification.md#chapter-11-performance-in-preview11)

**Native 120 pairs/s remains a target.** The tests used a software headset. Lighting, water, missing architecture and HUD visibility remain issues in some stereo scenes. Press F9 to inspect the original game image. Comfort on a physical headset remains unverified. [Verification record](verification.md#preview11-projection-and-scene-visibility)

We cold-started all **21 story entries** in Preview.11. Twenty yielded two verified 1500 × 1100 camera sources and SteamVR mirror frames. The chapter 14 sample used the 1920 × 1080 gadget overlay. We checked the original saves and window settings after each exit. [Preview.11 checks and render stamps](campaign-preview11.md)

Use **F9** for prompts or subtitles and to recover the original view when the chapter 8 road is too dark, chapter 13 looks like daylight, water turns green and black in chapter 16 or the underwater opening of chapter 19 shows broken surfaces. We switched to the full theatre HUD and back to stereo on the snowy slope in chapter 19.

The chapter 14 loadout was tested through all three selections on a controller. Dismissing it restored stereo, and the pause menu appeared at 1920 × 1080 in a direct Valve overlay readback. With Preview.11, both eyes showed all three people in the lift and the player walking in the corridor. [Projection and visibility test](verification.md#preview11-projection-and-scene-visibility) [Loadout and pause test](verification.md#chapter-14-controller-theatre-and-pause)

Earlier controller tests covered parts of 17 playable chapters. All four interludes were observed transitioning. A continuous playthrough remains unverified. [Controller observations](campaign.md) · [Chapter images and known issues](campaign-preview8.md)
