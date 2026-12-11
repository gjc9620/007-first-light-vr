# Native stereo integration (experimental)

This module targets the x64 Windows Retail 1.4.0.0 executable with SHA-256
`f1fea9ff7bb4f5b8e374e688b24a66cab4655e4acdc3c86bca4205e4b0c2106b`.
It requests two native camera views and submits the two layers of a completed
game texture to SteamVR. Validation of the image in a playable mission and a
headset performance measurement are still pending.

## Using the module

1. Install the build of ZKntSDK specified in the main README. Put
   `FirstLightNativeStereo.dll` in `Retail\mods` and enable that mod in ZKntSDK.
2. Start the theatre companion and the game. The module observes the SDK's presentation
   callbacks and deduplicates them by source slot.
3. In the game window, press **F9** to arm stereo. The module follows native
   gameplay start/stop, pause/resume and intro cinematic events, and checks
   for a local character and advancing game time. In-game interfaces that
   leave all gameplay signals active may stay in stereo.
4. Check the SDK log for the requested headset IPD, the recommended eye size,
   the sampled pixel ranges and the first accepted two-layer frame. Successful
   submission hides the companion's screen. Press **F9** again to disarm.

Headset IPD determines the separation of the game's two cameras. Turning and
view direction use the game's camera controls. The native dummy device keeps
its own projection settings. Canted displays and headset-specific asymmetric
frusta have not been calibrated. The module scales the native 1500 × 1600 eye
target to cover SteamVR's recommended dimensions. Engine-internal resolution
scaling, temporal reconstruction, and graphics quality settings also affect
the rendered detail.

## Build-specific renderer evidence

| Observation | Location in 1.4.0.0 (image-relative) |
| --- | --- |
| Device creation and initialization | `0xE9DE42` creates the dummy device. Its vtable is `0x2E79510`. The default disconnected state was also observed in the running unmodified game. |
| Mode request | `0x7F7A60` operates on the VR manager at `0x5E1A900`. Capability controls whether a request can reach the device state machine. |
| Allocation | `0xF12370` selects a two-slice color array in stereo mode. Device presence and allocation are handled on the engine's normal update path at `0xD3E67A`. |
| Camera separation | `0xF1206B` reads IPD, halves it and constructs paired origins on opposite sides of the camera. The adapter checks those origins before using the texture. |
| End of frame | `0xF12352` resolves the virtual backbuffer before toggling the double-buffer index. The adapter reads both array slices of that completed slot. |
| Resource and queue | `0xF12B93` creates texture wrappers. `0xD522E7` reads the D3D12 resource and tracked layout. `0xD51179` supplies the swap-chain command queue. |
| Menu notifications | The engine dispatches gameplay and pause events at `0xF0DE80`. The module subscribes to the same game-loop events at `0x7BFEA0` and unregisters at `0x7C0100`. |

At SDK presentation time, the module checks the source format, sample count,
array size and layout. The GPU copy restores the original layout. At the start
of each scene session it samples both copied eyes until it sees usable image
content. A pixel difference can also result from postprocessing, so checking
near/far parallax visually in a mission remains part of acceptance. Every five
seconds the log reports accepted new frame pairs per second, plus a snapshot
of the latest SteamVR frame's GPU time, client interval, present count and
additional scanouts of the previous frame. The display frequency comes from
SteamVR's HMD property. The per-pair serial counts observed buffer changes. Separate
frame buffers alternate over time, and the two eye layers come from the same
buffer. A 15-second submission timeout disarms the request and returns the
renderer to its original mode. The module restores the capability, presence,
IPD and render scale it captured before activation.
