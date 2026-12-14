# 007 First Light VR

[中文](#安装) · [English](#installation)

游戏 / Game `1.4.0.0` (Windows x64 Retail) · 模组 / Mod `0.1.0-dev.openxr.26`

## 安装

1. 关掉 Windows 和游戏里的 HDR，退出游戏。连接头显，打开头显软件。小派用户选择 **Pimax OpenXR**。
2. 打开游戏文件夹。能同时看到 `Retail` 和 `Runtime` 这两个文件夹，就找对了。
3. 先[登录 GitHub](https://github.com/login)，再[下载插件](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759/artifacts/11543069704)。解压后，把里面的 `Retail` 文件夹复制到上一步的位置，和原来的 `Retail` 合并。
4. 下载[最新构建](https://github.com/gjc9620/007-first-light-vr/releases/download/v0.1.0-dev.openxr.26/FirstLightVR-0.1.0-dev.openxr.26-win64.zip)。在 `Retail` 旁边新建一个 `VR` 文件夹，把压缩包里的所有内容解压进去。
5. 打开 `VR`，确认能看到 `scripts` 文件夹。点顶部地址栏，输入 `cmd`，按回车。复制下面整行，粘贴到弹出的窗口里，再按回车。

   ```bat
   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\manage-camera.ps1 Install .. -Runtime OpenXR -EyeResolution Headset -DesktopWindow Original
   ```

6. 看到 **Install verified** 就装好了。关掉窗口，照常启动游戏。

## Installation

1. Turn off HDR in Windows and in the game, then close the game. Connect your headset and open its app. For Pimax, select **Pimax OpenXR**.
2. Open the game folder where you see `Retail` and `Runtime` side by side.
3. [Sign in to GitHub](https://github.com/login), then [download the plugin](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759/artifacts/11543069704). Unzip it and copy its `Retail` folder into the game folder. Merge the two `Retail` folders.
4. Download the [latest build](https://github.com/gjc9620/007-first-light-vr/releases/download/v0.1.0-dev.openxr.26/FirstLightVR-0.1.0-dev.openxr.26-win64.zip). Create a folder called `VR` next to `Retail` and unzip everything from the download into `VR`.
5. Open `VR` and check that you can see the `scripts` folder. Click the address bar at the top, type `cmd` and press Enter. Paste the line below into the window that opens and press Enter.

   ```bat
   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\manage-camera.ps1 Install .. -Runtime OpenXR -EyeResolution Headset -DesktopWindow Original
   ```

6. When you see **Install verified**, close the window and start the game as usual.
