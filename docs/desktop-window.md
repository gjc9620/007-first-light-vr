# Desktop window size and stereo performance

The game renders its desktop view alongside the two VR cameras. At the parked Defender in chapter 11, manually shrinking the desktop from 1920 × 1080 to 960 × 540 raised the accepted stereo rate from 63.80 to 84.12 pairs/s. A second comparison at the same spot went from 64.65 to 80.87 pairs/s. Both VR cameras produced 1500 × 1100 sources at every tested desktop size.

## Preview.10 compact window option

Enable `-DesktopWindow Compact` in the [installer](setup-en.md#optional-compact-desktop). The default for a fresh installation is `Original`. An upgrade with no desktop argument preserves the previous choice. The [eye resolution](eye-resolution.md) is independent.

The companion waits for 1.5 seconds of continuous stereo, then asks the game to resize its client to 960 × 540. It uses the window associated with the game's primary swapchain. It leaves the position and keyboard focus alone. It only acts on a regular resizable 16:9 window at least 1280 × 720. Both saved window dimensions must match the measured client. Full-screen, borderless, maximized and minimized windows do not qualify.

A switch to theatre normally restores the original size. During the first two seconds after shrinking, the companion allows the swapchain to settle before responding to an interruption in stereo. It waits at least four seconds after a restore before trying another shrink. If the game clamps the resize or the player changes to a different size, the companion gives up automatic resizing for the session.

This Retail build saves window dimensions immediately. On direct exit from gameplay the companion can restore the two saved dimensions in the game's per-user settings. It first needs to have observed a successful automatic resize. It waits for that specific game to exit, checks for another running game and checks that the saved size still reads 960 × 540. A forced shutdown of the companion or exiting at the instant of a resize can leave a small window. Select the desired size in the game and use `-DesktopWindow Original` if this happens.

### In-game check

With Compact enabled, preview.10 delivered **2606 matched pairs in 32.005 seconds (81.42 pairs/s)** at the same parking spot. The primary image was 960 × 540 and both game cameras still rendered 1500 × 1100. A theatre toggle restored a 1920 × 1080 game image. Enabling stereo again returned the primary to 960 × 540. Quitting directly from compact gameplay restored the saved 1920 × 1080 dimensions and preserved the window position. [Measurement details](verification.md#preview10-compact-desktop)

## Preview.9 measurements

All nine intervals came from one game process at the same stationary vehicle in the Mauritanian desert. The RTX 5090 D ran native DLAA, High path tracing, the higher simulation quality and no frame generation. Each stereo interval counted new engine render epochs with an accepted left and right submission to SteamVR's Null headset. PresentMon measured the game's desktop independently. The three theatre controls disabled both VR cameras and continued presenting the original game image on the theatre screen. [Game and headset measurement details](verification.md)

| Run order | Desktop client | VR mode | Accepted pairs/s | Desktop presents/s | Desktop interval P95 |
| --- | --- | --- | ---: | ---: | ---: |
| A | 1920 × 1080 | Stereo | 63.80 | 63.86 | 17.69 ms |
| B | 960 × 540 | Stereo | 84.12 | 83.76 | 13.94 ms |
| C | 640 × 360 | Stereo | 86.61 | 86.08 | 13.21 ms |
| D | 640 × 360 | Theatre | — | 99.84 | 11.41 ms |
| E | 960 × 540 | Theatre | — | 101.41 | 11.27 ms |
| F | 1920 × 1080 | Theatre | — | 70.78 | 15.69 ms |
| G | 1920 × 1080 | Stereo | 64.65 | 64.65 | 17.17 ms |
| H | 1280 × 720 | Stereo | 76.54 | 76.53 | 15.85 ms |
| I | 960 × 540 | Stereo | 80.87 | 80.94 | 14.87 ms |

The two 540p measurements improved the pair rate by 31.9% and 25.1% over their respective 1080p measurements. Going from 540p to 360p in the first sequence added 2.50 pairs/s. The six stereo intervals lasted 14–22 seconds each and recorded zero left/right epoch mismatches. The second 540p interval recorded one busy skip. The others recorded zero.

**Native 120 pairs/s at the highest game settings remains a target.** The fastest stereo result here was 86.61 pairs/s. Every recorded desktop interval exceeded the 8.33 ms budget in this scene, including the theatre controls. These measurements cover one stationary outdoor scene and the software headset. A physical headset's refresh, motion-to-photon latency and results in other scenes need their own measurements.
