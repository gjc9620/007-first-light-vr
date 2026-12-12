# 双眼暗部离线回放 / Offline stereo surface replay

这是一套独立的开发测试，**不会改变玩家安装包、游戏文件或 SteamVR 设置**。从同一渲染帧的两张原生眼图出发，测试能否用第三台相机的颜色估算两眼共同缺失的暗部。两眼各自使用自己的深度和相机矩阵。已有非零颜色的像素保持原样。

第 11 节停车场景中，备胎字样重新可见，但车体细边仍有黑线。车下大片地面超出主相机视场，无法从主画面取色。简报播放期间，主屏和双眼可能显示不同的场景。局部深色字幕、玻璃或半透明图标也可能通过检查。**实验不具备默认开启条件。** 玩家可按 F9 查看完整原画。

## Build and run the synthetic tests

From the repository root in PowerShell, use a Visual Studio x64 C++20 toolchain, Windows SDK and CMake 3.22 or later. Python 3.10+ enables the seven standard-library tests for the independent scene check. No game, VR runtime, capture files or network access are required.

```powershell
cmake -S tests/surface_replay -B build/surface-replay -A x64
cmake --build build/surface-replay --config Release
ctest --test-dir build/surface-replay -C Release --output-on-failure
```

Both D3D12 tests request the software WARP adapter and verify its identity. The first uses different primary and eye dimensions, unaligned rows and partial workgroups. The second compiles [restore.hlsl](restore.hlsl) and runs 21 synthetic scenes. It checks nonzero RGB and alpha preservation, stale frame IDs, gain limits, missing depth, occlusion, bright or saturated overlays and perspective disparity. A foreground edge 0.00125 pixels from a sampling boundary exercises the additional depth footprint. At 4 m and 8 m the test landmarks have 4 px and 2 px disparity, respectively.

## Shared reference weighting

The optional three-pass replay estimates candidate colors, projects compatible candidate masks into the same primary view, then scales the estimate in both eyes using one support map. Near a support boundary the weight tapers to zero. The shared-weight WARP regression covers equal-size views and eyes with twice the primary width and height. It checks matching eye output, tapered boundaries, unchanged native color and alpha, and rejection of stale primary stamps.

With the tool built as shown above, pass a verified capture and a new result directory.

```powershell
py -3 -B tests/surface_replay/shared_reference.py ./build/surface-replay/Release/SurfaceReplay.exe capture shared-results
```

Use a primary raster that fits within the eye raster. The script keeps the binary contract below, requires both the stored permission and the independent scene check, and writes the two final eye planes, their change flags, and the check report. Append `--hardware` to compare D3D12 hardware output. The replay stages exchange files through a temporary directory. Their elapsed time includes disk I/O, texture uploads and readbacks.

In the chapter 11 Dream Air-size experiment on an RTX 5090 D, two wider primary viewpoints were captured while the scene was frozen. A shared support map filled roughly 204,000–206,000 zero-RGB pixels per eye at 3840 × 3552. The 95th-percentile boundary luma jump fell from about 49–50 to 1.5–1.7 eight-bit code values. Matched eyes stayed below 0.54 codes at P95. The GPU support masks matched an independent CPU reference at all primary pixels. An additional GPU weighting run had identical change masks and differed from the uploaded-weight output by one FP16 step at 10–15 pixels per eye. These are offline measurements from a separate frozen-scene harness.

Both wide-angle references failed the regular scene check. The frozen experiment relied on separately verified game time and camera provenance. The public script retains the regular scene check and exact stamp requirement. The player build excludes the replay. Motion, live cost and physical-headset comfort remain unverified.

## Replay an existing capture

The player build does not export these surfaces. Developers with their own verified captures can run the independent scene check first. A valid but rejected file returns a JSON report with `allow=false` and exit code zero. Malformed files return 2. The following example stops if the saved decision would allow a frame that the independent check rejects. Set `$inputDir` to the source directory and use a fresh output path.

```powershell
$inputDir = 'capture'
$testDir = 'tests/surface_replay'
$report = py -3 -B "$testDir/validate_agreement.py" $inputDir
if ($LASTEXITCODE) { throw 'Invalid capture' }
$check = $report | ConvertFrom-Json
if ($check.stored_acceptance -and !$check.allow) { throw 'Scene or frame mismatch' }
& ./build/surface-replay/Release/SurfaceReplay.exe "$testDir/restore.hlsl" $inputDir results
if ($LASTEXITCODE) { throw 'Replay failed' }
```

The executable uses the stored permission bit. It does not run Python or independently verify the capture provenance. The Python tool computes a separate decision from scene structure and frame IDs without changing the stored bit. A stored zero keeps both eyes unchanged. Append `--hardware` to the executable command for a separate hardware comparison. The three output files are published together in a new directory. Existing results are never replaced.

