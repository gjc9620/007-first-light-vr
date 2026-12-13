# First Light VR

[English](README.en.md) · [下载 ZIP](https://github.com/gjc9620/007-first-light-vr/releases/tag/v0.1.0-dev.openxr.26)

| 项目 | 版本 |
| --- | --- |
| VR 模组 | `0.1.0-dev.openxr.26` |
| 适用游戏 | 《007 First Light》Windows x64 Retail `1.4.0.0` |

安装脚本会核验游戏文件，请使用上表对应的游戏构建。

## 安装

1. 退出游戏，确认头显和 OpenXR 运行时可用。小派用户选择 **Pimax OpenXR**。关闭 Windows 和游戏的 HDR。
2. 下载指定的 SDK `ZKntSdk-0.0.0-e4af600-Release`，按包内目录结构解压到游戏根目录。从构建页下方的 **Artifacts** 下载。 [SDK 下载](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759)
3. 将模组 ZIP 完整解压到单独的文件夹，在该文件夹打开 PowerShell。把命令中的示例路径改为包含 `Retail` 和 `Runtime` 的游戏根目录。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Install -GameDirectory 'D:\Games\007 First Light' -Runtime OpenXR -EyeResolution Headset -DesktopWindow Original
```

4. 照常启动游戏。安装命令保留原桌面窗口大小。

## 操作

- **F8** 或同一手柄上快速按 **L3 → 松开 → L3**，回正大屏。
- **F9** 切到原画大屏，可查看缺失的字幕和提示。再按一次恢复自动切换。

## 卸载

退出游戏，在模组解压目录执行，把示例路径改为你的游戏根目录。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\manage-camera.ps1 Uninstall -GameDirectory 'D:\Games\007 First Light'
```
