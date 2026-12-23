param(
    [string]$EngineRoot='E:\Epic Games\UE_5.9',
    [ValidateRange(1,101)][int]$Frames=1,
    [switch]$Benchmark,
    [switch]$RiderStudy,
    [switch]$ForestStudy,
    [switch]$ForestBaseline,
    [switch]$Control,
    [switch]$Before
)
$ErrorActionPreference='Stop'
if($Frames%2 -eq 0){throw 'Use an odd number of frames to include the central sample.'}
$root=(Resolve-Path "$PSScriptRoot\..\..").Path
$focus=Get-Content -Raw -LiteralPath "$root\Config\Rennfokus.json" | ConvertFrom-Json
$key=$focus.course
if($focus.mode -ne 'Modern' -or $key -notmatch '^[A-Za-z0-9]+$'){throw 'Invalid Modern course'}
if($ForestBaseline){$ForestStudy=$true}
if($ForestStudy -and ($Control -or $Before -or $key -ne 'Stelvio')){throw 'Forest comparison requires Modern Stelvio and regular lighting and ice.'}
if($RiderStudy -and ($ForestStudy -or $Benchmark -or $Before -or $Control)){throw 'Use RiderStudy with regular lighting and ice.'}
$list=if($RiderStudy){"$key-Rider.shots"}elseif($ForestStudy){"$key-Forest.shots"}else{"$key.shots"}
$shots=@(Get-Content -LiteralPath "$PSScriptRoot\$list" | Where-Object {$_ -match '^\s*\d'})
if(!$shots.Count){throw "No camera positions for $key"}
$folder="$root\Saved\LightStudy\$key"
if($RiderStudy){$folder+="\Rider"}
if($Before -and $Control){throw 'Use either -Before (lighting) or -Control (ice and forest).'}
$tag=if($Before){'Before'}elseif($Control){'Control'}else{'Winter'}
if($ForestStudy){$tag=if($ForestBaseline){'Forest-Baseline'}else{'Forest'}}
if($Benchmark){$tag="Bench-$tag"}
$result="$folder\$tag-$([guid]::NewGuid().ToString('N').Substring(0,8))"
New-Item -ItemType Directory -Force -Path $result | Out-Null
$log="$result\render.log"
$editor="$EngineRoot\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$paramsUE="`"$root\AlpinRacing.uproject`" /Engine/Maps/Entry -game -RenderOffscreen -windowed -ResX=1440 -ResY=810 -d3d12 -sm6 -AlpinCapture -AlpinLightStudy -StudyFrames=$Frames -NoSound -unattended -NoSplash -NoLiveCoding -NoP4 -NoAnalytics -Piste=$key -Rider=Classic -RacingMode=Modern -abslog=`"$log`""
if($RiderStudy){$paramsUE+=' -AlpinRiderStudy -Multiprocess -ModelContextProtocolPort=8272 -corelimit=7'}
if($ForestStudy){$paramsUE+=' -AlpinForestStudy -Multiprocess -ModelContextProtocolPort=8271 -corelimit=7'}
if($ForestBaseline){$paramsUE+=' -StelvioForestBaseline'}
if($Before){$paramsUE+=" -ini:Game:[AlpinScenery.$key]:SunElevation=0"}
if($Control){$paramsUE+=" -ini:Game:[AlpinScenery.$key]:IcePolish=0,[AlpinScenery.$key]:ForestInfill=0"}
if($Benchmark){
    $paramsUE+=' -AlpinStudyBenchmark -NoVSync -ExecCmds="r.ScreenPercentage 100,t.MaxFPS 0"'
}
$start=Get-Date
$process=Start-Process -FilePath $editor -ArgumentList $paramsUE -PassThru -WindowStyle Hidden
if(!$process.WaitForExit(600000)){throw "Timeout PID $($process.Id), $log"}
if($process.ExitCode -ne 0){throw "Unreal ExitCode $($process.ExitCode), $log"}
if(Select-String -LiteralPath $log -Pattern 'Failed to compile Material|ALPINE_ICE missing|LogMaterial: Error:' -Quiet){
    throw "Invalid material, $log"
}
if($ForestStudy){
    $bands=if($ForestBaseline){"1 chunks=1"}else{"4 chunks=3"}
    if(!(Select-String -LiteralPath $log -Pattern "ALPINE_CROWN_BANDS count=$bands\s*$" -Quiet)){
        throw "Unexpected forest configuration. Rebuild AlpinRacingEditor and check $log"
    }
}
$lit=Select-String -LiteralPath $log -SimpleMatch 'ALPINE_LIGHT ' -Quiet
if([bool]$lit -eq [bool]$Before){throw "Unexpected light profile, $log"}
if($Benchmark){
    $lines=@(Select-String -LiteralPath $log -SimpleMatch 'ALPINE_BENCH tick=')
    $chase=@($shots | Where-Object {[double](($_.Trim() -split '\s+')[-1]) -eq 0})
    if(!$lines.Count -or $lines.Count -ne $chase.Count){throw "Incomplete benchmark, $log"}
    if($ForestStudy){
        $counts=@(Select-String -LiteralPath $log -SimpleMatch 'ALPINE_WORKLOAD tick=')
        if($counts.Count -ne $lines.Count){throw "Missing workload counters, $log"}
        $counts.Line | Set-Content -Encoding ascii "$result/workload.txt"
    }
    $lines.Line | Set-Content -Encoding ascii "$result/frames.txt"
    Write-Output $result
    return
}
if(@(Select-String -LiteralPath $log -SimpleMatch 'ALPINE_STUDY file=').Count -ne $shots.Count){throw "Incomplete capture, $log"}
for($i=0;$i -lt $shots.Count;$i++){
    for($j=0;$j -lt $Frames;$j++){
        $file=Get-Item -LiteralPath ('{0}\{1:D2}-{2:D3}.png' -f $folder,$i,$j)
        if($file.LastWriteTime -lt $start){throw "Stale image $file"}
        Copy-Item -LiteralPath $file.FullName -Destination $result
    }
}
Write-Output $result
