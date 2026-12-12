# Verification record

## Target

Windows x64 Retail build 1.4.0.0 of 007 First Light. The inspected executable had a valid IO INTERACTIVE A/S Authenticode signature and SHA-256 `f1fea9ff7bb4f5b8e374e688b24a66cab4655e4acdc3c86bca4205e4b0c2106b`.

The upstream ZKntSDK Release ZIP for commit `e4af600` has GitHub Actions SHA-256 `1dc8f6b18ea3e22a03505d1f2ab7786090f5090b3ed8f6b9de4d5f8b60c74570`. The installed `Retail/ZKntSdk.dll` used for these runs has SHA-256 `989cb5774a0824d661ddaa68f50205b73aedcc8ac8089a0f679406e2ebd7eedf`. [Upstream build](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759)

## Eye resource reuse

The development build `dev.reuse.1` avoids duplicate CPU work when the game renders new frames into the same two textures. Each GPU slot holds references to the resources behind its descriptors. The slot can be reused only after the previous work has completed. The converter checks both textures again if either one changes or the order changes. Present still checks the current camera ownership, layouts, dimensions and render sequence for both eyes. Diagnostic messages about a new owner now use those same observations.

Two software GPU tests cover the change.

- `eye-resource-reuse` renders new colors into an unchanged pair, replaces one eye, swaps the eyes and changes resolution. It also rejects incompatible formats, dimensions, duplicate inputs, invalid exposure and resources or command lists belonging to another device. Subsequent valid eyes still produce the expected pixels.
- `optical-eye-visible-pixels` checks converted visible pixels at both eye widths. A six-frame sequence across two slots verifies 3,072 source samples after reuse and single-eye changes. Instrumenting this sequence counted 2, 2, 0, 1, 1 and 0 descriptor writes in the source sampler. Previously it issued two on each of the six frames.

