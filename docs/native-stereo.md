# Native stereo compatibility on Retail 1.4.0.0

The Iceland ravine test reached the game's two eye cameras. The renderer then exited before it produced a stereo pair for SteamVR. **The theatre companion is the playable mode in this release.** It displays the game on a large screen throughout menus and gameplay.

The optional `FirstLightNativeStereo.dll` replaces the experimental DLL used by earlier previews. The SDK loads it from `Retail/mods`. On startup it reads the running executable's on-disk image and writes one compatibility message to `Retail/ZKntSDK.log`. The DLL contains no gameplay or render callbacks. It has no hotkeys. The theatre companion runs independently.

## What the mission test established

| Observation | Result |
| --- | --- |
| Test environment | A playable Iceland ravine checkpoint on Retail 1.4.0.0, an RTX 5090 D and SteamVR's simulated headset. The runtime reported 120 Hz, 980 × 1100 recommended pixels per eye and 63 mm IPD. |
| Eye cameras | The game created two camera entities, attached them to the same player-camera parent and updated their local positions to approximately −31.5 and +31.5 mm. Their cached world positions were about 63 mm apart. |
| Native render target | A mission test observed the native device allocating a 752 × 800 four-layer internal target. The renderer provides a layout-specific resolve shader and a separate final two-layer texture. |
| Render failure | During the terrain scene, the G-buffer pass requested a combination of color and depth formats absent from the Retail renderer's pipeline format table. The process stopped before SteamVR accepted a pair. |
| Performance | 120 Hz is the simulated display setting. A native stereo frame rate could not be measured. |

## Reproducing the compatibility check

`FirstLightVR-NativeCompatibilityTest` can verify the finding against a local game installation without launching the game or SteamVR. From the project root, substitute your build and game paths as needed.

```powershell
cmake -S . -B build -A x64 -DFLVR_BUILD_ZKNT_PLUGINS=ON
cmake --build build --config Release --target FirstLightVR-NativeCompatibilityTest
ctest --test-dir build -C Release -R native-renderer-compatibility --output-on-failure
& ".\build\integrations\native-stereo\Release\FirstLightVR-NativeCompatibilityTest.exe" "D:\Games\007 First Light\Retail\007FirstLight.exe"
```

The file check accepts SHA-256 `f1fea9ff7bb4f5b8e374e688b24a66cab4655e4acdc3c86bca4205e4b0c2106b`. It compares all 44 format entries with the exact combination requested by that executable. A different build returns an unrecognized-build result. The regular CTest uses independent format-table fixtures and checks that the test executable itself is rejected.

## Retail renderer evidence

Addresses below are relative to the x64 executable's image base.

| Location | Evidence |
| --- | --- |
| `0xDAD720` | The main camera tests the VR display state, current view count, camera graph flag and target view count to select multiview. |
| `0xEFC047`, `0xEFC056`, `0xEFD553`, `0xEFD590` | Camera traversal passes the multiview selection to the G-buffer factory. |
| `0xD80EA2`, `0xD80EB2`, `0xD8109D`, `0xD812B0`, `0xD8149F` | The multiview layout uses depth format 20 and the four color formats 24, 28, 28 and 37 in that order. The mission crash recorded this combination. |
| `0xD2DE90` | The device packs each attachment format into a seven-bit field. This layout yields `0x253870C14`. |
| `0xD2DFEC–0xD2E015` | The renderer searches the table and rejects an unlisted layout. The crash dump stopped at this rejection. |
| `0x2C487F0–0x2C48950` | The 44-entry table begins at raw file offset `0x2C46DF0`. It contains the standard G-buffer formats and lacks `0x253870C14`. |

Stereo with two ordinary camera passes in the same game update is a separate development path. No gameplay stereo output from that path is included in this release.
