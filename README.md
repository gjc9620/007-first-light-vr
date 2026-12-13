# First Light VR

[English](README.en.md) · [下载 ZIP](https://github.com/gjc9620/007-first-light-vr/releases/tag/v0.1.0-dev.openxr.26)

- **模组版本** `0.1.0-dev.openxr.26`
- **适配游戏** 《007 First Light》Windows x64 Retail `1.4.0.0`

## 安装

1. 退出游戏，确认头显和 OpenXR 运行时可用。小派用户选择 **Pimax OpenXR**。关闭 Windows 和游戏的 HDR。
2. 在构建页的 **Artifacts** 下载 `ZKntSdk-0.0.0-e4af600-Release`，按包内目录结构解压到游戏根目录。[SDK 下载](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759)
3. 将模组 ZIP 解压到单独的文件夹，在该文件夹打开 PowerShell。把示例路径换成包含 `Retail` 和 `Runtime` 的游戏根目录，再执行命令。

   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Install -GameDirectory 'D:\Games\007 First Light' -Runtime OpenXR -EyeResolution Headset -DesktopWindow Original
   ```

4. 安装完成后，照常启动游戏。
