# SPDX-License-Identifier: GPL-3.0-or-later
#Requires -Version 5.1
[CmdletBinding()]
param([string]$GameDirectory)

$ErrorActionPreference='Stop'

function Find-VRInstall([string]$Path) {
    if (!$Path) { return }
    $dir=[IO.DirectoryInfo]::new([IO.Path]::GetFullPath($Path))
    while ($dir) {
        $retail=if ($dir.Name -eq 'Retail') {$dir.FullName} else {Join-Path $dir.FullName 'Retail'}
        if ([IO.File]::Exists((Join-Path $retail '007FirstLight.exe')) -and
            [IO.File]::Exists((Join-Path $retail 'mods/FirstLightSceneStereo.dll'))) { return $retail }
        $dir=$dir.Parent
    }
}

function Get-VRRecommendation([string]$Retail) {
    try {
        $log=Join-Path $Retail 'ZKntSDK.log'
        $line=Get-Content -LiteralPath $log -Tail 500 -ErrorAction Stop |
            Where-Object {$_ -match 'live ready OpenXR .+ recommended=\d+x\d+' -and $_ -notmatch 'Dream Air SIM'} |
            Select-Object -Last 1
        if ($line -match 'recommended=(\d{1,5})x(\d{1,5})') { return @([int]$Matches[1],[int]$Matches[2]) }
    } catch { } # A running game may have the log locked.
    return @(0,0)
}

function Get-VRFile([string]$Path) {
    if (![IO.File]::Exists($Path)) { return '' }
    # Map each byte one-to-one, preserving Chinese comments, legacy encodings and UTF-8 BOM.
    $text=[Text.Encoding]::GetEncoding(28591).GetString([IO.File]::ReadAllBytes($Path))
    if ($text.Contains([string][char]0)) { throw '配置文件编码不受支持。Use a UTF-8 or 8-bit INI file.' }
    return $text
}

function Edit-VRText([string]$Text,[Collections.IDictionary]$Settings) {
    $bom=[Text.Encoding]::GetEncoding(28591).GetString([byte[]](239,187,191))
    $prefix=''
    if ($Text.StartsWith($bom,[StringComparison]::Ordinal)) { $Text=$Text.Substring(3);$prefix=$bom }
    $lines=[regex]::Split($Text,'(\r\n|\n|\r)')
    $found=@{}; $active=$false; $insert=-1
    for ($i=0;$i -lt $lines.Length;$i+=2) {
        if ($lines[$i] -match '^[ \t]*\[([^\]]+)\]') {
            $active=$Matches[1].Trim() -eq 'rendering'
            if ($active) { $insert=$i+2 }
        } elseif ($active -and $lines[$i] -match '^([ \t]*(render_width|render_height|render_scale|headset_density)[ \t]*=[ \t]*)([^;#]*?)([ \t]*(?:[;#].*)?)$') {
            $key=$Matches[2]
            $found[$key]=$Matches[3]
            if ($Settings) { $lines[$i]=$Matches[1]+$Settings[$key]+$Matches[4] }
        }
    }
    if (!$Settings) { return $found }
    $nl=if ($lines.Length -gt 1) {$lines[1]} else {"`r`n"}
    $missing=foreach ($key in $Settings.Keys) {
        if (!$found.ContainsKey($key)) { "$key=$($Settings[$key])$nl" }
    }
    if ($insert -lt 0) {
        if ($Text.Length -and $Text -notmatch '[\r\n]$') { $Text+=$nl }
        return $prefix+$Text+'[rendering]'+$nl+($missing -join '')
    }
    if ($missing) {
        if ($insert -ge $lines.Length) { $lines[-1]+=$nl+($missing -join '') }
        else { $lines[$insert]=($missing -join '')+$lines[$insert] }
    }
    return $prefix+($lines -join '')
}

