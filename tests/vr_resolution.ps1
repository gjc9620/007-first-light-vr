# SPDX-License-Identifier: GPL-3.0-or-later
# Run without displaying UI or touching any installed game.
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot '../scripts/vr-resolution.ps1')
function Assert-VRTest($Result,$Message) {
    if (!$Result) { throw $Message }
}
$fixture=Join-Path ([IO.Path]::GetTempPath()) ('FirstLightVR-Resolution-'+[guid]::NewGuid().ToString('N'))
$retail=Join-Path $fixture 'Retail'
$mods=Join-Path $retail 'mods'
$path=Join-Path $mods 'FirstLightSceneStereo.ini'
$utf=[Text.UTF8Encoding]::new($true)
$empty=[byte[]]@()
try {
    [void][IO.Directory]::CreateDirectory($mods)
    [IO.File]::WriteAllBytes((Join-Path $retail '007FirstLight.exe'),$empty)
    [IO.File]::WriteAllBytes((Join-Path $mods 'FirstLightSceneStereo.dll'),$empty)
    Assert-VRTest ((Find-VRInstall (Join-Path $fixture 'VR/scripts')) -eq $retail) 'Extracted path lookup'
    Assert-VRTest ((Find-VRInstall (Join-Path $retail 'FirstLightVR')) -eq $retail) 'Installed path lookup'
    Assert-VRTest ((Find-VRInstall $retail) -eq $retail) 'Retail lookup'
    $log=Join-Path $retail 'ZKntSDK.log'
    [IO.File]::WriteAllText($log,"live ready OpenXR Pimax OpenXR recommended=6256x5024/6256x5024`nlive ready OpenXR Dream Air SIM recommended=1000x1000")
    Assert-VRTest (((Get-VRRecommendation $retail) -join ',') -eq '6256,5024') 'Physical headset lookup'
    Assert-VRTest ((Get-VRPreview 2560 2560 .75 $false) -like '1920 × 1920*') 'Per-eye multiplier'
    Assert-VRTest ((Get-VRPreview 640 640 .25 $false) -like '320 × 320*') 'Minimum'
    Assert-VRTest ((Get-VRPreview 16384 16384 1 $false) -like '6325 × 6325*') 'Pixel cap'
    Assert-VRTest ((Get-VRPreview 9600 3100 1 $true) -like '9600 × 3100*') 'Native defaults'
    function Test-VRGameActive { return $true }
    $blocked=$false
    try { Set-VRValues $retail 0 0 1 } catch { $blocked=$_.Exception.Message -like '*Close 007*' }
    Assert-VRTest ($blocked -and ![IO.File]::Exists($path)) 'Running-game guard'
    function Test-VRGameActive { return $false }
    foreach ($case in @(@(640,0,1),@(0,660,1),@(639,640,1),@(640,16385,1),@(0,0,.24),@(0,0,1.51))) {
        $blocked=$false
        try { Set-VRValues $retail $case[0] $case[1] $case[2] } catch { $blocked=$true }
        Assert-VRTest ($blocked -and ![IO.File]::Exists($path)) 'Invalid dimension or scale'
    }
    # Install.cmd opens settings immediately, before any custom dimensions exist.
    [IO.File]::WriteAllText($path,"[rendering]`r`nheadset_density=true`r`nopenxr=true`r`ncompact_desktop=false")
    $fresh=Get-VRValues $path
    Assert-VRTest ($fresh.Width -eq 0 -and $fresh.Height -eq 0 -and $fresh.Scale -eq 1) 'First run from installer'
    [IO.File]::Delete($path)
    Set-VRValues $retail 0 0 1
    $config=Get-VRValues $path
    Assert-VRTest ($config.Scale -eq 1 -and $config.Width -eq 0 -and $config.Height -eq 0) 'Create file'
    $base="[other]`nrender_scale=1.4`n[Rendering] ; 中文`nrender_width=888  # ok`nrender_height = 1000`nrender_scale=0.45`nheadset_density=false`nopenxr=true`n[extra]`nflag=1"
    [IO.File]::WriteAllText($path,$base,$utf)
    Set-VRValues $retail 3200 2700 .75
    $config=Get-VRValues $path
    Assert-VRTest ($config.Scale -eq .75 -and $config.Width -eq 3200 -and $config.Height -eq 2700) 'INI readback'
    $expected=$base.Replace('888','3200').Replace('1000','2700').Replace('0.45','0.75').Replace('false','true')
    Assert-VRTest ([IO.File]::ReadAllText($path) -ceq $expected) 'Preserve comments, whitespace, other sections and existing keys'
    Assert-VRTest ([IO.File]::ReadAllBytes($path)[0] -eq 239) 'BOM preservation'
    foreach ($inputText in @('','[rendering]',"[other]`r`nx=1","[rendering]`rrender_width=1024`r[foo]","[rendering]`nrender_height=4000`nrender_height=7000")) {
        [IO.File]::WriteAllText($path,$inputText,[Text.Encoding]::ASCII)
        Set-VRValues $retail 3840 3552 1.25
        $first=Get-VRFile $path
        $read=Get-VRValues $path
        Assert-VRTest ($read.Width -eq 3840 -and $read.Height -eq 3552 -and $read.Scale -eq 1.25) 'Missing key insertion'
        Set-VRValues $retail 3840 3552 1.25
        Assert-VRTest ((Get-VRFile $path) -ceq $first) 'Idempotent edit'
    }
    Write-Output 'PASS VR resolution picker, saved scale, bounds, BOM, comments, running game and idempotence.'
} finally {
    if ([IO.Directory]::Exists($fixture) -and ([IO.Path]::GetDirectoryName($fixture) -eq [IO.Path]::GetTempPath().TrimEnd('\')) -and
        [IO.Path]::GetFileName($fixture) -match '^FirstLightVR-Resolution-[0-9a-f]{32}$') {
        Remove-Item -LiteralPath $fixture -Recurse -Force
    }
}