### Binary contract

All planes use the top-left origin, tightly packed little-endian rows and the same viewport for color and depth within each view. Inputs must be synchronized. A matching integer alone cannot establish that a texture belongs to the indicated camera. The caller must establish camera identity, completion, projection and frame ownership during acquisition.

| Input | Layout |
| --- | --- |
| `size.txt` | Four decimal integers, primary width and height followed by eye width and height |
| `main.raw` | Display-encoded RGBA8 SDR loaded as UNORM, with explicit sRGB decoding |
| `left.rgba16f`, `right.rgba16f` | Independently rendered linear half-float RGBA, finite nonnegative channels |
| `main.f32`, `left.f32`, `right.f32` | Float32 reverse-Z hardware depth, zero for missing geometry |
| `constants.bin` | 480 bytes in the following order, matching shader register b0 |

| Offset | Type | Meaning |
| --- | --- | --- |
| 0 | 4 × uint32 | Dimensions as in `size.txt` |
| 16 | 4 × uint32 | Stored acceptance (0 or 1), frame, left stamp, right stamp |
| 32 | 3 × float4 | Primary, left and right depth terms. Each holds projection entries P[3,2], P[2,2], 0, 0 |
| 80 | 6 × float4x4 | Row-major clip transforms, left→primary, right→primary, left→right, right→left, primary→left, primary→right |
| 464 | float, float, uint32, uint32 | Shared exposure gain, strength in [0,1], primary stamp, reserved zero |

For row vectors and camera-to-world matrices C, compute each transform in double precision as `inverse(Psrc) × Csrc × inverse(Cdst) × Pdst`, then store Float32. Use the actual projection, including any subpixel jitter. Axial distance is `P[3,2] / (depth + P[2,2])`. Output files contain two eye planes in the original format and `flags.u32` with one uint32 per eye-grid coordinate. Bit 0 marks a left change, bit 1 marks a right change.

## Acceptance and limitations

1. The independent screen check samples 24 × 14 positions and compares local log-luminance changes across depth-consistent, visible surfaces. It requires at least 64 usable sites and 24 strong edges, at least six in each direction. At least 80% of edges must agree, with at least three edges and 60% agreement per quadrant. A small overlay can evade this check.
2. The shader requires matching nonzero frame stamps, a stored permission of 1 and valid gain and strength. For an exact RGB zero it checks a 3 × 3 depth neighborhood, projects to both other views, checks their four bilinear taps and projects back within 0.34 pixels. Near an integer coordinate it also checks the adjacent depth footprint. A nonzero opposite-eye color at any of the four taps vetoes the estimate.
3. The estimate uses dim, low-chroma primary colors away from outer frames and common subtitle areas. It scales the linear display color by the selected strength and attenuation, then reverses the shared exposure curve. Genuine black materials, dark UI, transparency and view-dependent reflections remain ambiguous. The estimate does not reconstruct lighting outside the primary view.

### Retail chapter 11, offline results

Two independent processes supplied four briefing frames and four stationary driving frames. Each frame had a 1920 × 1080 primary and two 1500 × 1100 eyes. Shared gain was estimated from the two original eyes without exposure history. Strength was 0.72. The table uses the public checker with Float32 transforms.

| Scene and render frame | Matching edges | Left changes | Right changes |
| --- | ---: | ---: | ---: |
| Briefing 4276 | 12/30 | 0 | 0 |
| Briefing 4394 | 26/46 | 0 | 0 |
| Briefing 7546 | 26/61 | 0 | 0 |
| Briefing 10855 | 21/49 | 0 | 0 |
| Parked 14241 | 42/44 | 31,304 | 31,236 |
| Parked 14993 | 48/51 | 32,503 | 32,389 |
| Parked 15076 | 46/47 | 32,473 | 32,428 |
| Parked 15159 | 47/50 | 32,409 | 32,319 |

The original camera-matrix check scored frame 14993 at 48/49. One projected coordinate rounded to the other side of an integer boundary in the replay format. Both checks accepted that frame. All eight decisions agreed.

Across 26.4 million eye pixels, WARP and an RTX 5090 D chose identical masks. The maximum absolute difference between restored half-float channels was 0.000244140625. All 257,061 changed eye pixels were inside the independent double-precision geometry reference. Original nonzero RGB and all alpha values were preserved. In a 48 × 48 spare-wheel sample, 2,256 pixels per eye received estimates in every parked frame. Measured horizontal disparity was 12 pixels against a predicted 12.36 pixels, with zero measured vertical offset.

The captures are separate samples. Continuous motion, temporal stability, physical headset comfort and live rendering cost remain unverified. These tests make no claim about achieving 120 FPS. No gameplay captures or game binaries are distributed here.
