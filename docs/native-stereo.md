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

When neither eye slot is occupied, the module loads the Retail camera template
`01E992B4CD1DD5C8` through the game's entity factory and spawns its root under
the active main camera. The template contains `VRCameraLeft` and `VRCameraRight`,
with eye indices 0 and 1 and `m_bAutoParentToCurrentCamera` enabled on both.
A registered pair can also belong to the level. The module reuses those cameras
only when both of their live graph nodes match the device slots in eye order.
It waits on an incomplete pair or a graph slot belonging to a different camera.
It rechecks both registrations after headset initialization before requesting
native stereo. On exit it deletes its own template instance and preserves
any newer level camera displaced by the game's destructor.

For its own rig, the adapter waits for the game to construct both camera
nodes. It validates each entity's eye index, the node type, the pointer back
to the entity and membership in the renderer's live camera list. While the
device is idle it can register the verified pair in one atomic operation
when both graph slots are empty. The game's node destructor clears its own
slot on removal. The adapter leaves partial and conflicting registrations alone.

Headset IPD determines the requested separation of the game's two cameras. Turning and
view direction use the game's camera controls. The native dummy device keeps
its own projection settings. Canted displays and headset-specific asymmetric
frusta have not been calibrated. The module scales the native 1500 脳 1600 eye
target to cover SteamVR's recommended dimensions. Engine-internal resolution
scaling, temporal reconstruction, and graphics quality settings also affect
the rendered detail.

## Build-specific renderer evidence

The optional **Ctrl+Shift+F7** capture runs after both SteamVR submissions
succeed. It queues copies of that exact `StereoPair` on its original DIRECT queue
before the ring slot's retirement fence. Each eye returns to
`PIXEL_SHADER_RESOURCE`. A separate worker waits on the copy fence, reads
padded rows from a readback buffer and encodes straight-alpha, 8-bit PNGs.
The file-level WARP test uses independent 67 × 9 synthetic RGBA and BGRA patterns.
It decodes the saved eye files and checks every channel in every pixel, metadata
and a failed write followed by a second successful capture.

| Observation | Location in 1.4.0.0 (image-relative) |
| --- | --- |
| Device creation and initialization | `0xE9DE42` creates the dummy device. Its vtable is `0x2E79510`. The default disconnected state was also observed in the running unmodified game. |
| Mode request | `0x7F7A60` operates on the VR manager at `0x5E1A900`. Capability controls whether a request can reach the device state machine. |
| Allocation | `0xF12370` selects a two-slice color array in stereo mode. Device presence and allocation are handled on the engine's normal update path at `0xD3E67A`. |
| Camera separation | `0xF1206B` reads IPD and constructs paired origins. The device sends the left and right poses as events `0x11` and `0x12` at `0xF1220B` and `0xF1221C`. Each registered camera filters for its authored eye at `0xC6DC35` and `0xC6DC58`. It copies rotation and translation into the camera and schedules its render update at `0xC6DCE5`. |
| Retail eye rig | `0xC6DD3F` reaches `0xF0FE50`, which registers an eye entity by its authored eye number. `0xC6DB6D` reaches `0xF0FE70`, which clears that numbered slot. |
| Camera graph | `0xC94576` sets the VR-camera flag. The packet at `0xC1B14F` and node update at `0xDAC59E` carry it into the renderer. The stereo branch at `0xE7F92E` uses the two graph nodes via `0xF10292` and `0xF102A3`. Before submitting a new node pair, the module checks both live camera graph registrations and their world-space separation against headset IPD with an 8 mm tolerance. |
| Entity and graph lifetime | `0xD9962A` sets the camera node vtable. `0xD9A852` and `0xD9A8DE` establish reciprocal entity/node pointers. The list insertion at `0xD99718` and removal at `0xDABD20` use the registry's critical section. Graph destruction at `0xDABD88` and `0xDABDB0` compares identity before clearing each eye slot. |
| Eye matrix selection | `0xE84E40` reads per-view matrices using the low bit of the view index when the view count permits it. The mono branch reads the first pair of matrices. |
| End of frame | `0xF12352` resolves the virtual backbuffer before toggling the double-buffer index. The adapter records the initial write index and reads both array slices only after an index flip. The resolve function queues a cleanup at `0xF10D53` whose callback at `0xF501F0` clears the per-pass resolve flag. |
| Resource and queue | `0xF12B93` creates texture wrappers. `0xD522E7` reads the D3D12 resource and tracked layout. `0xD51179` supplies the swap-chain command queue. |
| Menu notifications | The engine dispatches gameplay and pause events at `0xF0DE80`. The module subscribes to the same game-loop events at `0x7BFEA0` and unregisters at `0x7C0100`. |

At SDK presentation time, the module checks the source format, sample count,
array size and layout. The GPU copy restores the original layout. At the start
of each scene session it samples both copied eyes until it sees usable image
content. A pixel difference can also result from postprocessing, so checking
near/far parallax visually in a mission remains part of acceptance. Each five-second
window reports accepted pairs/s, independently observed advancing game updates/s,
and the p95, p99 and maximum interval between successful submissions. Intervals
include stalls. SteamVR window counters report presents, reprojected frames and
dropped frames for this process when available. A separate latest-frame sample
reports GPU time and client interval. The display frequency comes from
SteamVR's HMD property. The per-pair serial counts observed buffer changes. Separate
frame buffers alternate over time, and the two eye layers come from the same
buffer. A 15-second submission timeout disarms the request and returns the
renderer to its original mode. The module restores the capability, presence,
IPD and render scale it captured before activation.

### Development build timing fields

After preview.3, a successful capture also records `cameraBaselineMm` and `gameUpdateAtBufferObservation`. The latter counts advancing game-frame callbacks when the plugin observes the resolved source buffer. A five-second pacing report counts how many submitted pairs saw a different update counter from the preceding submission. Several updates between two submissions count as one such pair. This observation can reveal repeated submissions during one update. Establishing which simulation tick produced a particular texture requires a render-side frame identifier.
