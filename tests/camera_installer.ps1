# SPDX-License-Identifier: GPL-3.0-or-later
param([string]$SourceDirectory,[string]$Plugin,[string]$Companion,[string]$OpenVR)
$ErrorActionPreference='Stop'
# The test exercises the production script with known fixture digests substituted
# for proprietary game data. No installed game or SDK host is accessed.
$token=[Guid]::NewGuid().ToString('N')
$root=Join-Path ([IO.Path]::GetTempPath()) ("FirstLightVR-install-test-"+$token)
$bundle=Join-Path $root 'bundle';$game=Join-Path $root 'game'
$encode=[Text.Encoding]::UTF8
function Hash-Data([byte[]]$Bytes) {
    $s=[Security.Cryptography.SHA256]::Create()
    try{[BitConverter]::ToString($s.ComputeHash($Bytes)).Replace('-','')}finally{$s.Dispose()}
}
function Get-FileHash([string]$Path) {return @{Hash=(Hash-Data ([IO.File]::ReadAllBytes($Path)))}}
# All fixture processes and files are synthetic. Keep the running-game check local.
function Get-Process {param([string]$Name,[string]$ErrorAction) return @()}
function Eq($Value,$Expected,$Message) {if ($Value -ne $Expected){throw $Message}}
function Get-GameSnapshot {
    $entries=Get-ChildItem -LiteralPath $game -Recurse -Force | Sort-Object FullName | ForEach-Object {
        if ($_.PSIsContainer) { $_.FullName } else { $_.FullName+' '+(Get-FileHash $_.FullName).Hash }
    }
    return $entries -join "`n"
}
try {
    foreach ($d in @('bundle/assets/scene-camera','bundle/plugins','bundle/bin','bundle/scripts','game/Retail/mods','game/Runtime')) {
        [void][IO.Directory]::CreateDirectory((Join-Path $root $d))
    }
    $script=Join-Path $bundle 'scripts/manage-camera.ps1'
    Copy-Item -LiteralPath (Join-Path $SourceDirectory 'Install.cmd') -Destination $bundle
    foreach($item in 'vr-resolution.ps1','VR-Settings.cmd','install.ps1'){
        Copy-Item -LiteralPath (Join-Path $SourceDirectory "scripts/$item") -Destination (Join-Path $bundle "scripts/$item")
    }
    $packagePath=Join-Path $game 'Runtime/chunk0patch1.rpkg'
    $manifestPath=Join-Path $game 'Runtime/packagedefinition.txt'
    $ini=Join-Path $game 'Retail/mods.ini'
    $eyeIni=Join-Path $game 'Retail/mods/FirstLightSceneStereo.ini'
    $installedPlugin=Join-Path $game 'Retail/mods/FirstLightSceneStereo.dll'
    $legacyDll=Join-Path $game 'Retail/mods/FirstLightCameraDiagnosis.dll'
    $installedCompanion=Join-Path $game 'Retail/FirstLightVR/FirstLightVR.exe'
    $newPlugin=Join-Path $bundle 'plugins/FirstLightSceneStereo.dll'
    $original=New-Object byte[] 224
    for ($i=0;$i -lt $original.Length;++$i) {$original[$i]=[byte]$i}
    $changed=[byte[]]$original.Clone()
    $diff=@{16=50;17=36;18=228;19=113;100=73;101=105;102=95;103=175;104=113;105=84;106=226;107=112}
    foreach($i in $diff.Keys){$changed[$i]=$changed[$i] -bxor $diff[$i]}
    $exe=$encode.GetBytes('Local executable placeholder')
    $oldDll=$encode.GetBytes('Private plugin fixture')
    $oldPack=$encode.GetBytes('Original QA rig fixture')
    $src=Get-Content -LiteralPath (Join-Path $SourceDirectory 'scripts/manage-camera.ps1') -Raw
    foreach($tokenPair in @(
        @('F1FEA9FF7BB4F5B8E374E688B24A66CAB4655E4ACDC3C86BCA4205E4B0C2106B',(Hash-Data $exe)),
        @('922AB79E8EEA276A8D36203A8324FC0F182524CE3EFC62420EBEED540CCC627B',(Hash-Data $original)),
        @('A9149E9169C43D9EB43B8FE5CD68909B4665CBA173086AF02F5E2A9515AEC709',(Hash-Data $changed)),
        @('9A37AC79C39B6F869089B67EBD825F48B500143CABCCB9112ED18B77F798B0B3',(Hash-Data $oldDll)),
        @('F1A1A2E6D1D0E39BF318F1BD0C5122260903A8F10D2D966D2B9BF613B221D708',(Hash-Data $oldPack))
    )) {$src=$src.Replace($tokenPair[0],$tokenPair[1])}
    [IO.File]::WriteAllText($script,$src)
    [IO.File]::WriteAllBytes((Join-Path $game 'Retail/007FirstLight.exe'),$exe)
    [IO.File]::WriteAllBytes($manifestPath,$original)
    [IO.File]::WriteAllText($ini,"[OtherMod]"+[Environment]::NewLine)
    Copy-Item -LiteralPath $Plugin -Destination $newPlugin
    [IO.File]::WriteAllText((Join-Path $bundle 'plugins/FirstLightSceneStereo.sha256'),(Get-FileHash $Plugin).Hash)
    Copy-Item -LiteralPath $Companion -Destination (Join-Path $bundle 'bin/FirstLightVR.exe')
    [IO.File]::WriteAllText((Join-Path $bundle 'bin/FirstLightVR.sha256'),(Get-FileHash $Companion).Hash)
    Copy-Item -LiteralPath $OpenVR -Destination (Join-Path $bundle 'bin/openvr_api.dll')
    Copy-Item -LiteralPath (Join-Path $SourceDirectory 'assets/scene-camera/chunk0patch1.rpkg') -Destination (Join-Path $bundle 'assets/scene-camera')
    $sdkFiles=@('dinput8.dll','ZKntSdk.dll','ResourceLib_KNT.dll')
    # Invoke the shipped launcher from a different directory, with no UI on CI.
    $isolatedOutput=(& (Join-Path $bundle 'Install.cmd') --quiet) -join ' '
    Eq $LASTEXITCODE 1 'Installer accepted a standalone folder without a game'
    Eq ($isolatedOutput -like '*Game not found*') $true "Unexpected discovery output: $isolatedOutput"
    $nested=Join-Path $game ('VR '+[char]0x6e38+[char]0x620f+' (x64) !')
    Copy-Item -LiteralPath $bundle -Destination $nested -Recurse
    $launcher=Join-Path $nested 'Install.cmd'
    $before=Get-GameSnapshot
    $launchError=(& $launcher --quiet) -join ' '
    Eq $LASTEXITCODE 1 'Launcher accepted a missing SDK'
    Eq ($launchError -like '*Missing ZKntSDK*') $true "Unexpected SDK error: $launchError"
    Eq (Get-GameSnapshot) $before 'Launcher changed game files before SDK installation'
    $missingMessage=''
    try {& $script Install $game} catch {$missingMessage=$_.Exception.Message}
    foreach($file in $sdkFiles) {
        Eq ($missingMessage.Contains($file)) $true "Missing SDK prerequisite was not reported: $file"
    }
    Eq (Get-GameSnapshot) $before 'An incomplete SDK installation changed the game directory'
    foreach($file in $sdkFiles) {[IO.File]::WriteAllText((Join-Path "$game/Retail" $file),'SDK fixture')}
    $freshResult=(& $launcher --quiet) -join ' '
    Eq $LASTEXITCODE 0 "Fresh launcher install failed: $freshResult"
    Eq (Test-Path -LiteralPath $installedPlugin) $true 'Double-click install left out the plugin'
    Eq (Test-Path -LiteralPath $installedCompanion) $true 'Double-click install left out the companion'
    $freshSettings=[IO.File]::ReadAllText($eyeIni)
    foreach($setting in 'openxr=true','headset_density=true','compact_desktop=false') {
        Eq (($freshSettings -split '\r?\n') -contains $setting) $true "Launcher missing $setting"
    }
    & $script Uninstall $game
    [IO.File]::Delete($eyeIni) # Start the separate CLI checks without saved preferences.
    & $script Install $game
    foreach($item in 'vr-resolution.ps1','VR-Settings.cmd'){
        Eq (Get-FileHash (Join-Path $game "Retail/FirstLightVR/$item")).Hash (Get-FileHash (Join-Path $bundle "scripts/$item")).Hash 'Settings tool mismatch'
    }
    $defaults="[rendering]`r`nopenxr=true`r`nheadset_density=true`r`n"
    Eq ([IO.File]::ReadAllText($eyeIni)) $defaults 'New install did not default to OpenXR and headset density'
    $legacyPreferences="[rendering]`nquality=2`n[other]`nopenxr=false"
    [IO.File]::WriteAllText($eyeIni,$legacyPreferences)
    & $script Install $game
    Eq ([IO.File]::ReadAllText($eyeIni)) ($legacyPreferences.Replace("quality=2","openxr=true`nquality=2")) 'Legacy upgrade did not seed only the missing runtime in the rendering section'
    [IO.File]::WriteAllText($eyeIni,$defaults)
    & $script Install $game -Runtime SteamVR -EyeResolution Balanced
    $steamBalanced=$defaults.Replace('=true','=false')
    Eq ([IO.File]::ReadAllText($eyeIni)) $steamBalanced 'Explicit selection of SteamVR and Balanced failed'
    & $script Install $game
    Eq ([IO.File]::ReadAllText($eyeIni)) $steamBalanced 'Implicit upgrade lost SteamVR or Balanced'
    & $script Install $game -Runtime OpenXR
    Eq ([IO.File]::ReadAllText($eyeIni)) ($steamBalanced.Replace('openxr=false','openxr=true')) 'Runtime switch lost the density preference'
    & $script Install $game -EyeResolution Headset
    Eq ([IO.File]::ReadAllText($eyeIni)) $defaults 'Headset resolution not applied'
    $compactNote=(& $script Install $game -DesktopWindow Compact) -join ' '
    Eq ($compactNote -like '*SteamVR companion*OpenXR*original desktop window*') $true 'Compact runtime scope was not reported'
    Eq ([IO.File]::ReadAllText($eyeIni)) ($defaults.Replace('openxr=true',"compact_desktop=true`r`nopenxr=true")) 'Compact mode changed the headset or runtime preference'
    $saved="[rendering]`r`nopenxr=false`r`ncompact_desktop=true`r`nheadset_density=false`r`nrender_scale=0.75`r`n"
    [IO.File]::WriteAllText($eyeIni,$saved)
    $launchResult=(& $launcher --quiet) -join ' '
    Eq $LASTEXITCODE 0 "Launcher failed: $launchResult"
    Eq ($launchResult -like '*Install verified for*') $true 'Launcher did not report success'
    $expectedSettings=$saved.Replace('compact_desktop=true','compact_desktop=false').Replace('openxr=false','openxr=true').Replace('headset_density=false','headset_density=true')
    Eq ([IO.File]::ReadAllText($eyeIni)) $expectedSettings 'Double-click options or saved scale changed'
    $withOther="[other]`nheadset_density=other`ncompact_desktop=other`nopenxr=other`n[rendering]`nquality=2`n  OpenXR = false   ; saved runtime`n  headset_density = true  ; saved choice`n  COMPACT_desktop = true   # window`n[next]`ncompact_desktop=unrelated`nkeep=1"
    [IO.File]::WriteAllText($eyeIni,$withOther,[Text.UTF8Encoding]::new($true))
    & $script Install $game -EyeResolution Balanced
    $balancedSettings=$withOther.Replace('headset_density = true','headset_density = false')
    Eq ([IO.File]::ReadAllText($eyeIni)) $balancedSettings 'Changing mode damaged other plugin settings'
    Eq ([IO.File]::ReadAllBytes($eyeIni)[0]) 239 'UTF-8 BOM was removed'
    & $script Install $game -DesktopWindow Original
    $originalWindow=$balancedSettings.Replace('COMPACT_desktop = true','COMPACT_desktop = false')
    Eq ([IO.File]::ReadAllText($eyeIni)) $originalWindow 'Desktop choice altered an unrelated key or comments'
    $withCR=$originalWindow.Replace("`n","`r")+[char]0x00e9
    [IO.File]::WriteAllText($eyeIni,$withCR,[Text.UTF8Encoding]::new($true))
    & $script Install $game -EyeResolution Headset -DesktopWindow Compact
    $combined=$withCR.Replace('headset_density = false','headset_density = true').Replace('COMPACT_desktop = false','COMPACT_desktop = true')
    $bomEncoding=[Text.UTF8Encoding]::new($true)
    $wantedBytes=[byte[]]($bomEncoding.GetPreamble()+$bomEncoding.GetBytes($combined))
    Eq (Get-FileHash $eyeIni).Hash (Hash-Data $wantedBytes) 'Combined update lost original bytes, BOM, CR or comments'
    $refused=$false
    try {& $script Status $game -DesktopWindow Compact} catch {$refused=$_.Exception.Message -like '*apply to Install*'}
    Eq $refused $true 'Status accepted a persistent desktop switch'
    $refused=$false
    try {& $script Uninstall $game -Runtime OpenXR} catch {$refused=$_.Exception.Message -like '*apply to Install*'}
    Eq $refused $true 'Uninstall accepted a persistent runtime switch'
    # Exercise a normal cold upgrade from a recorded earlier DLL.
    $newBytes=([IO.File]::ReadAllBytes($Plugin))+[byte]42
    [IO.File]::WriteAllBytes($newPlugin,$newBytes)
    [IO.File]::WriteAllText((Join-Path $bundle 'plugins/FirstLightSceneStereo.sha256'),(Hash-Data $newBytes))
    $oldInstalled=(Get-FileHash $installedPlugin).Hash
    $held=[IO.File]::Open($eyeIni,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
    $failed=$false
    try {& $script Install $game -EyeResolution Balanced -DesktopWindow Original} catch {$failed=$true} finally {$held.Dispose()}
    Eq $failed $true 'An exclusively read-shared preference file should block replacement'
    Eq (Get-FileHash $installedPlugin).Hash $oldInstalled 'Failed preference write did not roll back the upgraded plugin'
    Eq (Get-FileHash $eyeIni).Hash (Hash-Data $wantedBytes) 'Failure overwrote previously saved settings'
    & $script Install $game
    Eq (Get-FileHash $eyeIni).Hash (Hash-Data $wantedBytes) 'Upgrade reset an omitted preference'
    Eq (Get-FileHash $installedCompanion).Hash (Get-FileHash $Companion).Hash 'Companion payload mismatch'
    Eq (Get-FileHash $installedPlugin).Hash (Hash-Data $newBytes) 'Upgrade DLL payload mismatch'
    Eq (Get-FileHash $manifestPath).Hash (Hash-Data $changed) 'Mount change absent'
    [IO.File]::AppendAllText($ini,"[AddedByUser]"+[Environment]::NewLine)
    # Removing the SDK first must not interfere with inspecting or removing this mod.
    foreach($file in $sdkFiles) {[IO.File]::Delete((Join-Path "$game/Retail" $file))}
    & $script Status $game | Out-Null
    & $script Uninstall $game
    & $script Uninstall $game
    Eq (Test-Path -LiteralPath $installedCompanion) $false 'Companion left installed'
    Eq (Test-Path -LiteralPath $installedPlugin) $false 'DLL left installed'
    Eq (Get-FileHash $eyeIni).Hash (Hash-Data $wantedBytes) 'Removal erased the persistent player choices'
    Eq (Get-FileHash $manifestPath).Hash (Hash-Data $original) 'Original manifest changed'
    Eq ([IO.File]::ReadAllText($ini)) ("[OtherMod]"+[Environment]::NewLine+"[AddedByUser]"+[Environment]::NewLine) 'Other mod settings lost'
    foreach($file in $sdkFiles) {[IO.File]::WriteAllText((Join-Path "$game/Retail" $file),'SDK fixture')}
    [IO.File]::WriteAllText($packagePath,'foreign package')
    $refused=$false
    try {& $script Install $game}catch{if($_.Exception.Message -like '*slot is occupied*'){$refused=$true}else{throw}}
    Eq $refused $true 'Foreign patch was accepted'
    Eq ([IO.File]::ReadAllText($packagePath)) 'foreign package' 'Foreign patch modified'
    [IO.File]::WriteAllBytes($packagePath,$oldPack)
    [IO.File]::WriteAllBytes($legacyDll,$oldDll)
    [IO.File]::WriteAllBytes($manifestPath,$changed)
    $legacyConfig="[ThirdParty]"+[Environment]::NewLine+"[FirstLightCameraDiagnosis]"+[Environment]::NewLine
    [IO.File]::WriteAllText($ini,$legacyConfig)
    $previousPlayerChoices="[rendering]`nheadset_density=false`nopenxr=false ; keep this explicit choice`n"
    [IO.File]::WriteAllText($eyeIni,$previousPlayerChoices)
    & $script Install $game -MigrateQA
    Eq ([IO.File]::ReadAllText($eyeIni)) $previousPlayerChoices 'Fresh installation reset an existing explicit player choice'
    Eq (Test-Path $legacyDll) $false 'Old diagnostic still active'
    & $script Uninstall $game
    Eq (Get-FileHash $packagePath).Hash (Hash-Data $oldPack) 'Legacy package lost'
    Eq (Get-FileHash $legacyDll).Hash (Hash-Data $oldDll) 'Legacy module lost'
    Eq (Get-FileHash $manifestPath).Hash (Hash-Data $changed) 'Legacy manifest changed'
    Eq ([IO.File]::ReadAllText($ini)) $legacyConfig 'Legacy settings changed'
} finally {
    $full=[IO.Path]::GetFullPath($root)
    $expected=[IO.Path]::Combine([IO.Path]::GetFullPath([IO.Path]::GetTempPath()),"FirstLightVR-install-test-$token")
    if($full -eq $expected -and [IO.Directory]::Exists($full)){[IO.Directory]::Delete($full,$true)}
}
