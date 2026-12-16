# SPDX-License-Identifier: GPL-3.0-or-later
#Requires -Version 5.1
param([switch]$Quiet)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$title = '007 First Light VR'
$chinese = [Globalization.CultureInfo]::CurrentUICulture.TwoLetterISOLanguageName -eq 'zh'
function LocalText([string]$Zh, [string]$En) {
    if ($chinese) { return $Zh }
    return $En
}

function Find-GameFolder([string]$Path) {
    $dir = [IO.DirectoryInfo]::new($Path)
    while ($dir) {
        if ([IO.File]::Exists((Join-Path $dir.FullName 'Retail/007FirstLight.exe')) -and
            [IO.File]::Exists((Join-Path $dir.FullName 'Runtime/packagedefinition.txt'))) {
            return $dir.FullName
        }
        $dir = $dir.Parent
    }
}

function Select-GameFolder {
    $picker = [Windows.Forms.FolderBrowserDialog]::new()
    try {
        $picker.ShowNewFolderButton = $false
        $picker.Description = LocalText '选择 007 First Light 游戏文件夹，里面应有 Retail 和 Runtime。' 'Select the 007 First Light folder containing Retail and Runtime.'
        while ($picker.ShowDialog() -eq 'OK') {
            $folder = Find-GameFolder $picker.SelectedPath
            if ($folder) { return $folder }
            $hint = LocalText '这里没有找到游戏。请选择同时包含 Retail 和 Runtime 的文件夹。' 'Game not found. Select the folder that contains both Retail and Runtime.'
            [void][Windows.Forms.MessageBox]::Show($hint, $title, 'OK', 'Warning')
        }
    } finally { $picker.Dispose() }
}

function Get-InstallHint([string]$Reason) {
    switch -Wildcard ($Reason) {
        'Missing ZKntSDK*' { return LocalText '请先把 ZKntSDK 压缩包里的 Retail 文件夹合并到游戏目录，再双击 Install.cmd。' 'First copy the Retail folder from the ZKntSDK ZIP into the game folder. Merge the folders and run Install.cmd again.' }
        'Close this running game*' { return LocalText '请退出游戏，再双击 Install.cmd。' 'Close the game and run Install.cmd again.' }
        'Unsupported 007*' { return LocalText '请确认游戏版本是 Windows x64 Retail 1.4.0.0。' 'Check that your game is Windows x64 Retail 1.4.0.0.' }
        default { return LocalText '安装失败。请检查下面的提示。' 'Installation failed. Check the details below.' }
    }
}

if ($MyInvocation.InvocationName -eq '.') { return }
if (!$Quiet) {
    Add-Type -AssemblyName System.Windows.Forms
    [Windows.Forms.Application]::EnableVisualStyles()
}
try {
    $bundle = Split-Path -Parent $PSScriptRoot
    if (![IO.File]::Exists((Join-Path $bundle 'plugins/FirstLightSceneStereo.dll'))) {
        throw (LocalText '请下载并完整解压 FirstLightVR 的 win64.zip 安装包。' 'Download and extract the complete FirstLightVR win64.zip release.')
    }
    $game = Find-GameFolder $bundle
    if (!$game) {
        if ($Quiet) { throw 'Game not found in the install folder or its parents.' }
        $game = Select-GameFolder
        if (!$game) { return }
    }
    $result = & (Join-Path $PSScriptRoot 'manage-camera.ps1') Install -GameDirectory $game -Runtime OpenXR -EyeResolution Headset -DesktopWindow Original
    if ($result -notcontains "Install verified for $game") { throw 'Installation could not be verified.' }
    if ($Quiet) { $result; return }
} catch {
    $reason = $_.Exception.Message
    $details = (Get-InstallHint $reason) + [Environment]::NewLine + [Environment]::NewLine + $reason
    if ($Quiet) { Write-Output $details; exit 1 }
    [void][Windows.Forms.MessageBox]::Show($details, $title, 'OK', 'Error')
    exit 2
}

$done = LocalText '安装成功！现在打开 VR 分辨率设置吗？建议先试 0.75 倍。' 'Installation complete. Open VR resolution settings now? Try 0.75× to start.'
if ([Windows.Forms.MessageBox]::Show($done, $title, 'YesNo', 'Information') -eq 'Yes') {
    & (Join-Path $game 'Retail/FirstLightVR/vr-resolution.ps1') -GameDirectory $game
}
