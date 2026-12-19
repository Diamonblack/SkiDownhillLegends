param(
    [string]$EngineRoot='E:\Epic Games\UE_5.9',
    [ValidateRange(1,101)][int]$Frames=1,
    [switch]$Before
)
$ErrorActionPreference='Stop'
if($Frames%2 -eq 0){throw 'Use an odd number of frames to include the central sample.'}
$root=(Resolve-Path "$PSScriptRoot\..\..").Path
$focus=Get-Content -Raw -LiteralPath "$root\Config\Rennfokus.json" | ConvertFrom-Json
$key=$focus.course
if($focus.mode -ne 'Modern' -or $key -notmatch '^[A-Za-z0-9]+$'){throw 'Invalid Modern course'}
$shots=@(Get-Content -LiteralPath "$PSScriptRoot\$key.shots" | Where-Object {$_ -match '^\s*\d'})
if(!$shots.Count){throw "No camera positions for $key"}
$folder="$root\Saved\LightStudy\$key"
$tag=if($Before){'Before'}else{'Winter'}
$result="$folder\$tag-$([guid]::NewGuid().ToString('N').Substring(0,8))"
New-Item -ItemType Directory -Force -Path $result | Out-Null
$log="$result\render.log"
$editor="$EngineRoot\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$paramsUE="`"$root\AlpinRacing.uproject`" /Engine/Maps/Entry -game -RenderOffscreen -windowed -ResX=1440 -ResY=810 -d3d12 -sm6 -AlpinCapture -AlpinLightStudy -StudyFrames=$Frames -NoSound -unattended -NoSplash -NoLiveCoding -NoP4 -NoAnalytics -Piste=$key -Rider=Classic -RacingMode=Modern -abslog=`"$log`""
if($Before){$paramsUE+=" -ini:Game:[AlpinScenery.$key]:SunElevation=0"}
$start=Get-Date
$process=Start-Process -FilePath $editor -ArgumentList $paramsUE -PassThru -WindowStyle Hidden
if(!$process.WaitForExit(600000)){throw "Timeout PID $($process.Id), $log"}
if($process.ExitCode -ne 0){throw "Unreal ExitCode $($process.ExitCode), $log"}
$lit=Select-String -LiteralPath $log -SimpleMatch 'ALPINE_LIGHT ' -Quiet
if([bool]$lit -eq [bool]$Before){throw "Unexpected light profile, $log"}
if(@(Select-String -LiteralPath $log -SimpleMatch 'ALPINE_STUDY file=').Count -ne $shots.Count){throw "Incomplete capture, $log"}
for($i=0;$i -lt $shots.Count;$i++){
    for($j=0;$j -lt $Frames;$j++){
        $file=Get-Item -LiteralPath ('{0}\{1:D2}-{2:D3}.png' -f $folder,$i,$j)
        if($file.LastWriteTime -lt $start){throw "Stale image $file"}
        Copy-Item -LiteralPath $file.FullName -Destination $result
    }
}
Write-Output $result