function Get-VRValues([string]$Path) {
    $values=Edit-VRText (Get-VRFile $Path)
    [int]$w=0; [int]$h=0; [decimal]$scale=1
    if (![int]::TryParse($values['render_width'],[ref]$w) -or ![int]::TryParse($values['render_height'],[ref]$h) -or
        $w -lt 640 -or $w -gt 16384 -or $h -lt 640 -or $h -gt 16384) { $w=0;$h=0 }
    if (![decimal]::TryParse($values['render_scale'],[Globalization.NumberStyles]::AllowDecimalPoint,
          [Globalization.CultureInfo]::InvariantCulture,[ref]$scale) -or $scale -lt .25 -or $scale -gt 1.5) { $scale=1 }
    return @{Width=$w; Height=$h; Scale=$scale}
}

function Test-VRGameActive {
    return [bool](Get-Process -Name 007FirstLight -ErrorAction SilentlyContinue)
}

function Set-VRValues([string]$Retail,[int]$Width,[int]$Height,[decimal]$Scale) {
    if (($Width -or $Height) -and ($Width -lt 640 -or $Width -gt 16384 -or $Height -lt 640 -or $Height -gt 16384)) {
        throw '每边范围 640–16384。Each dimension must be 640–16384.'
    }
    if ($Scale -lt .25 -or $Scale -gt 1.5) { throw '倍率范围 / Scale range 0.25–1.50' }
    if ((Find-VRInstall $Retail) -ne $Retail) { throw '请先安装模组。Install the VR mod first.' }
    if (Test-VRGameActive) {
        throw '请先退出游戏再保存。Close 007 First Light before saving.'
    }
    $settings=[ordered]@{
        headset_density='true';render_width="$Width";render_height="$Height"
        render_scale=$Scale.ToString('0.00',[Globalization.CultureInfo]::InvariantCulture)
    }
    $path=Join-Path $Retail 'mods/FirstLightSceneStereo.ini'
    $old=Get-VRFile $path
    $new=Edit-VRText $old $settings
    $temp=$path+'.'+[guid]::NewGuid().ToString('N')+'.tmp'
    try {
        [IO.File]::WriteAllBytes($temp,[Text.Encoding]::GetEncoding(28591).GetBytes($new))
        if ((Get-VRFile $path) -cne $old) { throw '配置已更改，请重试。Settings changed. Try again.' }
        if ([IO.File]::Exists($path)) { [IO.File]::Replace($temp,$path,[NullString]::Value) }
        else { [IO.File]::Move($temp,$path) }
    } finally {
        if ([IO.File]::Exists($temp)) { [IO.File]::Delete($temp) }
    }
}

function Get-VRPreview([double]$Width,[double]$Height,[double]$Scale,[bool]$AutoSize) {
    $w=$Width*$Scale;$h=$Height*$Scale
    if ($w -and $h -and (!$AutoSize -or $Scale -ne 1)) {
        $factor=[Math]::Min(1.0,[Math]::Min(8192.0/[Math]::Max($w,$h),[Math]::Sqrt(40000000.0/($w*$h))))
        $w=[Math]::Max(320.0,$w*$factor)
        $h=[Math]::Max(320.0,$h*$factor)
    }
    $w=[Math]::Floor($w+0.5); $h=[Math]::Floor($h+0.5)
    $ratio=if ($Width -and $Height) {$w*$h/($Width*$Height)}else{$Scale*$Scale}
    $size=if ($w -and $h) {"$w × $h"}else{'头显推荐值 / Headset × '+$Scale.ToString('0.00')}
    return ('{0}     ·     {1:0.#}%  像素 / pixels vs 1×' -f $size,($ratio*100))
}

