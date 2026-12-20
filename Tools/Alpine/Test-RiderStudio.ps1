[CmdletBinding()]
param([string]$EngineRoot='E:\Epic Games\UE_5.9',[switch]$Capture,[switch]$LocalCache)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot\..\..").Path
$focus=Get-Content -LiteralPath "$root\Config\Rennfokus.json" -Raw -Encoding UTF8 | ConvertFrom-Json
if($focus.mode -ne 'Modern' -or $focus.course -notmatch '^[A-Za-z0-9]+$'){throw 'Invalid Modern focus'}
$course=$focus.course
$editor=Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$testDir=New-Item -ItemType Directory -Force "$root\Saved\Test"
$logDir=New-Item -ItemType Directory -Force "$root\Saved\Logs"
$log="$logDir\RiderStudio-$course-$([guid]::NewGuid().ToString('N')).log"
$extra=if($Capture){'-RenderOffscreen -windowed -ResX=1440 -ResY=810 -d3d12 -sm6 -RiderStudioCapture'}else{'-nullrhi -AlpinSmoke -RiderStudioTest'}
if($LocalCache){$extra+=' -DDC=(Local)'}
if(!(Test-Path -LiteralPath "$root\Content\AlpinKit")){$extra+=' -AlpinSourceOnly -AlpinRemaster'}
$start=Get-Date
$proc=Start-Process -FilePath $editor -ArgumentList "`"$root\AlpinRacing.uproject`" /Engine/Maps/Entry -game $extra -Piste=$course -Rider=Classic -RacingMode=Modern -NoSound -unattended -NoSplash -NoLiveCoding -NoP4 -NoAnalytics -Multiprocess -abslog=`"$log`"" -WindowStyle Hidden -PassThru
Write-Output "RIDER_LOG $log"
if(!$proc.WaitForExit(720000)){throw "Timeout. Check $log (PID $($proc.Id))"}
Select-String -Path $log -Pattern 'RIDER_STUDIO_|ALPIN_SMOKE_OK|ALPIN_PREVIEW_OK|ALPIN_PHYSICS|Failed to compile Material|LogTemp: Error:' | ForEach-Object {$_.Line}
if($proc.ExitCode -ne 0 -or (Select-String -Path $log -Pattern 'Failed to compile Material.*Studio|LogTemp: Error:|LogWindows: Error:|LogMaterial: Warning:.*Studio' -Quiet)){throw "Rider test failed. See $log"}
if($Capture){
    foreach($name in 'RiderStudio','RiderPortrait'){
        $shot=Get-Item -LiteralPath "$testDir\$name.png"
        if($shot.LastWriteTime -lt $start){throw "Stale image $shot"}
        Write-Output $shot.FullName
    }
}else{
    foreach($mark in 'RIDER_STUDIO_CONTROLS OK','RIDER_STUDIO_PASS model=0','RIDER_STUDIO_PASS model=1','RIDER_STUDIO_PASS model=2','RIDER_STUDIO_TEST OK',"ALPIN_SMOKE_OK .*course=$course\s*$"){
        if(!(Select-String -LiteralPath $log -Pattern $mark -Quiet)){throw "Missing $mark in $log"}
    }
}
