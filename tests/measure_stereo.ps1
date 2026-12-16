# SPDX-License-Identifier: GPL-3.0-or-later
[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$SourceDirectory,[switch]$OpenXROnly)
$ErrorActionPreference='Stop'
$command=(Resolve-Path -LiteralPath (Join-Path $SourceDirectory 'scripts/measure-stereo.ps1')).ProviderPath
$name='FirstLightVR-Measurement-'+[Guid]::NewGuid().ToString('N')
$temp=[IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$root=[IO.Path]::Combine($temp,$name)
$retail=Join-Path $root 'Retail'
$log=Join-Path $retail 'ZKntSDK.log'
$utf8=New-Object Text.UTF8Encoding($false)
function Heartbeat([int]$Count,[int]$Generation=7,[string]$Signal='1',[string]$ErrorPair='0/0'){
    return "[FirstLightSceneStereo] live ready HMD Test selected=$Generation conversions=$Count acceptedPairs=$Count lastAcceptedGeneration=$Generation lastEVRCompositorErrors=$ErrorPair busy=$([int]($Count/90)) liveSignal=$Signal bothSourcesChangedInOneEpoch=$([int]($Count/2)) acceptedWithBothNewSources=$([int]($Count/2)) pairedOffscreenViews=$Count mismatchedSerials=$([int]($Count/180))"
}
function XRHeartbeat([int]$Count,[int]$Repeats,[int]$Quads,[int]$Empty) {
    $common=(Heartbeat $Count).Replace('live ready HMD Test','live ready OpenXR FirstLightVR Dream Air SIM recommended=3840x3552/3840x3552')
    return "$common xrPrimary=60 xrQuadFrames=$Quads xrRepeats=$Repeats xrNoLayer=$Empty xrPeriodNs=11111111 xrSource=3840x3552 vrSessionOpens=1 vrSessionResumes=0 lastInitError=0"
}
function Op([int]$Delay,[string]$Text,[string]$Kind='append'){
    [pscustomobject]@{Delay=$Delay;Text=$Text;Kind=$Kind}
}
function GoodTail([string]$Session='') {
    Op 1200 ((Heartbeat 900)+$Session+"`n")
    $half=(Heartbeat 1080)+$Session
    Op 1050 ($half.Substring(0,40))
    Op 150 ($half.Substring(40)+"`r`n")
    Op 1200 ((Heartbeat 1260)+$Session+"`n")
}
function Assert-Case([string]$Label,[object[]]$Actions,[string]$Runtime='SteamVR'){
    [IO.File]::WriteAllText($log,((Heartbeat 39000)+"`n")*4,$utf8)
    $writer=[PowerShell]::Create()
    [void]$writer.AddScript({
        param($Path,$Steps)
        $ErrorActionPreference='Stop'
        $enc=New-Object Text.UTF8Encoding($false)
        foreach($s in $Steps){
            Start-Sleep -Milliseconds $s.Delay
            if($s.Kind -eq 'replace'){
                [IO.File]::WriteAllText($Path+'.new',$s.Text,$enc)
                [IO.File]::Move($Path,$Path+'.old')
                [IO.File]::Move($Path+'.new',$Path)
            } elseif($s.Kind -eq 'rewrite'){
                # This case simulates a complete truncate/regrow between polls.
                # A reader that first sees a zero-length file could legitimately
                # count the next heartbeat as new. Hold the file until it is full.
                $bytes=$enc.GetBytes($s.Text)
                $stream=$null
                for($attempt=0;$attempt -lt 40 -and !$stream;$attempt++){
                    try {
                        $stream=[IO.File]::Open($Path,[IO.FileMode]::Create,
                            [IO.FileAccess]::Write,[IO.FileShare]::None)
                    } catch [IO.IOException] {Start-Sleep -Milliseconds 10}
                }
                if(!$stream){throw 'Failed to acquire synthetic log for replacement'}
                try {$stream.Write($bytes,0,$bytes.Length)} finally {$stream.Dispose()}
            } else {
                [IO.File]::AppendAllText($Path,$s.Text,$enc)
            }
        }
    }).AddArgument($log).AddArgument($Actions)
    $pending=$writer.BeginInvoke()
    try {
        $result=@(& $command -GameDirectory $root -Samples 3 -TimeoutSeconds 22)
        [void]$writer.EndInvoke($pending)
        if($writer.HadErrors){throw $writer.Streams.Error[0]}
        if($result.Count -ne 1){throw "$Label did not return exactly one object"}
        $r=$result[0]
        $pairs,$mismatches,$busy=if($Runtime -eq 'OpenXR'){144,1,2}else{360,2,4}
        $changed=$pairs/2
        if($r.Runtime -ne $Runtime -or $r.Samples -ne 3 -or $r.AcceptedPairs -ne $pairs -or $r.BothGridsChanged -ne $changed -or $r.AcceptedWithBothGridsChanged -ne $changed -or
           $r.MismatchedSerials -ne $mismatches -or $r.BusySkips -ne $busy -or $r.Seconds -lt 2 -or $r.Seconds -gt 3.5 -or
           [Math]::Abs($r.AcceptedPairsPerSecond-$pairs/$r.Seconds) -gt .15 -or
           [Math]::Abs($r.AcceptedWithBothGridsChangedPerSecond-$changed/$r.Seconds) -gt .1 -or
           $r.Reached120AcceptedPairsPerSecond -ne ($r.AcceptedPairsPerSecond -ge 120)){
            throw "$Label leaked measurements across a discontinuity: $($r|ConvertTo-Json -Compress)"
        }
        if($Runtime -eq 'OpenXR' -and ($r.RepeatedProjectionFrames -ne 57 -or $r.TheatreQuadFrames -ne 2 -or
           $r.NoLayerFrames -ne 3 -or $r.LastPredictedDisplayPeriodNs -ne 11111111)){
            throw "$Label reported incorrect OpenXR frame deltas: $($r|ConvertTo-Json -Compress)"
        }
    } finally {
        $writer.Stop();$writer.Dispose()
        if([IO.File]::Exists($log+'.old')){[IO.File]::Delete($log+'.old')}
    }
}
try {
    [void][IO.Directory]::CreateDirectory($retail)
    $xrSteps=@(
        Op 350 ((Heartbeat 180)+" vrSessionOpens=1 vrSessionResumes=0`n")
        Op 1200 ((Heartbeat 360)+" vrSessionOpens=1 vrSessionResumes=0`n")
        Op 1200 ((XRHeartbeat 540 30 5 0)+"`n")
        # Only repeated projection frames advance. This interval cannot count toward the sample.
        Op 1200 ((XRHeartbeat 540 105 5 0)+"`n")
        Op 1200 ((XRHeartbeat 900 160 8 1)+"`n")
        Op 1200 ((XRHeartbeat 972 187 9 3).Replace('xrQuadFrames','xrMenuFrames')+"`n")
        Op 1200 ((XRHeartbeat 1044 217 10 4)+"`n")
    )
    Assert-Case 'OpenXR new pairs, repeats and runtime switch' $xrSteps 'OpenXR'
    if($OpenXROnly){Write-Output 'OpenXR measurement synthetic test passed.';return}
    # Pre-existing complete rows and a final partial row cannot count as live.
    [IO.File]::WriteAllText($log,((Heartbeat 1)+"`n")*6+(Heartbeat 22),$utf8)
    $timedOut=$false
    try { $null=& $command -GameDirectory $root -Samples 3 -TimeoutSeconds 1 }
    catch { if($_.Exception.Message -notlike 'Timed out without*'){throw};$timedOut=$true }
    if(-not $timedOut){throw 'Pre-existing samples were counted'}
    $prefix=@(Op 350 ((Heartbeat 180)+"`n");Op 1200 ((Heartbeat 360)+"`n"))
    $tail=@(GoodTail)
    Assert-Case 'theatre' ($prefix+@(Op 100 "[FirstLightSceneStereo] Theatre gate scene=true`n")+$tail)
    Assert-Case 'bad compositor status' ($prefix+@(Op 100 ((Heartbeat 370 7 '1' '101/0')+"`n"))+$tail)
    Assert-Case 'inactive signal' ($prefix+@(Op 100 ((Heartbeat 370 7 '0')+"`n"))+$tail)
    Assert-Case 'generation' (@(Op 350 ((Heartbeat 180 8)+"`n");Op 1200 ((Heartbeat 360 8)+"`n"))+$tail)
    $oldSession=" vrSessionOpens=1 vrSessionResumes=1`n"
    Assert-Case 'VR session resume' (@(Op 350 ((Heartbeat 180)+$oldSession);Op 1200 ((Heartbeat 360)+$oldSession))+@(GoodTail ' vrSessionOpens=1 vrSessionResumes=2'))
    Assert-Case 'counter rollback' (@(Op 350 ((Heartbeat 1800)+"`n");Op 1200 ((Heartbeat 1980)+"`n"))+$tail)
    Assert-Case 'file replacement' ($prefix+@(Op 200 ((Heartbeat 800)+"`n") 'replace')+$tail)
    Assert-Case 'truncate and regrow' ($prefix+@(Op 200 (("rewritten stale log`n"*270)+(Heartbeat 800)+"`n") 'rewrite')+$tail)
    Assert-Case 'delayed heartbeat' ($prefix+@(Op 2700 "[observer] unrelated`n")+$tail)
    Assert-Case 'batched heartbeat' ($prefix+@(Op 1200 ((Heartbeat 600)+"`n"+(Heartbeat 900)+"`n"))+$tail[1..3])
    Assert-Case 'stalled counters' ($prefix+@(Op 1200 ((Heartbeat 360)+"`n"))+$tail)
    Write-Output 'Stereo measurement synthetic tests passed.'
} finally {
    if([IO.Directory]::Exists($root) -and [IO.Path]::GetDirectoryName($root).TrimEnd('\') -eq $temp.TrimEnd('\') -and
       [IO.Path]::GetFileName($root) -eq $name){[IO.Directory]::Delete($root,$true)}
}