if ($MyInvocation.InvocationName -eq '.') { return }

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
[Windows.Forms.Application]::EnableVisualStyles()
$form=[Windows.Forms.Form]::new()
$form.Text='007 First Light VR · OpenXR'
$form.Font=[Drawing.Font]::new('Segoe UI',10)
$form.AutoScaleMode='Dpi'
$form.AutoScaleDimensions=[Drawing.SizeF]::new(96,96)
$form.ClientSize=[Drawing.Size]::new(568,445)
$form.StartPosition='CenterScreen'
$form.BackColor=[Drawing.Color]::White
$form.FormBorderStyle='FixedDialog'
$form.MaximizeBox=$false
$form.MinimizeBox=$false
function New-VRControl($Kind,$Label,$X,$Y,$Width,$Height) {
    $c=New-Object "System.Windows.Forms.$Kind"
    $c.SetBounds($X,$Y,$Width,$Height)
    $c.Text=$Label
    if ($Kind -eq 'Label') { $c.TextAlign='MiddleLeft' }
    $form.Controls.Add($c)
    return $c
}
function New-VRDimension($X) {
    $n=New-VRControl NumericUpDown '' $X 146 125 30
    $n.Minimum=640;$n.Maximum=16384;$n.Increment=16
    return $n
}
$title=New-VRControl Label '渲染分辨率  /  Render resolution' 24 12 520 36
$title.Font=[Drawing.Font]::new('Segoe UI',14,[Drawing.FontStyle]::Bold)
$folder=New-VRControl TextBox '' 24 56 368 28
$folder.ReadOnly=$true
$pick=New-VRControl Button '游戏目录 / Browse' 400 52 144 33
[void](New-VRControl Label '每眼 / Per eye' 24 100 152 28)
$preset=New-VRControl ComboBox '' 188 100 356 28
$preset.DropDownStyle='DropDownList'
$preset.Items.AddRange(@('头显推荐 / Headset default','1920 × 1920','2560 × 2560','3200 × 3200','3840 × 3552','自定义 / Custom'))
$dimLabel=New-VRControl Label '宽 × 高 / Width × Height' 24 145 164 26
$autoLabel=New-VRControl Label '跟随头显推荐值 / Use headset size before scaling' 24 145 519 26
$wBox=New-VRDimension 188
$dimCross=New-VRControl Label '×' 325 145 20 26
$hBox=New-VRDimension 348
[void](New-VRControl Label '倍率 / Scale' 24 192 160 28)
$slider=New-VRControl TrackBar '' 180 192 248 47
$slider.Minimum=25;$slider.Maximum=150;$slider.TickFrequency=25;$slider.LargeChange=5
$scaleBox=New-VRControl NumericUpDown '' 436 192 88 28
$scaleBox.DecimalPlaces=2;$scaleBox.Minimum=.25;$scaleBox.Maximum=1.50;$scaleBox.Increment=.05
[void](New-VRControl Label '×' 530 192 24 26)
[void](New-VRControl Label '每眼预计输出 / Estimated per eye' 24 245 515 25)
$preview=New-VRControl Label '' 24 272 520 42
$preview.BackColor=[Drawing.Color]::FromArgb(235,244,255)
$preview.ForeColor=[Drawing.Color]::FromArgb(10,68,130)
$preview.TextAlign='MiddleCenter'
$preview.Font=[Drawing.Font]::new('Segoe UI',11,[Drawing.FontStyle]::Bold)
[void](New-VRControl Label '卡顿时可试 0.75×。实际分辨率受头显限制，保存后下次启动生效。' 24 320 532 24)
[void](New-VRControl Label 'Try 0.75× for smoother play. Headset limits apply. Restart to use.' 24 346 532 24)
$reset=New-VRControl Button '恢复默认 / Reset' 24 386 156 38
$cancel=New-VRControl Button '取消 / Cancel' 284 386 122 38
$save=New-VRControl Button '保存 / Save' 414 386 130 38
$save.BackColor=[Drawing.Color]::FromArgb(20,91,172)
$save.ForeColor=[Drawing.Color]::White
$save.FlatStyle='Flat'
$save.Enabled=$false
$form.AcceptButton=$save
$form.CancelButton=$cancel
$state=@{suggested=@(0,0)}
function Update-VRPreview {
    $autoSize=$preset.SelectedIndex -eq 0
    $w=$wBox.Value;$h=$hBox.Value
    if ($autoSize) { $w,$h=$state.suggested }
    $preview.Text=Get-VRPreview $w $h $scaleBox.Value $autoSize
}
function Set-VRSelection([int]$Width,[int]$Height,[decimal]$Scale) {
    $scaleBox.Value=$Scale
    if (!$Width) { $preset.SelectedIndex=0 }
    else {
        $n=$preset.Items.IndexOf("$Width × $Height")
        if ($n -lt 0) { $n=$preset.Items.Count-1 }
        $preset.SelectedIndex=$n
        $wBox.Value=$Width;$hBox.Value=$Height
    }
    Update-VRPreview
}
function Set-VRFolder([string]$Dir) {
    $retail=Find-VRInstall $Dir
    if (!$retail) { throw '请选择已安装 VR 模组的游戏目录。Select the game folder with the VR mod installed.' }
    $config=Get-VRValues (Join-Path $retail 'mods/FirstLightSceneStereo.ini')
    $state.suggested=Get-VRRecommendation $retail
    $folder.Text=$retail
    Set-VRSelection @config
    $save.Enabled=$true
}
function Show-VRMessage([string]$Message) {
    [void][Windows.Forms.MessageBox]::Show($form,$Message,$form.Text,'OK','Warning')
}
$preset.Add_SelectedIndexChanged({
    $autoSize=$preset.SelectedIndex -eq 0
    $custom=$preset.SelectedIndex -eq $preset.Items.Count-1
    $wBox.Enabled=$custom;$hBox.Enabled=$custom
    if ($autoSize) {
        $wBox.Value=2560;$hBox.Value=2560
    } elseif (!$custom) {
        $sizes=$preset.Text -split ' × '
        $wBox.Value=[int]$sizes[0];$hBox.Value=[int]$sizes[1]
    }
    $wBox.Visible=!$autoSize;$hBox.Visible=!$autoSize
    $dimLabel.Visible=!$autoSize;$dimCross.Visible=!$autoSize;$autoLabel.Visible=$autoSize
    Update-VRPreview
})
$wBox.Add_ValueChanged({Update-VRPreview})
$hBox.Add_ValueChanged({Update-VRPreview})
$slider.Add_ValueChanged({$scaleBox.Value=[decimal]$slider.Value/100})
$scaleBox.Add_ValueChanged({$slider.Value=[int]($scaleBox.Value*100);Update-VRPreview})
$reset.Add_Click({Set-VRSelection 0 0 1})
$cancel.Add_Click({$form.Close()})
$pick.Add_Click({
    $picker=[Windows.Forms.FolderBrowserDialog]::new()
    try {
        $picker.Description='选择游戏目录 / Select the 007 First Light game folder'
        $picker.ShowNewFolderButton=$false
        if ($picker.ShowDialog($form) -eq 'OK') { Set-VRFolder $picker.SelectedPath }
    } catch { Show-VRMessage $_.Exception.Message }
    finally { $picker.Dispose() }
})
$save.Add_Click({
    try {
        $w=$wBox.Value;$h=$hBox.Value
        if ($preset.SelectedIndex -eq 0) { $w=0;$h=0 }
        Set-VRValues $folder.Text $w $h $scaleBox.Value
        [void][Windows.Forms.MessageBox]::Show($form,'已保存，下次启动生效。Saved for the next launch.',$form.Text,'OK','Information')
        $form.Close()
    } catch { Show-VRMessage $_.Exception.Message }
})
$form.Add_Shown({
    try {
        Set-VRSelection 0 0 1
        $start=if ($GameDirectory) {$GameDirectory}else{$PSScriptRoot}
        if (Find-VRInstall $start) { Set-VRFolder $start }
        else { $pick.PerformClick() }
    } catch { Show-VRMessage $_.Exception.Message }
})
try { [void]$form.ShowDialog() } finally { $form.Dispose() }
