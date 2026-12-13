# First Light VR

[中文安装](#安装) · [English installation](#installation) · [下载 ZIP / Download ZIP](https://github.com/gjc9620/007-first-light-vr/releases/tag/v0.1.0-dev.openxr.26)

- **模组版本 / Mod version** `0.1.0-dev.openxr.26`
- **适配游戏 / Compatible game** 007 First Light, Windows x64 Retail `1.4.0.0`

## 安装

1. 退出游戏，确认头显和 OpenXR 运行时可用。小派用户选择 **Pimax OpenXR**。关闭 Windows 和游戏的 HDR。
2. 在构建页的 **Artifacts** 下载 `ZKntSdk-0.0.0-e4af600-Release`，按包内目录结构解压到游戏根目录。[SDK 下载](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759)
3. 将模组 ZIP 解压到单独的文件夹，在该文件夹打开 PowerShell。把示例路径换成包含 `Retail` 和 `Runtime` 的游戏根目录，再执行命令。

   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Install -GameDirectory 'D:\Games\007 First Light' -Runtime OpenXR -EyeResolution Headset -DesktopWindow Original
   ```

4. 安装完成后，照常启动游戏。

## Installation

1. Close the game. Check that headset tracking and OpenXR are ready. On Pimax, select **Pimax OpenXR**. Turn off HDR in Windows and in the game.
2. Download `ZKntSdk-0.0.0-e4af600-Release` from **Artifacts** on the SDK build page. Extract it into the game directory and keep the archive's folder structure. [SDK download](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759)
3. Extract the mod ZIP to a separate folder and open PowerShell there. Replace the example path with the game directory containing `Retail` and `Runtime`, then run the command.

   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Install -GameDirectory 'D:\Games\007 First Light' -Runtime OpenXR -EyeResolution Headset -DesktopWindow Original
   ```

4. Launch the game after installation.