These checks measure correctness and descriptor calls. For in-game throughput, see the [previous 30-second measurements](eye-resolution.md#optical-fit). That run used a different build.

## Preview.11 projection and scene visibility

The two camera entities use a fixed projection. In earlier previews their template kept its original 3:2 aspect even when the game allocated a 15:11 render target. The compositor selected the crop for 15:11, so a square near the middle of the source image could appear about 9% narrower than intended.

Preview.11 applies the profile’s aspect to both owned cameras, checks their aspect, fixed mode, field of view and local pose, and keeps the theatre available if setup fails. The game update reapplies the projection to both cameras while following the primary view. In a chapter 14 trial this restored objects after room changes. We have not isolated which internal visibility data the engine refreshes. The main camera is unchanged.

### Measuring image scale

With the Defender parked in chapter 11, a local observer changed the aspect of only the two mod cameras. The desktop was 960 × 540, each eye 1500 × 1100, the game VFOV 45° and the headset VFOV 90°. The table uses stationary distant features common to the original image and both eyes, with at most three eye pixels of horizontal disparity. The estimated aspect is the eye texture ratio divided by the fitted horizontal-to-vertical image scale. A value of **1.0 in the scale column** indicates equal scaling. The desktop and stereo readbacks were separated by at most 57 ms. Only the two game eyes shared a verified render epoch.

| Trial | Fixed camera aspect | Common inliers | Horizontal / vertical scale | Estimated aspect |
|---|---:|---:|---:|---:|
| A1 | 1.5 | 235 | 0.90807 | 1.50168 |
| B1 | 15/11 | 237 | 0.99762 | 1.36689 |
| A2 | 1.5 | 211 | 0.90946 | 1.49939 |
| B2 | 15/11 | 213 | 0.99812 | 1.36621 |
| A3 | 1.5 | 230 | 0.90865 | 1.50073 |

With the packaged candidate at the same parking spot and no pose/depth observers, 251 common inliers gave a horizontal-to-vertical scale of 1.00041, an effective aspect of 1.36308, and separate left/right ratios of 1.00100 and 0.99984. The original and stereo samples were separated by at most 68 ms.

In another scene the engine's eye projection matrices gave P11/P00 = 1.36363644. A large turn changed the three view directions by 95.22° each. These are game-camera observations. A physical headset, user comfort and perceived world scale remain untested.

### Chapter 14 lift and corridor

Two candidate builds used the same corrected 15:11 projection and the same entry point. The first wrote the aspect at setup. The second repeated that assignment every game update. The controller completed the three-slot gadget wheel. Direct readback of the SteamVR overlay returned a 1920 × 1080 menu. Stereo resumed when the wheel closed.

A private observer read the game's primary, left and right depth surfaces from one render epoch in each run, about 36 seconds after closing the wheel. It used camera identity and destination ownership to label eyes. The primary camera centers differed by about 0.05 mm across the two runs and the axes differed by about 0.062°. Of 514,963 comparable primary samples across the runs, 514,488 matched.

For each of the 960 × 540 primary pixels we projected its surface into each eye using that frame's matrices. A matching depth was required in a 3 × 3 neighborhood within 5 cm or 2% of distance, whichever was greater.

| Chapter 14 at this camera position | Matched in both eyes | Both eyes farther away or clear |
|---|---:|---:|
| Set once during setup | 117,482 of 518,400 (22.66%) | 398,570 |
| Reapply in each update | 517,746 of 518,400 (99.87%) | 19 |

This is a geometry check for one location. It does not measure color, lighting, transparent layers, temporal stability or the fraction of a level rendered correctly. In the second run only two of seven timed requests met all the depth capture requirements. Separate color readbacks showed people at the counter, all three passengers in the ascending lift at 84 and 107 seconds, and the player and corridor after exiting. We walked two more stretches with the test controller and checked both eyes after each. Faces can still look washed out, the floor can appear white, reflections differ, and HUD elements may be absent. Use **F9** to view the primary game image with the original lighting, text and HUD.

The test controller, checkpoint loader, original-frame reader, pose and depth tools, saves and captures are absent from the public ZIP.

### Chapter 11 performance in Preview.11

The parked Defender test ran on the RTX 5090 D with DLAA, High path tracing, higher simulation quality and frame generation disabled. The desktop was 960 × 540 in Compact mode. Both source eyes remained 1500 × 1100. Valve's Null headset requested 120 Hz, 63 mm IPD and a 90° vertical field of view. The private scene loader, inactive desktop focus helper and primary screenshot tool were active. There was no controller fixture or camera/depth observer in this measurement.

| Counter | Measured interval |
|---|---:|
| Pairs accepted by SteamVR | 2,683 in 32.003947 seconds (83.83/s) |
| Two source grids changed in the same new epoch | 1,474 pairs |
| Render-stamp mismatches / busy skips in interval | 0 / 0 |
| Desktop presents tracked independently | 83.75/s over 33.983 seconds |
| Desktop interval, median / P95 / P99 | 11.73 / 13.78 / 14.89 ms |
| GPU load, 67 samples | 93% median, 76–96% range |

Each counted pair had a new common engine stamp and both eyes accepted. The change detector samples 16 × 16 pixels per eye and can repeat values while the vehicle is parked. All 2,846 desktop intervals exceeded 8.33 ms. This setup remains below native 120 pairs/s. The desktop capture had no usable GPU timing. No measurement of physical display refresh or user comfort was made. After the interval, the compositor's mirror yielded 72 pairs owned by the game. Both views contained the parked vehicle and dunes, with excessively dark vehicle shadows.

### Story and controller coverage in Preview.11

All 21 original entries were launched with a separate save set, using the same packaged game plugin and companion. Twenty samples yielded a verified 15:11 camera pair, equal render stamps and SteamVR mirror frames. The remaining sample was the chapter 14 overlay. The first attempt to start chapter 20 was stopped because the observer checked for the save receipt during startup. We verified the receipt, closed the game normally, then repeated the chapter with a wait for receipt publication. The final table uses the successful launch. All 21 retained samples passed exit, original-save and window checks. [Chapter results](campaign-preview11.md)

Additional tests used a game-specific controller on a private desktop. These runs exercised selected parts of the levels. They do not constitute a continuous playthrough.

| Entry | Action | Remaining issue or observation |
|---|---|---|
| 8 | Accelerated and steered the Jaguar on the forest road. | Both eyes retained trees, rock and road, but most of the car and nearby road were very dark. |
| 10 | Opened the door, crossed the threshold, closed the door, turned and walked along the red carpet. | The player, lights, wood paneling and doors remained visible. Reflections and shadows differed. |
| 13 | Drove through traffic in two stretches. | The night scene looked like daylight both before and after driving. |
| 14 | Completed the gadget wheel and walked beyond the lift. | The projection update restored previously absent people. Faces and floors could appear overexposed. |
| 16 | Steered the boat towards the rocks. | The boat and cliffs appeared. Green, yellow and black patches persisted on the water. |
| 19 | Climbed the snow slope, selected the theatre, then resumed stereo. | Underwater surfaces were broken. On shore both eyes showed the player and snow. The same switch used by F9 restored a 1920 × 1080 overlay including the HUD, then returned to stereo. |

## Preview.10 compact desktop

The test used the packaged plugin and companion with `-EyeResolution Headset -DesktopWindow Compact`. The RTX 5090 D ran driver 617.14, DLAA, High path tracing and higher simulation quality with frame generation disabled. Valve's Null headset requested 120 Hz, a 90° vertical field of view and 63 mm eye separation. The headset was simulated. The game, both cameras and the SteamVR compositor ran on the test machine. In addition to the release plugin, the local SDK session loaded the chapter launcher, the inactive-desktop focus helper and the original-frame reader. These three test helpers are excluded from the download.

### Chapter 11 performance

At the parked Defender the game produced a 960 × 540 desktop image. Each offscreen camera produced a 1500 × 1100 image. The single paired readback had 1,080,961 pixels with different left and right RGB values. The game was stationary. The stereo sources and the desktop have different framing and lighting.

| Measurement | Value |
| --- | ---: |
| Accepted pairs with matching, advancing render stamps | 2606 in 32.0050457 s |
| Matched pair rate | **81.42/s** |
| Accepted pairs where both sampled source grids changed since the previous epoch | 1418 |
| Left/right render-stamp mismatches | 0 |
| Busy skips | 0 |
| Desktop presents per second over 33.94 s | 81.49 |
| Desktop frame interval, median / P95 | 11.97 / 14.78 ms |

The paired counter requires two accepted submissions from one game render epoch. The 16 × 16 pixel grids are a separate test for content changing over time. A stationary scene can repeat sample values. A desktop present, compositor refresh or repeated image alone contributes no pair to the counter. All 2766 measured desktop intervals exceeded 8.33 ms. **Native 120 pairs/s remains a target.** See the [nine same-process controls](desktop-window.md#preview9-measurements) for manual window sizes with and without both VR cameras.

The window monitor sampled approximately every 100 ms. It saw three automatic reductions about 1.51 s after the stereo signal appeared. Rebuilding the primary swapchain briefly interrupted that signal for approximately 0.2–0.4 s each time. A test sent the same per-game toggle event as F9. Reading the game's own swapchain confirmed 1920 × 1080 in theatre and 960 × 540 after stereo resumed. Immediately before a normal exit from compact stereo the game had saved 960 × 540. After the game and companion exited, its settings read 1920 × 1080 again. Both position values stayed unchanged.

A separate Valve client captured 72 pairs of compositor mirror images at sampled intervals after the timing run. All 72 samples contained non-black, distinct left and right images. Each composite sample had a different decoded pixel hash. That short recording checks image content independently of the rate measurement.

### Live log measurement

The packaged PowerShell reader was checked in chapter 15 during a short cold-start test. Across four successive reports, the accepted count advanced from 199 to 601 and the accepted two-grid change count from 131 to 497. The reader reported the same deltas of 402 and 366 over 5.961 seconds. Neither the busy nor the mismatch counter advanced. This checks the reader's arithmetic during a changing scene. Use a longer measurement during steady gameplay to compare hardware. The synthetic tests in Windows PowerShell 5.1 and PowerShell 7 also cover stale, truncated and replaced logs, partial records, interrupted stereo and VR session changes.

### Chapter 14 controller, theatre and pause

In a separate controller run, a Valve client read three full 1920 × 1080 theatre images as the loadout advanced through **1/3, 2/3 and 3/3**. Dismissing the wheel closed the original equipment menu and automatically resumed stereo. The following elevator sequence exposed a serious visual limitation. The source cameras lost much of the interior and the occupants even while submissions continued. F9 lets the player view the complete game image. A simulated manual resize from 960 × 540 to 1600 × 900 remained at 1600 × 900 on exit.

A late attempt to connect an independent mirror reader in that run failed. On a repeat cold start, the reader connected before the wheel closed. All 30 sampled compositor mirror pairs showed non-black, distinct eyes looking up at the tower. Pressing pause on the test controller selected the full-size theatre. A separate Valve overlay readback showed the original 1920 × 1080 pause menu with the continue option selected. Continuing the game restored the 960 × 540 desktop and stereo automatically. The packaged measurement script recorded **791 accepted pairs in 12.00 s (65.92/s)** across seven reports. In 785 pairs both sample grids changed. There were zero mismatches or busy skips in that window. The saved window returned to 1920 × 1080 on exit.

### Shader initialization

Preview.10 reuses compiled shader bytecode when rebuilding the eye conversion, exposure and sampling pipeline. In a separate GPU test the median of ten warm initializations went from 31.94 ms to 3.24 ms. Replaying captured game eyes at widths of 960 and 1500 produced matching output and sampling hashes against the uncached implementation. This measures initialization cost. The per-frame benchmark above uses the running game.

### Chapter coverage in preview.10

Preview.10 cold-started all **21 story entries**. At the selected samples, 20 yielded two 1500 × 1100 game camera images with verified SteamVR scene ownership. Direct SteamVR overlay readback confirmed theatre presentation in 1 of the samples. The desktop was 960 × 540 in 19 stereo samples. The saved window size, position and original save hashes were verified after each exit. The [chapter table](campaign-preview10.md) describes the visual differences found in the images, including the nighttime street in chapter 13 and the water in chapter 16.

## Preview.9 gadget loadout

In the preview.8 chapter 14 control, the original primary displayed Bond and the three-slot loadout wheel at 1/3. The stereo cameras showed the car boot and characters. During that real equipment screen the game reported gadget menu 7 open with its pause flag clear. The same menu was closed in ordinary scene controls. Manually switching to theatre produced a 1920 × 1080 Valve overlay image of the wheel. Moving the pointer over a gadget added a gold highlight in the overlay image.

The packaged preview.9 plugin and companion were cold-started in chapter 14. With gadget menu 7 open and its pause flag clear, a separate Valve client found the companion’s visible theatre and read the full 1920 × 1080 RGBA wheel. The first Valve readback during the transition was black. The next two showed Bond, the wheel at 1/3 and its interaction prompt. This needed no F9 or pointer input. Finishing the three selections and closing the wheel remain unverified in this test. A steady sample differed from the nearby original capture by an average of 1.75 out of 255 across RGB channels, or 1.40 in the gadget list. The chapter-by-chapter pixel comparisons and controller observations remain attributable to their respective builds. [Preview.8 visual record](campaign-preview8.md) · [Controller samples](campaign.md)

### Preview.9 desert gameplay control

The longer preview.9 measurement at the parked Defender in chapter 11 delivered **2054 matched eye pairs in 31.9937988 seconds (64.20/s)**. The screenshot confirmed that the vehicle was stationary. With five development probes removed, the SDK loaded only the release plugin, the chapter launch helper and the private-desktop focus guard. In 1382 accepted pairs, both raw eye sample grids changed since the preceding render epoch. There were zero stamp mismatches and zero busy skips during measurement. The desktop output measured 64.17 presents/s with a median interval of 15.46 ms.

The earlier short test at the same parking spot and graphics settings delivered **772 matched eye pairs in 11.9936 seconds (64.37/s)**. The RTX 5090 D used native 1920 × 1080 DLAA, High path tracing and the higher simulation quality with frame generation off. The independent game cameras rendered 1500 × 1100 per eye. Both unadjusted eye sample grids changed in 510 accepted pairs compared with the preceding render epoch. The measured interval had zero stamp mismatches and zero busy skips. PresentMon recorded 64.32 desktop presents/s, with a median interval of 15.42 ms and a P95 of 17.58 ms. A separate client recorded 72 left/right SteamVR mirror samples. These runs used Valve’s Null headset.

### Preview.9 campaign routing

Each of the 21 offline story entries was cold-started with the same packaged plugin and companion on a private Windows desktop. The authored chapter and checkpoint, muted game audio session, successful exit and preserved original-save hashes were confirmed for each process.

| Presentation at the selected sample | Chapters | Count |
| --- | --- | ---: |
| Two game eye sources, advancing submissions and Valve scene ownership | 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 15, 16, 17, 18, 19, 20, 21 | 20 |
| Visible Valve theatre pixels | 14 | 1 |
| Presentation unconfirmed | None | 0 |

Each row describes a sampling instant. A chapter can switch modes as its menus or rendered content change. Chapter 8 was sampled during the mission briefing. In chapter 21, a first run only returned a black loading image. A repeat cold start returned the John Greenway grave marker in the original frame and the cemetery in the stereo eyes. The chapter 14 wheel and chapter 11 parked desert scene also have the independent checks above. The detailed image comparisons and controller actions were recorded in earlier releases. [Preview.8 comparison](campaign-preview8.md) · [Controller record](campaign.md)

## Preview.8 original SDR theatre

The packaged Windows runtime was cold-installed and launched on an inactive Windows desktop with the chapter selector removed, using the game's ordinary title sequence and an isolated save. A second Valve client found the visible `firstlightvr.theatre` overlay, verified the owning companion and read its 1920 × 1080 RGBA image through `IVROverlay::GetOverlayImageData`. The image showed Bond, the original title logo and the start-game prompt. The nearby original swapchain frame showed the same composition and text. Mean absolute RGB differences were 1.420, 1.415 and 1.412 levels out of 255 respectively. The two readbacks were taken at different instants.

In a chapter 20 pre-release test, an independent Valve client observed a live game renderer with the overlay hidden, then recorded the original-output theatre becoming visible when the mod withheld the two empty eyes. Later in the same run, the overlay hid and Valve again reported the game as the stereo renderer. Checked transitions from a cleared scene signal to a visible overlay took about 0.11–0.13 seconds in this sample. On the GPU test system, original color transfer, consumer recovery, resize and the SDK fingerprint checks are included in the set of 17 passing Release tests. [Theatre implementation](native-theatre.md)

The final plugin was also cold-started in all 21 chapters under DLAA. For 19 entries the selected sample combines the original frame, two independently rendered source images and Valve’s scene-owner check. The desert sample uses actual Valve binocular mirrors. The Slovakian road sample uses an actual visible Valve theatre readback. Five representative samples are explicitly marked as rendering or UI defects. Other samples also differ in lighting or framing. [Final chapter checks](campaign-preview8.md)

### Chapter 11 at high path tracing

The final plugin was tested at the parked Defender in the desert with an RTX 5090 D, driver 617.14, the higher simulation-quality option, frame generation off and 1500 × 1100 per eye. With NVIDIA DLAA, three consecutive engine epochs in this scene showed a 1920 × 1080 primary raster feeding the 1920 × 1080 swapchain. The independent game eye targets were both 1500 × 1100. Earlier original graphics-menu captures confirmed Ultra textures, Ultra volumetric effects and 16× anisotropic filtering. The game hides its separate supersampling slider while using this NVIDIA mode.

| Original image setting | Accepted game eye pairs | Adjacent game epochs with a change in both eye samples and an accepted pair | Left/right stamp mismatches | Desktop presents/s | Desktop median / P95 interval |
| --- | --- | ---: | ---: | ---: | --- |
| NVIDIA DLAA | 780 in 12.0006 s, **65.00/s** | 586 | 0 | 65.12 | 15.20 / 17.42 ms |
| NVIDIA Auto | 988 in 12.0029 s, **82.31/s** | 496 | 0 | 82.28 | 11.92 / 14.13 ms |

Both measurement windows had zero busy skips. A separate read-only Valve mirror capture of the DLAA scene recorded 72 samples over approximately six seconds. Every sample had nonzero content in both eyes and different left/right RGB. The 12 fps sampling cadence describes the recording. The application rate is calculated separately above. No physical headset was attached.

## Preview.7 presentation checks

The staged Windows ZIP was installed with the Headset profile and launched in chapter 20 on an inactive Windows desktop. A game-only audio guard confirmed the game session was muted. The original 1920 × 1080 swapchain showed the scene and UI. A native eye readback taken while the scene output was withheld showed two pixel-identical 1500 × 1100 images. In one continuous interval the native camera pair counter advanced from 5,362 to 6,313 while the accepted count stayed at 3,939 and the scene visibility signal remained off. Later in the same run the game produced distinct samples, visibility returned and accepted submissions resumed within the same SteamVR client session.

Windows Graphics Capture did not create the theatre overlay on the inactive QA desktop. The private-desktop check establishes the suppression and recovery of the stereo scene. The theatre itself requires an SDR game window on the active Windows desktop in this release. Earlier normal-desktop tests observed the actual SteamVR theatre in menus and on pause.

In the chapter 11 desert, the same packaged plugin rendered 1500 × 1100 per eye. SteamVR accepted 994 matched, advancing pairs over 11.98796 seconds (82.92/s). There were zero mismatched native render stamps and zero busy skips. For 517 accepted pairs, both sampled eye images changed from the immediately preceding native render epoch. A separate 17-match image check identified binocular scene detail. A 72-frame side-by-side recording read both actual Valve mirror textures with the game registered as renderer. Concurrent PresentMon recorded 82.72 desktop presents/s with a median interval of 11.87 ms. The desktop trace did not report usable GPU busy time on the inactive desktop.

All 14 Release tests passed, including the content check, color conversion, optical sizing and installation round-trip. For this release, background rendering was exercised on a private Windows desktop at the recommended eye resolution. Physical headset scanout was not measured.

## Campaign observations

All 17 playable story chapters were sampled with the original controller actions using a virtual Xbox gamepad. All four interludes were watched to a natural transition, including the final credits. These are chapter samples. The full route from beginning to end was not played continuously. An original window image, two native eye images and action or transition evidence were reviewed for each chapter. [Bilingual chapter record](campaign.md)

The preview.6 counters from chapters 3–21 cover 2058.69 seconds across 19 game processes with High path tracing and frame generation disabled. SteamVR accepted 123,919 pairs. The mean by chapter ranged from 50.44 to 67.35 accepted pairs/s. The native eye stamps matched throughout those measured windows. The counter includes pairs with incomplete scenery. Separate pixel inspection found that the Slovakian road and the detention room each produced exactly identical eye images at one sampled point. The nightclub and MI6 corridor also lost most of the scenery. In other scenes, water, reflections and lighting differed substantially from the desktop.

## Preview.6 eye resolution

A cold upgrade from preview.5 using the packaged installer and `-EyeResolution Headset` was tested in the Iceland tent, with an RTX 5090 D on driver 617.14, High path tracing and DLSS frame generation off. The real game created two independently owned 1500 × 1100 HDR color textures. The Valve Null profile used a 90° vertical field of view and 63 mm eye separation.

| Observation | Result |
| --- | --- |
| SteamVR stereo submission | 720 eye pairs accepted in 11.9985661 s, or 60.01 pairs/s. All 720 had advancing, matching left and right engine render stamps. Left and right submission errors were both zero, with zero mismatched stamps and zero busy skips. |
| Changing game color | Both original 16 × 16 raw color sample grids changed in adjacent engine render epochs for 718 accepted pairs, or 59.84 confirmed pairs/s. |
| One captured mission pair | Of 1,650,000 pixel positions per source, 1,634,250 left and 1,634,712 right were nonzero. Left and right differed at 1,622,772 positions. A stereo feature check found 14 bidirectional matches. |
| Color conversion of that real pair | Shared exposure and FP16 output checked across 9,900,000 RGB components. Maximum linear error was 0.000488222. |
| Desktop presentation | A concurrent PresentMon capture of the game window measured 60.04 presents/s over 13.94 s. These timings describe desktop output. Physical headset scanout was not measured. |

The separate D3D12 WARP fixture checked the same 9,900,000 components of a synthetic pair, with maximum linear error below 0.000320. The release suite also checked 486 optical rays, allocation limits, size-switch stability, both install modes and preserving user settings on upgrade. All 13 release tests passed. [Eye resolution and test method](eye-resolution.md)

## Scene-camera gameplay verification for preview.5

On Retail 1.4.0.0, a virtual Xbox controller was used to play the Iceland prologue, including underwater prompts, shore, ravine, cave, camp and the A2 barracks. A saved checkpoint was resumed through the game's normal menu. Different portions used different diagnostic builds. The preview.5 run covered this route using a simulated headset. [Subsequent campaign survey](campaign.md)

| In-game check | Observed result |
| --- | --- |
| Real eye geometry | In a frozen camp scene the two 40° cameras measured 64.006 mm apart. Across the calibrated client capture, 34 character features moved a median of 36 pixels horizontally, while 39 distant dome features had a median shift of zero. |
| Live eye images | Separate 960 × 704 HDR targets were read together inside one game Present. In one A2 frame 652,284 left pixels and 654,525 right pixels had nonzero RGB, and 628,067 pixels differed between the eyes. Shared GPU exposure was checked against a CPU reference. |
| Menu and resume | While the real game was paused, an independent Valve API client observed the active scene relinquish output and the theatre become visible. On resume the overlay hid and SteamVR identified the actual game PID as its current scene renderer again. |
| A2 continuous activity | RTX 5090 D, driver 617.14, High path tracing, no DLSS frame generation. An early continuous build submitted 720 accepted pairs in 11.998 seconds. The desktop produced 60.04 presents/s in parallel, with median GPU-active time 8.96 ms. |
| Headset projection and native view stamps | In another 11.993-second sample with a 90° vertical headset projection, 920 pairs carried two advancing, matching offscreen render stamps. SteamVR accepted 725 pairs. For 467 accepted pairs the GPU also proved both original color samples changed relative to the immediately preceding engine epoch. Stamp mismatches recorded during the sample were zero. |
| A4 without visible helper geometry | In a 12.008-second sample both camera destinations advanced together 958 times, and SteamVR accepted 720 pairs. The stricter content witness confirmed 415 accepted pairs. Both render destinations reported zero visibility dependencies. A read-only observer recorded the undistorted SteamVR mirror for each eye. After the first black startup sample, all 83 recorded pairs had nonzero content in both eyes and different left/right pixels. The room, character, furniture and luggage were visible. |

The Valve Null HMD reported a 120 Hz display. No physical scans, headset comfort rating or continuous 120 unique accepted pairs/s were established. SteamVR recommendations, source resolution, application submissions, desktop presents and physical refresh measure different stages.

The 90° test used source images of 960 × 704 pixels. The simulated optics requested a horizontal crop of 0.13333 to 0.86667 in each source. The test runtime recommended a 1500 × 1100 symmetric source for full optical density. Review of the final compositor images showed visible grain on some surfaces and lighting differences from the desktop. Screen-space prompts and HUD text can be checked in the theatre with F9.

## Theatre preview 0.1.0-preview.4

The extracted Windows ZIP passed its GPU test-window check and read back a 1924 × 1140 Retail window in Iceland, including window decorations. The Valve Null compositor accepted the package's theatre texture and showed its overlay. The optional compatibility DLL reads the executable fingerprint and format table at SDK startup. It exports the plugin entry point without registering an in-game render callback. The nine Release tests passed.

## Tests performed during development

| Test | Result | Scope |
| --- | --- | --- |
| Windows x64 Release build | Passed | MSVC 19.51 and Windows SDK 10.0.26100 |
| Retail x64 eye transform and matrix selection | Passed in an isolated CPU fixture | Executed code from the fingerprinted Retail binary with six supplied IPDs. At 64 mm it produced X offsets of −32 mm and +32 mm. Twelve matrix-selection cases matched the expected 64-byte matrices. |
| Retail tracking dispatch to both camera entities | Passed in an isolated CPU fixture | The native update, tracking dispatch, eye filtering and local transform writes ran with two initially coincident cameras. IPDs of 64, 72 and 0 mm produced local offsets of ±32, ±36 and 0 mm, with one matching transform notification per eye per update. The parent world transform and the mission's GPU renderer were outside this check. |
| Retail target descriptor and slot selection | Passed in an isolated CPU fixture | The game code produced 1920 × 1080 × 1 in mono and 1504 × 1600 × 2 at stereo scale 1.0. Both native target slots were selected as expected. The enabled end-of-frame path called resolve before toggling its index; inactive frames retained their index. GPU draw work and the full game loop were outside this fixture. |
| Windows Graphics Capture readback | Passed | Captured the expected red centre pixel of a real 256 × 128 test window through D3D11 |
| Retail window and theatre overlay | Passed with a SteamVR Null HMD | The preview.3 binary captured the real Retail window. SteamVR accepted the texture and ShowOverlay. A second run kept the companion connected in normal mode. The Null driver reported 119.999992 Hz. |
| Retail input and prologue | Observed in game on the desktop | A virtual Xbox controller selected offline story mode on Rookie, completed three underwater stick prompts, reached shore, moved on the beach and resumed at the ravine checkpoint. This early run ended at the ravine. |
| Retail beach frame times | Measured on the desktop with stereo disabled | RTX 5090 D, driver 617.14, original graphics settings, below-normal process priority. One swapchain presented 1,057 application frames over 9.952 s (106.11/s). The median interval was 9.25 ms and P95 was 11.93 ms. |
| Retail ravine with path tracing High | Measured on the desktop with stereo disabled | The in-game options confirmed High path tracing and DLSS frame generation Off. 1920 × 1080 game content, normal process priority, stationary checkpoint, theatre active. The same RTX 5090 D presented 732 application frames over 9.928 s (73.63/s). Intervals were 13.21 ms median and 15.78 ms P95. All 731 exceeded 8.33 ms. |
| Retail Iceland prologue with native stereo armed | **Crashed before first accepted eye pair** | The retail plugin created both eye cameras and opened a Valve Null HMD scene session (63 mm IPD, 980 × 1100 per eye recommended). The game exited during level loading. No accepted-pair log or stereo capture was recorded. |
| D3D12 WARP geometry | Passed | Two 512 × 256 views of simulation tick 17, with 64 mm eye separation. Near/far disparities measured 17/4 pixels. A yellow marker was visible in 0 left-eye pixels and 18 right-eye pixels. |
| Invalid eye pairs | Rejected | Eye textures from different simulation ticks and a duplicated eye surface |
| Frame pacing calculation | Passed in simulation | A fixture with 120 eye pair submissions/s and 60 advancing game updates/s reported both rates separately. A five-second stall remained in the next window. |
| Scene submission protocol | Passed with a simulated compositor | The production frame path submitted two WARP textures in left/right order on the same DIRECT queue. A rejected right eye triggered frame cleanup. Submitting twice for one pose was rejected. |
| Hardware D3D12 scene submission | Passed with a SteamVR Null HMD | The RTX 5090 D rendered four synthetic updates and SteamVR accepted all eight eye submissions. The near and far disparities measured 17 and 4 pixels. These images used test geometry. |
| D3D12 array transfer, legacy and enhanced barriers | Passed | WARP readback of six frames, two slices, two mip levels and three rotating destination slots. All 4,836 RGBA pixels per test matched, including an asymmetric corner marker. |
| Menu transitions | Passed in simulation | Native gameplay, pause and intro-cinematic event handling, plus the event that hides and restores the separate theatre |
| Theatre visibility and window recapture | Passed with the real game window and SteamVR Null | An independent QA producer toggled the presentation signal twice while the unmodified preview.3 companion ran. Valve reported the overlay hidden on both activations and visible on both releases. The companion logged a fresh accepted game texture after each return. Mission-triggered switching still requires a working gameplay eye pair. |
| Plugin loader ABI | Passed in an isolated test process | Loaded the native DLL against the Retail OpenVR DLL. Registration, step, unload, reload and close completed using a simulated plugin host. This exercises DLL compatibility without running the game's renderer. |

WARP runs the D3D12 draw and depth tests in software. This test can run in the background with the headset disconnected. The desktop theatre uses Windows Graphics Capture and a SteamVR overlay. The test window verifies GPU readback. The additional Retail test verifies texture submission to the Valve compositor using the Null driver. Physical-headset presentation and sustained native stereo frame rate at maximum settings remain unmeasured.

## Retail renderer

The executable contains a dummy VR device with a native two-slice color target allocation path. A read-only sample from the running game found the dummy device selected and both target slots empty. The strings `stereo3d` and `cinema` are used when formatting diagnostic state. A game-side producer still needs to demonstrate that a mission draws the correct views into those slices on the same tick.

The public ZKntSDK exposes the current camera and D3D12 render passes. Its Streamline callback supplies constants to image processing. It does not establish a second full scene draw. The SDK's render and camera interfaces and Valve's D3D12 submission contract are the upstream references. [ZKntSDK](https://github.com/OrfeasZ/ZKntSDK/tree/e4af60005b340b6b36c6fc3d532766b5396de7f8) · [OpenVR D3D12](https://github.com/ValveSoftware/openvr/wiki/DirectX12)

## In-game acceptance

1. Capture the main menu, a playable scene, pause/resume and return to the main menu. Record the active output mode during each transition.
2. Trace each eye back to a distinct camera and color subresource in the same simulation tick. Check near/far disparity, eye order, motion, and a disoccluded region in the mission.
3. Record headset model, GPU/driver, game build, per-eye resolution, render scale, Ultra options and path-tracing level. Run a reproducible segment at 120 Hz with frame generation disabled.
4. Count unique simulation ticks with two completed views. Record CPU and GPU frame times and compositor drops/reprojection. Each new eye pair has approximately 8.33 ms of wall-clock budget.
