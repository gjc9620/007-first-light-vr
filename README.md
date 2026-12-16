# 007 First Light VR

**[下载最新版 / Download for Windows](https://github.com/gjc9620/007-first-light-vr/releases/download/v0.1.0-dev.openxr.28/FirstLightVR-0.1.0-dev.openxr.28-win64.zip)** · [中文](#安装) · [English](#installation)

游戏 / Game `1.4.0.0` (Windows x64 Retail) · 模组 / Mod `0.1.0-dev.openxr.28` · OpenXR

## 安装

1. 在游戏里按下表设置画质，退出游戏。关闭 Windows HDR。连接头显，打开头显软件。小派用户选择 **Pimax OpenXR**。
2. 打开游戏目录，找到并排的 `Retail` 和 `Runtime` 文件夹。
3. [登录 GitHub](https://github.com/login) 后[下载 ZKntSDK 插件](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759/artifacts/11543069704)。解压，把里面的 `Retail` 复制到游戏目录，合并同名文件夹。
4. 在 `Retail` 旁边新建 `VR` 文件夹，把[模组 ZIP](https://github.com/gjc9620/007-first-light-vr/releases/download/v0.1.0-dev.openxr.28/FirstLightVR-0.1.0-dev.openxr.28-win64.zip) 解压到 `VR`。**只有上一步的插件包里有 `Retail`。**
5. 打开 `VR`，确认能看到 `scripts` 文件夹。在地址栏输入 `cmd`，按回车。复制下面整行，粘贴到弹出的窗口里，按回车。

   ```bat
   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\manage-camera.ps1 Install .. -Runtime OpenXR -EyeResolution Headset -DesktopWindow Original
   ```

6. 看到 **Install verified** 就装好了。双击游戏目录下的 `Retail\FirstLightVR\VR-Settings.cmd`，选「头显推荐」，倍率设为 **0.75**，保存后照常启动游戏。

### 推荐画质

| 设置 | 推荐值 |
| --- | --- |
| 游戏画质 | 先选 **高**，纹理过滤选 **8×** |
| 路径追踪、游戏内帧生成、HDR | **全部关闭** |
| DLSS 超分辨率（支持时） | **自动**，最后再选。画质显示「自定义」是正常的 |
| VR 分辨率倍率 | 建议 **0.75×**。还卡就退出游戏，改成 **0.50×** 再启动 |

> **RTX 5090 帧率参考（玩家反馈）**
>
> 关闭 OFXR Bridge 时约 **40 FPS**。开启 OFXR Bridge 补帧后，头显显示帧率勉强能到 **90 FPS**。游戏内的帧生成仍要关掉。

## Installation

1. Apply the settings below and close the game. Turn off Windows HDR. Connect your headset and open its app. For Pimax, select **Pimax OpenXR**.
2. Open the game folder where `Retail` and `Runtime` appear side by side.
3. [Sign in to GitHub](https://github.com/login) and [download ZKntSDK](https://github.com/OrfeasZ/ZKntSDK/actions/runs/37763993759/artifacts/11543069704). Unzip it and copy its `Retail` folder into the game folder. Merge the two `Retail` folders.
4. Create a folder called `VR` next to `Retail`. Extract the [mod ZIP](https://github.com/gjc9620/007-first-light-vr/releases/download/v0.1.0-dev.openxr.28/FirstLightVR-0.1.0-dev.openxr.28-win64.zip) into `VR`. **Only the ZKntSDK download contains a `Retail` folder.**
5. Open `VR` and check that you can see `scripts`. Type `cmd` in the address bar and press Enter. Paste the line below into the window that opens and press Enter.

   ```bat
   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\manage-camera.ps1 Install .. -Runtime OpenXR -EyeResolution Headset -DesktopWindow Original
   ```

6. When you see **Install verified**, open `Retail\FirstLightVR\VR-Settings.cmd` in the game folder. Choose **Headset default**, set **Scale** to **0.75**, click **Save** and launch the game as usual.

### Recommended graphics settings

| Setting | Recommended value |
| --- | --- |
| Graphics | Select **High** first. Use **8×** texture filtering |
| Path tracing, in-game frame generation and HDR | Turn **all three off** |
| DLSS Super Resolution (if available) | Choose **Auto** last. The preset may now show **Custom** |
| VR resolution scale | Start at **0.75×**. If the game stutters, close it, change to **0.50×** and relaunch |

> **RTX 5090 performance (player report)**
>
> With OFXR Bridge off, the game runs at about **40 FPS**. With OFXR Bridge on, the headset can just reach **90 FPS** including generated frames. Keep in-game frame generation off.
