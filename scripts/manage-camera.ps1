# SPDX-License-Identifier: GPL-3.0-or-later
[CmdletBinding()]
param(
    [Parameter(Mandatory,Position=0)][ValidateSet('Install','Uninstall','Status')][string]$Action,
    [Parameter(Mandatory,Position=1)][string]$GameDirectory,
    [ValidateSet('Balanced','Headset')][string]$EyeResolution,
    [switch]$MigrateQA,
    [ValidateSet('Compact','Original')][string]$DesktopWindow,
    [ValidateSet('OpenXR','SteamVR')][string]$Runtime
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
if (($EyeResolution -or $DesktopWindow -or $Runtime) -and $Action -ne 'Install') {throw '-Runtime, -EyeResolution and -DesktopWindow apply to Install.'}
$root=(Resolve-Path -LiteralPath $GameDirectory).ProviderPath
if ([IO.Path]::GetFileName($root) -in @('Retail','Runtime')) { $root=[IO.Directory]::GetParent($root).FullName }
$bundle=[IO.Directory]::GetParent($PSScriptRoot).FullName
$retail=Join-Path $root 'Retail'
$runtimeDirectory=Join-Path $root 'Runtime'
$gameExe=Join-Path $retail '007FirstLight.exe'
$db=Join-Path $root '.FirstLightVR'
$statePath=Join-Path $db 'files.json'
$stock='922AB79E8EEA276A8D36203A8324FC0F182524CE3EFC62420EBEED540CCC627B'
$patched='A9149E9169C43D9EB43B8FE5CD68909B4665CBA173086AF02F5E2A9515AEC709'
$legacyPacks=@('F1A1A2E6D1D0E39BF318F1BD0C5122260903A8F10D2D966D2B9BF613B221D708','8335AF5E5F70978506E71CA7AEDE9DDD1079032ABCD4EC50F69C5B23BA263C0C')
$legacyDlls=@('A4576BE2544197E8104E0FA77A8E318CE55503336457B6EB50BB7B4EA6A083E4','1EF79D7C95A36851CAE4DC11BF962E0D52B8AC07985A259A9F10722DD4BDFDC7',
'8BD0E73B108251FDC7219A97DB7EFC3F3BFF7B188ABCEABAE836367E20DDD83B','D32F6651CE163E3B66EC673B81CC6113B3BD8AD63B37EB7EAC3A53E58DAF7366',
'2A6D2C646E9DB130845887E83AAC88EB919D824CE329B112E0D50D9E01A9C3AC','64EEF485493925D8A7E2045746647FF5F0148DD59A425E927D7646A6DAD370D1',
'40B9DA0E0B2785B29D44585685371C8C651E21AE641959452DB4D197D2C7DB4F','F804A0BC870A1B3E33011CA148AF332068D1E01B0922DE17ED82E2653626B069',
'494BBC065CE7E29091D3D565597E9C2F350E5177B0BF111E2A1DD84F95DE8B56','63FE32EC67655A44FBFEE476CD1EAF65361CD704ABE1AED97AF047C96B015EB4','9A37AC79C39B6F869089B67EBD825F48B500143CABCCB9112ED18B77F798B0B3','7831D250C5FE5E084A00B0DCB2F2FF549074FCC808E90E3DCBDA9D671DBBCD85',
'BC13060132A26FBD3975D16D2EECF10AB62D5C603D27D9454B9B7BA066CEAF31','3F4A52CD9D5AC4731E6F8B9E7452921124368FD8B3114CE4BAE004525E805A95',
'C07F5C51C37A9178D95E19D69441FAC1003EB32DE40A2ED6FE68D87B3B50A608','6901B0A84DCB985EE9702838B4338C3F3344E582965086ABDF2ADB3AE58321F6','2B9B089A5FCF8F4E3BB412A4E3B46EF22942C736CC1765C1388BD73DA711F204')
function Hash-Bytes([byte[]]$Bytes) {
    $sha=[Security.Cryptography.SHA256]::Create()
    try { [BitConverter]::ToString($sha.ComputeHash($Bytes)).Replace('-','') } finally { $sha.Dispose() }
}
function Hash-File([string]$Path) {
    if ([IO.File]::Exists($Path)) {
        $sha=[Security.Cryptography.SHA256]::Create()
        $file=[IO.File]::OpenRead($Path)
        try {return [BitConverter]::ToString($sha.ComputeHash($file)).Replace('-','')}finally{$file.Dispose();$sha.Dispose()}
    }
    return '-'
}
function Check-Hash([string]$Path,[string]$Expected) {
    if ((Hash-File $Path) -ne $Expected) { throw "File changed or checksum does not match: $Path" }
}
function Put-Bytes([string]$Path,[byte[]]$Bytes,[string]$Prior) {
    Check-Hash $Path $Prior
    $digest=Hash-Bytes $Bytes
    if ($Prior -eq $digest) {return}
    $tmp=Join-Path ([IO.Path]::GetDirectoryName($Path)) ('.FirstLightVR-'+[Guid]::NewGuid().ToString('N')+'.tmp')
    $rollback=$tmp+'.bak'
    try {
        [IO.File]::WriteAllBytes($tmp,$Bytes)
        Check-Hash $tmp $digest
        Check-Hash $Path $Prior
        if ($Prior -eq '-') {[IO.File]::Move($tmp,$Path)}
        else {
            [IO.File]::Replace($tmp,$Path,$rollback)
            if ((Hash-File $rollback) -ne $Prior) {
                [IO.File]::Replace($rollback,$Path,$tmp)
                throw "Concurrent edit preserved at $Path"
            }
        }
        Check-Hash $Path $digest
    } finally {
        if ([IO.File]::Exists($tmp)) {[IO.File]::Delete($tmp)}
        if ([IO.File]::Exists($rollback)) {[IO.File]::Delete($rollback)}
    }
}
function Put-State($State) {
    $text=ConvertTo-Json $State -Depth 4
    Put-Bytes $statePath ([Text.Encoding]::UTF8.GetBytes($text)) (Hash-File $statePath)
}
function Get-PatchedManifest([byte[]]$Original) {
    if ((Hash-Bytes $Original) -ne $stock) {throw 'This Retail manifest is not supported.'}
    # These twelve byte deltas implement the original manifest format's single
    # super-partition patchlevel change and its integrity field.
    $delta=@{16=50;17=36;18=228;19=113;100=73;101=105;102=95;103=175;104=113;105=84;106=226;107=112}
    $result=[byte[]]$Original.Clone()
    foreach ($n in $delta.Keys) {$result[$n]=$result[$n] -bxor $delta[$n]}
    if ((Hash-Bytes $result) -ne $patched) {throw 'Manifest reconstruction failed.'}
    return ,$result
}
function Remove-Section([string]$Text,[string]$Name) {
    $pattern='(?im)^[\t ]*\['+[Regex]::Escape($Name)+'\][\t ]*(?:\r\n|\n|\r|$)'
    return [regex]::Replace($Text,$pattern,'')
}
function Has-Section([string]$Text,[string]$Name) {
    return $Text -match ('(?im)^[\t ]*\['+[Regex]::Escape($Name)+'\][\t ]*\r?$')
}
function Add-Section([string]$Text,[string]$Name) {
    if (Has-Section $Text $Name) {return $Text}
    $nl=if($Text.Contains("`r`n")){"`r`n"}elseif($Text.Contains("`n")){"`n"}else{"`r`n"}
    if ($Text.Length -and !$Text.EndsWith("`n") -and !$Text.EndsWith("`r")) {$Text+=$nl}
    return $Text+'['+$Name+']'+$nl
}
function Set-RenderingPreference([byte[]]$Original,[string]$Name,[bool]$Enabled,[switch]$IfMissing) {
    # A one-byte mapping preserves existing UTF-8 bytes, comments and newline style.
    $encoding=[Text.Encoding]::GetEncoding(28591)
    $text=$encoding.GetString($Original)
    if ($text.Contains([string][char]0)) {throw 'The SDK plugin INI must be an 8-bit text file.'}
    $bom=$encoding.GetString([byte[]](239,187,191))
    $prefix=''
    if ($text.StartsWith($bom,[StringComparison]::Ordinal)) {$prefix=$bom;$text=$text.Substring(3)}
    $newline=[regex]::Match($text,'\r\n|\r|\n')
    $nl=if($newline.Success){$newline.Value}else{"`r`n"}
    $value=if($Enabled){'true'}else{'false'}
    $setting="$Name=$value"
    $start='(?<![^\r\n])'
    $section=[regex]('(?is)'+$start+'(?<header>[ \t]*\[rendering\][ \t]*(?:\r\n|\n|\r|\z))(?<body>.*?)(?='+$start+'[ \t]*\[|\z)')
    if ($section.IsMatch($text)) {
        $entry=[regex]('(?i)'+$start+'([ \t]*'+[regex]::Escape($Name)+'[ \t]*=[ \t]*)[^;#\r\n]*?([ \t]*(?:[;#][^\r\n]*)?)(?=[\r\n]|\z)')
        if($IfMissing) {
            foreach($match in $section.Matches($text)) {
                if ($entry.IsMatch($match.Groups['body'].Value)) {return ,$Original}
            }
        }
        $text=$section.Replace($text,{
            param($match)
            $header=$match.Groups['header'].Value
            $body=$match.Groups['body'].Value
            if($entry.IsMatch($body)) {return $header+$entry.Replace($body,('${1}'+$value+'${2}'))}
            if (!$header.EndsWith("`n") -and !$header.EndsWith("`r")) {$header+=$nl}
            return $header+$setting+$nl+$body
        })
    } else {
        if ($text.Length -and !$text.EndsWith("`n") -and !$text.EndsWith("`r")) {$text+=$nl}
        $text+='[rendering]'+$nl+$setting+$nl
    }
    return ,$encoding.GetBytes($prefix+$text)
}
$paths=[ordered]@{
    companion=(Join-Path $retail 'FirstLightVR/FirstLightVR.exe')
    settingsCmd=(Join-Path $retail 'FirstLightVR/VR-Settings.cmd')
    settingsScript=(Join-Path $retail 'FirstLightVR/vr-resolution.ps1')
    companionRuntime=(Join-Path $retail 'FirstLightVR/openvr_api.dll')
    archive=(Join-Path $runtimeDirectory 'chunk0patch1.rpkg')
    plugin=(Join-Path $retail 'mods/FirstLightSceneStereo.dll')
    steamvr=(Join-Path $retail 'openvr_api.dll')
    diagnostic=(Join-Path $retail 'mods/FirstLightCameraDiagnosis.dll')
    config=(Join-Path $retail 'mods.ini')
    manifest=(Join-Path $runtimeDirectory 'packagedefinition.txt')
}
$expected=@{
    archive='9550F29B3B54E42D4E8B7877035962275C0DFE02469FD2898FA31C8E0176DAA7'
    steamvr='54AD7FE4CDB4D88FA818DBF8EB3D1F8CA2AE3B34D2FF115F87191D7D88E0A009'
}
$payload=@{
    companion=(Join-Path $bundle 'bin/FirstLightVR.exe')
    settingsCmd=(Join-Path $bundle 'scripts/VR-Settings.cmd')
    settingsScript=(Join-Path $bundle 'scripts/vr-resolution.ps1')
    companionRuntime=(Join-Path $bundle 'bin/openvr_api.dll')
    archive=(Join-Path $bundle 'assets/scene-camera/chunk0patch1.rpkg')
    plugin=(Join-Path $bundle 'plugins/FirstLightSceneStereo.dll')
    steamvr=(Join-Path $bundle 'bin/openvr_api.dll')
}
if (!(Test-Path -LiteralPath $gameExe -PathType Leaf) -or !(Test-Path -LiteralPath $paths.manifest -PathType Leaf)) {throw "Select the installed 007 First Light game directory: $root"}
if ($Action -eq 'Status') {
    foreach($id in $paths.Keys) {"$id $(Hash-File $paths[$id])"}
    "installation record present: $([IO.File]::Exists($statePath))"
    return
}
if ((Hash-File $gameExe) -ne 'F1FEA9FF7BB4F5B8E374E688B24A66CAB4655E4ACDC3C86BCA4205E4B0C2106B') {throw 'Unsupported 007 First Light executable. This build targets Retail 1.4.0.0.'}
foreach($game in @(Get-Process -Name '007FirstLight' -ErrorAction SilentlyContinue)) {
    if ($game.Path -eq $gameExe) {throw 'Close this running game before changing its camera package.'}
}
if ($Action -eq 'Uninstall' -and ![IO.File]::Exists($statePath)) {"No installation record in $root";return}
if ($Action -eq 'Install') {
    $missingSdkFiles=@('dinput8.dll','ZKntSdk.dll','ResourceLib_KNT.dll' | Where-Object {
        -not (Test-Path -LiteralPath (Join-Path $retail $_) -PathType Leaf)
    })
    if ($missingSdkFiles.Count) {
        throw "Missing ZKntSDK files in Retail: $($missingSdkFiles -join ', '). Extract the full matching SDK release before installing First Light VR."
    }
    $pluginDigest=(Get-Content -LiteralPath (Join-Path $bundle 'plugins/FirstLightSceneStereo.sha256') -Raw).Trim()
    if ($pluginDigest -notmatch '^[a-fA-F0-9]{64}$') {throw 'Invalid release plugin digest.'}
    $expected.companion=(Get-Content -LiteralPath (Join-Path $bundle 'bin/FirstLightVR.sha256') -Raw).Trim()
    $expected.companionRuntime=$expected.steamvr
    $expected.plugin=$pluginDigest
    foreach($id in $payload.Keys) {
        if($id -in @('settingsScript','settingsCmd')){
            if(![IO.File]::Exists($payload[$id])){throw "Missing settings tool $id"}
        }else{Check-Hash $payload[$id] $expected[$id]}
    }
}
[void][IO.Directory]::CreateDirectory($db)
$lock=New-Object IO.FileStream((Join-Path $db 'setup.lock'),[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None,4096,[IO.FileOptions]::DeleteOnClose)
try {
    $record=@{}
    $latin=[Text.Encoding]::GetEncoding(28591)
    $existing=[IO.File]::Exists($statePath)
    # Seed defaults without changing existing player choices, even if the
    # persistent INI predates this installation record.
    $editPreferences=$Action -eq 'Install'
    if ($editPreferences) {
        $preferencePath=Join-Path $retail 'mods/FirstLightSceneStereo.ini'
        $preferenceHash=Hash-File $preferencePath
        $preferenceOriginal=if($preferenceHash -ne '-'){,[IO.File]::ReadAllBytes($preferencePath)}else{,[byte[]]@()}
        if($preferenceHash -ne '-' -and (Hash-Bytes $preferenceOriginal) -ne $preferenceHash) {throw 'The plugin INI changed while preparing the installation.'}
        $preferenceBytes=$preferenceOriginal
        if ($EyeResolution) {
            $preferenceBytes=Set-RenderingPreference $preferenceBytes 'headset_density' ($EyeResolution -eq 'Headset')
        } elseif (!$existing) {
            $preferenceBytes=Set-RenderingPreference $preferenceBytes 'headset_density' $true -IfMissing
        }
        if ($Runtime) {
            $preferenceBytes=Set-RenderingPreference $preferenceBytes 'openxr' ($Runtime -eq 'OpenXR')
        } else {
            $preferenceBytes=Set-RenderingPreference $preferenceBytes 'openxr' $true -IfMissing
        }
        if ($DesktopWindow) {
            $preferenceBytes=Set-RenderingPreference $preferenceBytes 'compact_desktop' ($DesktopWindow -eq 'Compact')
        }
    }
    if ($existing) {
        $saved=Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json
        foreach ($id in $paths.Keys) {
            if ($id -in @('settingsCmd','settingsScript') -and !$saved.PSObject.Properties[$id]) {
                # Old releases had no settings utility. Never claim a file
                # already present at the new path on upgrade or uninstall.
                if ((Hash-File $paths[$id]) -ne '-') {throw "Untracked file at $($paths[$id])"}
                $record[$id]=@{original='-';installed='-';previous='-'}
                continue
            }
            $v=$saved.$id
            if($v.original -notmatch '^(-|[A-Fa-f0-9]{64})$' -or $v.installed -notmatch '^(-|[A-Fa-f0-9]{64})$') {throw "Invalid installation record for $id"}
            $transition=if($v.PSObject.Properties['previous']){$v.previous}else{$v.installed}
            if($transition -notmatch '^(-|[A-Fa-f0-9]{64})$'){throw "Invalid prior release hash for $id"}
            $record[$id]=@{original=$v.original;installed=$v.installed;previous=$transition}
            if($v.original -ne '-') {Check-Hash (Join-Path $db "$id.original") $v.original}
        }
    }
    $desired=@{}
    $current=@{}
    foreach ($id in $paths.Keys) {$current[$id]=Hash-File $paths[$id]}
    if (!$existing) {
        if($current.companion -ne '-' -or $current.companionRuntime -ne '-') {throw 'The Retail/FirstLightVR directory contains pre-existing target files.'}
        if($current.plugin -ne '-') {throw 'An untracked FirstLightSceneStereo.dll already exists.'}
        if($current.archive -ne '-' -and (!$MigrateQA -or $current.archive -notin $legacyPacks)) {throw 'The chunk0patch1.rpkg slot is occupied. Existing package preserved.'}
        if($current.manifest -ne $stock -and !($MigrateQA -and $current.manifest -eq $patched -and $current.archive -in $legacyPacks)) {throw 'Existing manifest does not match stock or the selected QA migration.'}
        if($current.diagnostic -ne '-' -and (!$MigrateQA -or $current.diagnostic -notin $legacyDlls)) {throw 'An existing diagnostic camera plugin requires an explicit known QA migration.'}
        $modsDir=[IO.Path]::GetDirectoryName($paths.plugin)
        [void][IO.Directory]::CreateDirectory($modsDir)
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($paths.companion))
        foreach ($id in $paths.Keys) {
            $record[$id]=@{original=$current[$id];installed=$current[$id];previous=$current[$id]}
            if($current[$id] -ne '-') {
                $backupFile=Join-Path $db "$id.original"
                $backupHash=Hash-File $backupFile
                if($backupHash -notin @('-',$current[$id])) {throw "Conflicting backup at $backupFile"}
                Put-Bytes $backupFile ([IO.File]::ReadAllBytes($paths[$id])) $backupHash
            }
        }
    }
    $oldRecord=@{}
    foreach ($id in $paths.Keys) { $oldRecord[$id]=$record[$id].installed }
    foreach ($id in $paths.Keys) {
        $original=$record[$id].original
        $previous=$record[$id].installed
        if ($id -ne 'config' -and $current[$id] -notin @($previous,$original,$record[$id].previous)) {throw "Unknown change at $($paths[$id]). Original retained."}
        $backup=Join-Path $db "$id.original"
        if ($Action -eq 'Uninstall') {
            $desired[$id]=if($original -ne '-') {,[IO.File]::ReadAllBytes($backup)} else {$null}
        } elseif ($id -in @('plugin','archive','companion','companionRuntime','settingsCmd','settingsScript')) { $desired[$id]=[IO.File]::ReadAllBytes($payload[$id]) }
        elseif ($id -eq 'steamvr') {
            # Retail includes Valve's own working loader. Preserve it in place.
            $desired[$id]=if($original -ne '-') {,[IO.File]::ReadAllBytes($backup)}else{,[IO.File]::ReadAllBytes($payload[$id])}
        } elseif ($id -eq 'manifest') {
            $base=[IO.File]::ReadAllBytes($backup)
            $desired[$id]=if($original -eq $stock){,(Get-PatchedManifest $base)}else{,$base}
        } elseif ($id -eq 'diagnostic') {$desired[$id]=$null}
        if ($id -eq 'config') {
            $originalText=if($original -ne '-') {$latin.GetString([IO.File]::ReadAllBytes($backup))}else{''}
            $currentText=if($current[$id] -ne '-') {$latin.GetString([IO.File]::ReadAllBytes($paths[$id]))}else{''}
            if ($Action -eq 'Install') {
                $currentText=Remove-Section $currentText 'FirstLightNativeStereo'
                if($record.diagnostic.original -ne '-') {$currentText=Remove-Section $currentText 'FirstLightCameraDiagnosis'}
                $desired.config=$latin.GetBytes((Add-Section $currentText 'FirstLightSceneStereo'))
            } elseif ($current[$id] -ne $previous -and $current[$id] -ne $original) {
                if (!(Has-Section $originalText 'FirstLightSceneStereo')) {$currentText=Remove-Section $currentText 'FirstLightSceneStereo'}
                if(Has-Section $originalText 'FirstLightNativeStereo') {$currentText=Add-Section $currentText 'FirstLightNativeStereo'}
                if($record.diagnostic.original -ne '-' -and (Has-Section $originalText 'FirstLightCameraDiagnosis')) {$currentText=Add-Section $currentText 'FirstLightCameraDiagnosis'}
                $desired.config=$latin.GetBytes($currentText)
            }
        }
    }
    if($Action -eq 'Install') {
        foreach ($id in $paths.Keys) {
            $record[$id].previous=$current[$id]
            $record[$id].installed=if($null -eq $desired[$id]){'-'}else{Hash-Bytes $desired[$id]}
        }
        # A saved plan makes interrupted cold installs retryable.
        Put-State $record
    }
    # Enable the archive only after all payloads are in place. Unmount first during removal.
    $apply=if($Action -eq 'Install') {@('archive','plugin','companion','companionRuntime','settingsScript','settingsCmd','steamvr','diagnostic','config','manifest')} else {@('manifest','config','diagnostic','plugin','archive','steamvr','companion','companionRuntime','settingsCmd','settingsScript')}
    $applied=New-Object 'System.Collections.Generic.List[string]'
    $rollback=@{}
    try {
        foreach ($id in $apply) {
            $path=$paths[$id];$prior=$current[$id]
            Check-Hash $path $prior
            $wanted=if($null -eq $desired[$id]){'-'}else{Hash-Bytes $desired[$id]}
            if($wanted -eq $prior){continue}
            $rollback[$id]=if($prior -eq '-'){$null}else{,[IO.File]::ReadAllBytes($path)}
            if ($wanted -eq '-') { [IO.File]::Delete($path) }
            else {Put-Bytes $path $desired[$id] $prior}
            $applied.Add($id)
            Check-Hash $path $wanted
        }
        if ($editPreferences) {Put-Bytes $preferencePath $preferenceBytes $preferenceHash}
    } catch {
        for($i=$applied.Count-1;$i -ge 0;--$i) {
            $id=$applied[$i];$written=if($null -eq $desired[$id]){'-'}else{Hash-Bytes $desired[$id]}
            Check-Hash $paths[$id] $written
            if($null -eq $rollback[$id]){[IO.File]::Delete($paths[$id])}else{Put-Bytes $paths[$id] $rollback[$id] $written}
        }
        if($Action -eq 'Install' -and $existing){foreach($id in $paths.Keys){$record[$id].installed=$oldRecord[$id]};Put-State $record}
        throw
    }
    if($Action -eq 'Uninstall') {
        $companionDir=[IO.Path]::GetDirectoryName($paths.companion)
        if([IO.Directory]::Exists($companionDir) -and [IO.Directory]::GetFileSystemEntries($companionDir).Count -eq 0){[IO.Directory]::Delete($companionDir)}
        [IO.File]::Delete($statePath)
        foreach ($id in $paths.Keys) {
            $backup=Join-Path $db "$id.original"
            if([IO.File]::Exists($backup)){Check-Hash $backup $record[$id].original;[IO.File]::Delete($backup)}
        }
    }
    "$Action verified for $root"
    if ($DesktopWindow -eq 'Compact') {'Compact is saved for the SteamVR companion. OpenXR uses the original desktop window.'}
} finally {
    $lock.Dispose()
    if ([IO.Directory]::Exists($db) -and [IO.Directory]::GetFileSystemEntries($db).Count -eq 0) {[IO.Directory]::Delete($db)}
}
