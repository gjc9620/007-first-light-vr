# SPDX-License-Identifier: GPL-3.0-or-later
<#
.SYNOPSIS
Measure new stereo submissions from a running First Light VR game.
.DESCRIPTION
Run in a stable gameplay scene. The game writes a heartbeat about every two
seconds. The result counts new eye pairs accepted by SteamVR or OpenXR.
OpenXR repeats, theatre frames and empty frames are reported separately. The two-eye
grid check is a conservative count of changed content. Physical headset
refresh and motion-to-photon latency require separate measurements.
.EXAMPLE
.\scripts\measure-stereo.ps1 -GameDirectory 'D:\Games\007 First Light'
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$GameDirectory,
    [ValidateRange(3,31)][int]$Samples=7,
    [ValidateRange(1,3600)][int]$TimeoutSeconds=90
)
$ErrorActionPreference='Stop'
$gameRoot=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($GameDirectory)
$retail=Join-Path $gameRoot 'Retail'
if(-not [IO.Directory]::Exists($retail)){throw "Expected a game directory containing Retail: $GameDirectory"}
$path=[IO.Path]::GetFullPath((Join-Path $retail 'ZKntSDK.log'))
# NTFS can preserve creation time when a filename is replaced. Ask the live
# read handle for the volume and file ID before continuing at an old offset.
if(-not ('FirstLightVR.MeasurementFile' -as [type])){
    Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using Microsoft.Win32.SafeHandles;
using System.Runtime.InteropServices;
namespace FirstLightVR {
    public static class MeasurementFile {
        [StructLayout(LayoutKind.Sequential)]
        struct Info {
            public uint attributes, creationLow, creationHigh, accessLow, accessHigh,
                        writeLow, writeHigh, volume, sizeHigh, sizeLow, links, indexHigh, indexLow;
        }
        [DllImport("kernel32.dll", SetLastError=true)]
        static extern bool GetFileInformationByHandle(SafeFileHandle file, out Info info);
        public static string Identity(SafeFileHandle file) {
            Info info;
            if (!GetFileInformationByHandle(file, out info))
                throw new Win32Exception(Marshal.GetLastWin32Error());
            return String.Format("{0:X8}-{1:X8}{2:X8}", info.volume, info.indexHigh, info.indexLow);
        }
    }
}
'@
}

function Read-Heartbeat([string]$Line) {
    if($Line -notmatch '^\[FirstLightSceneStereo\] live ready (HMD|OpenXR) '){return}
    $runtime=if($Matches[1] -eq 'HMD'){'SteamVR'}else{'OpenXR'}
    $values=@{}
    foreach($token in [regex]::Matches($Line,'(?:^|\s)(\w+)=([^\s]+)')){
        $values[$token.Groups[1].Value]=$token.Groups[2].Value
    }
    if($values['liveSignal'] -ne '1'){return}
    $required=$numeric
    if($runtime -eq 'SteamVR'){
        if($values['lastEVRCompositorErrors'] -ne '0/0'){return}
    } else {
        if($values['lastInitError'] -ne '0'){return}
        if(!$values.ContainsKey('xrMenuFrames')){$values['xrMenuFrames']=$values['xrQuadFrames']}
        $required=$numeric+$xrCounters+@('xrPeriodNs','vrSessionOpens','vrSessionResumes')
    }
    foreach($name in $required){
        [long]$number=0
        if(-not [long]::TryParse($values[$name],[Globalization.NumberStyles]::None,
                   [Globalization.CultureInfo]::InvariantCulture,[ref]$number)){return}
        $values[$name]=$number
    }
    if($runtime -eq 'OpenXR' -and $values.xrPeriodNs -eq 0){return}
    if($values.selected -le 0 -or $values.lastAcceptedGeneration -ne $values.selected -or
       $values.acceptedPairs -gt $values.conversions -or
       $values.acceptedWithBothNewSources -gt $values.acceptedPairs -or
       $values.acceptedWithBothNewSources -gt $values.bothSourcesChangedInOneEpoch){return}
    $values['runtime']=$runtime
    return $values
}

$counters=@('acceptedPairs','conversions','pairedOffscreenViews','bothSourcesChangedInOneEpoch',
    'acceptedWithBothNewSources','mismatchedSerials','busy')
