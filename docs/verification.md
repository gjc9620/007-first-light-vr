# Verification record

## Target

Windows x64 Retail build 1.4.0.0 of 007 First Light. The inspected executable had a valid IO INTERACTIVE A/S Authenticode signature and SHA-256 `f1fea9ff7bb4f5b8e374e688b24a66cab4655e4acdc3c86bca4205e4b0c2106b`.

The upstream ZKntSDK Release ZIP for commit `e4af600` has GitHub Actions SHA-256 `1dc8f6b18ea3e22a03505d1f2ab7786090f5090b3ed8f6b9de4d5f8b60c74570`. The installed `Retail/ZKntSdk.dll` used for these runs has SHA-256 `989cb5774a0824d661ddaa68f50205b73aedcc8ac8089a0f679406e2ebd7eedf`. [Upstream build](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759)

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
| Retail input and prologue | Observed in game on the desktop | A virtual Xbox controller selected offline story mode on Rookie, completed three underwater stick prompts, reached shore, moved on the beach and resumed at the ravine checkpoint. The rest of the campaign awaits testing. |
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