$numeric=@('selected','lastAcceptedGeneration')+$counters
$xrCounters=@('xrRepeats','xrMenuFrames','xrNoLayer')
$clock=[Diagnostics.Stopwatch]::StartNew()
$first=$null; $last=$null; $count=0
$identity=$null; [long]$position=0; $anchor=''; $partial=''; $discardFragment=$false
$share=[IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete
while($clock.Elapsed.TotalSeconds -lt $TimeoutSeconds){
    $file=$null
    try {
        $file=[IO.File]::Open($path,[IO.FileMode]::Open,[IO.FileAccess]::Read,$share)
        $id=[FirstLightVR.MeasurementFile]::Identity($file.SafeFileHandle)
        $length=$file.Length
        $reset=$identity -ne $id -or $length -lt $position -or $length-$position -gt 1MB
        if(-not $reset -and $length -gt $position -and $anchor){
            $old=[Convert]::FromBase64String($anchor)
            $probe=New-Object byte[] $old.Length
            $file.Position=$position-$old.Length
            $reset=$file.Read($probe,0,$probe.Length) -ne $probe.Length -or [Convert]::ToBase64String($probe) -cne $anchor
        }
        if($reset){
            $identity=$id; $position=$length; $partial=''; $discardFragment=$false
            $first=$null; $last=$null; $count=0
            if($length){$file.Position=$length-1; $discardFragment=$file.ReadByte() -ne 10}
        }
        $bytesToRead=[int]($length-$position)
        if($bytesToRead){
            $data=New-Object byte[] $bytesToRead
            $file.Position=$position
            $read=$file.Read($data,0,$data.Length)
            if($read -ne $bytesToRead){throw [IO.IOException]::new('Log changed during the read.')}
            $position+=$read
            # All protocol tokens are ASCII. A non-ASCII headset name is opaque.
            $parts=($partial+[Text.Encoding]::ASCII.GetString($data,0,$read)).Split([char]10)
            $partial=$parts[-1]
            $now=$clock.Elapsed.TotalSeconds
            for($i=0;$i -lt $parts.Count-1;$i++){
                if($discardFragment){$discardFragment=$false;continue}
                $line=$parts[$i].TrimEnd([char]13)
                if($line -notmatch '^\[FirstLightSceneStereo\] (live |Theatre gate |Live stereo disarmed|Established per-destination OFFSCREEN serial baseline)'){continue}
                $row=Read-Heartbeat $line
                if(-not $row){$first=$null;$last=$null;$count=0;continue}
                $row['time']=$now
                if($last){
                    $gap=$now-$last.time
                    $restart=$row.runtime -ne $last.runtime -or $row.selected -ne $last.selected -or $row.vrSessionOpens -ne $last.vrSessionOpens -or
                        $row.vrSessionResumes -ne $last.vrSessionResumes -or $gap -lt 1.0 -or $gap -gt 3.5
                    $tracked=$counters
                    if($row.runtime -eq 'OpenXR'){$tracked=$counters+$xrCounters}
                    foreach($k in $tracked){if($row[$k] -lt $last[$k]){$restart=$true}}
                    if($restart){$first=$null;$last=$null;$count=0}
                    elseif($row.acceptedPairs -eq $last.acceptedPairs -or $row.pairedOffscreenViews -eq $last.pairedOffscreenViews -or
                           $row.conversions -eq $last.conversions){$first=$null;$last=$null;$count=0;continue}
                }
                if(-not $first){$first=$row}
                $last=$row;$count++
            }
            if($partial.Length -gt 65536){$partial='';$discardFragment=$true;$first=$null;$last=$null;$count=0}
        }
        if($reset -or $bytesToRead){
            $n=[int][Math]::Min([long]96,$position)
            $tail=New-Object byte[] $n
            $file.Position=$position-$n
            if($file.Read($tail,0,$n) -ne $n){throw [IO.IOException]::new('Log changed before the next observation.')}
            $anchor=[Convert]::ToBase64String($tail)
        }
    } catch [IO.IOException] {
        $identity=$null; $first=$null; $last=$null; $count=0
    } finally {
        if($file){$file.Dispose()}
    }
    if($count -ge $Samples){
        $seconds=$last.time-$first.time
        $accepted=$last.acceptedPairs-$first.acceptedPairs
        $changed=$last.acceptedWithBothNewSources-$first.acceptedWithBothNewSources
        $rate=$accepted/$seconds
        $result=[ordered]@{
            Seconds=[Math]::Round($seconds,3)
            Samples=$count
            AcceptedPairs=$accepted
            AcceptedPairsPerSecond=[Math]::Round($rate,3)
            BothGridsChanged=$last.bothSourcesChangedInOneEpoch-$first.bothSourcesChangedInOneEpoch
            AcceptedWithBothGridsChanged=$changed
            AcceptedWithBothGridsChangedPerSecond=[Math]::Round($changed/$seconds,3)
            MismatchedSerials=$last.mismatchedSerials-$first.mismatchedSerials
            BusySkips=$last.busy-$first.busy
            Reached120AcceptedPairsPerSecond=($rate -ge 120)
            Runtime=$last.runtime
            Scope='Successful SteamVR eye pairs with matching game render stamps. Changed grids count only sampled content changes. Physical display rate is unmeasured.'
        }
        if($last.runtime -eq 'OpenXR'){
            # acceptedPairs only advances after a newly copied pair reaches xrEndFrame.
            $result['RepeatedProjectionFrames']=$last.xrRepeats-$first.xrRepeats
            $result['TheatreFrames']=$last.xrMenuFrames-$first.xrMenuFrames
            if($last.ContainsKey('xrQuadFrames')){$result['TheatreQuadFrames']=$result['TheatreFrames']}
            $result['NoLayerFrames']=$last.xrNoLayer-$first.xrNoLayer
            $result['LastPredictedDisplayPeriodNs']=$last.xrPeriodNs
            $result['Scope']='New OpenXR projection pairs with matching game render stamps. Changed grids count only sampled content changes. The runtime predicts the display period. Physical display rate is unmeasured.'
        }
        [pscustomobject]$result
        return
    }
    Start-Sleep -Milliseconds 40
}
throw "Timed out without $Samples consecutive advancing stereo heartbeats. Enter a stable stereo gameplay scene and retry. Log: $path"
