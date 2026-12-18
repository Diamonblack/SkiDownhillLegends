[CmdletBinding()]
param([string]$EngineRoot = 'E:\Epic Games\UE_5.9', [switch]$Run, [switch]$Smoke, [switch]$Demo, [switch]$Procedural,
    [ValidateSet('Sonnenjoch','Saslong','SaslongSprint','Stelvio','Beaver26','Streif','Lauberhorn','LauberhornKurz','Saslong24','Stelvio24','Streif25','Beaver25','LaVolata','LaVolata1',
        'SC16Gro','SC16Bor','SC16Bcr','SC16Kiz','SC16Wen','SC16Gar','SC16Mor','SC16Soc','SC16Schl','SC16Vdi')]
    [string]$Piste='Sonnenjoch', [switch]$SC16TrackOnly, [switch]$SC16ImpactTest,
    [ValidateSet('Auto','Legacy','Modern')][string]$RacingMode='Auto',
    [ValidateSet('Classic','Sport','Woman','Alpin')][string]$Rider='Classic',
    [ValidatePattern('^[0-9]{1,3}-[0-9]{1,3}-[0-9]{1,3}$')][string]$SkiSetup,
    [ValidateSet('Sun','Ice','Snow','ExtremeIce')][string]$Weather='Sun')
$ErrorActionPreference='Stop'
if(!$PSBoundParameters.ContainsKey('Piste')){
    if($RacingMode -eq 'Legacy'){$Piste='SC16Gro'}
    if($RacingMode -eq 'Modern'){$Piste='Saslong'}
}
if($RacingMode -eq 'Auto'){$RacingMode=if($Piste -like 'SC16*'){'Legacy'}else{'Modern'}}
if($RacingMode -eq 'Legacy' -and $Piste -notlike 'SC16*'){throw 'Legacy requires one of the ten SC16 tracks.'}
if($SC16ImpactTest -and ($RacingMode -ne 'Legacy' -or $SC16TrackOnly)){throw 'SC16ImpactTest requires Legacy with the full scene.'}
if($RacingMode -eq 'Legacy' -and $Rider -eq 'Alpin'){
    Write-Output 'Legacy uses the Classic rider. Alpin is available in Modern.'
    $Rider='Classic'
}
Write-Output "ALPIN_START mode=$RacingMode course=$Piste rider=$Rider"
$skiOptions=' -SkiWeather='+$Weather+' -RacingMode='+$RacingMode
if($Procedural -and $Piste -like 'SC16*'){throw 'Procedural scenery requires a built-in Modern course.'}
$sourceOnly = $Procedural -or ($Piste -notlike 'SC16*' -and !(Test-Path "$PSScriptRoot\Content\AlpinKit") -and
    !(Test-Path "$PSScriptRoot\Content\SC16Rider") -and !(Test-Path "$PSScriptRoot\Content\SC16Equipment"))
if($sourceOnly){
    Write-Output 'Using procedural scenery and rider (source checkout).'
    $skiOptions+=' -AlpinSourceOnly'
}
if($Piste -like 'SC16*' -and !(Test-Path "$PSScriptRoot\Saved\SC16Tracks\$Piste.bin") -and !(Test-Path "$PSScriptRoot\Tools\ImportSC16.py")){
    throw 'SC16 tracks require local content and tools. Use -RacingMode Modern -Piste Saslong for the source checkout.'
}
if($SkiSetup){
    if((($SkiSetup -split '-') | Measure-Object -Sum).Sum -gt 100){throw "SkiSetup: maximum 100 points"}
    $skiOptions+=' -SkiSetup='+$SkiSetup
}
$project = Join-Path $PSScriptRoot 'AlpinRacing.uproject'
$build = Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat'
$editor = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor.exe'
if(!(Test-Path -LiteralPath $build) -or !(Test-Path -LiteralPath $editor)){throw "Unreal Engine 5.9 fehlt unter $EngineRoot"}
Push-Location $PSScriptRoot
try {
    if($Piste -like 'SC16*'){
        $cache=Join-Path $PSScriptRoot "Saved\SC16Tracks\$Piste.bin"
        if(!(Test-Path -LiteralPath $cache)){
            & python -B "$PSScriptRoot\Tools\ImportSC16.py" --course $Piste.Substring(4)
            if($LASTEXITCODE -ne 0){throw "SC16 import ExitCode $LASTEXITCODE"}
        }
        $manifest=Get-Content -Raw -Encoding UTF8 -LiteralPath ([IO.Path]::ChangeExtension($cache,'.json')) | ConvertFrom-Json
        if($manifest.code -ne $Piste.Substring(4) -or (Get-FileHash -LiteralPath $cache).Hash -ne $manifest.sha256){
            throw "SC16 track verification failed. Run python Tools/ImportSC16.py --course $($Piste.Substring(4))"
        }
        if($RacingMode -eq 'Legacy'){
            if(!(Test-Path -LiteralPath 'C:\Games\Ski Challenge 16\Game_Data\Bundles\Skier.unity3d')){
                throw 'SC16 Legacy requires the local SC16 player data. Use Modern for the independent C++ mode.'
            }
            if(!(Test-Path -LiteralPath "$PSScriptRoot\Content\LegacySC16\SC16Rider\SC16Rider\SkeletalMeshes\SC16Rider.uasset")){
                throw 'Missing LegacySC16 content.'
            }
            & "$PSScriptRoot\Tools\SC16Reference\Run.ps1" -Mode compile
            $skiOptions+=' -SC16Native'
            if($SC16ImpactTest){$skiOptions+=' -SC16ImpactTest'}
        }
        if($SC16TrackOnly){
            $skiOptions+=' -SC16TrackOnly'
        }else{
            # Keep fine safety nets and tree atlases sharp from the first frame and after replay jumps.
            if($Run -or $Demo){$skiOptions+=' -NoTextureStreaming'}
            $scene=Join-Path $PSScriptRoot "Saved\SC16World\$Piste.world"
            $info=[IO.Path]::ChangeExtension($scene,'.json')
            if(!(Test-Path -LiteralPath $scene) -or !(Test-Path -LiteralPath $info)){
                & python -B "$PSScriptRoot\Tools\ImportSC16World.py" --course $Piste.Substring(4)
                if($LASTEXITCODE -ne 0){throw "SC16 scene import ExitCode $LASTEXITCODE"}
            }
            $data=Get-Content -Raw -Encoding UTF8 -LiteralPath $info | ConvertFrom-Json
            if($data.schema -ne 'SCWORLD3' -or $data.code -ne $Piste.Substring(4) -or
                (Get-FileHash -LiteralPath $scene).Hash -ne $data.sha256){
                throw "SC16 scene verification failed. Run python Tools/ImportSC16World.py --course $($Piste.Substring(4))"
            }
        }
    }
    & $build AlpinRacingEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReloadFromIDE -NoUBA -NoUbaLocal -MaxParallelActions=1
    if($LASTEXITCODE -ne 0){throw "UnrealBuildTool ExitCode $LASTEXITCODE"}
    if($Smoke){
        # Parallel workers can test the same course. Validate only this process's output.
        $logName="AlpinSmoke-$Piste-$RacingMode-$([guid]::NewGuid().ToString('N')).log"
        $log = Join-Path $PSScriptRoot "Saved\Logs\$logName"
        Write-Output "ALPIN_SMOKE_LOG $log"
        $cmd = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
        $proc=Start-Process -FilePath $cmd -ArgumentList ('"'+$project+'" /Engine/Maps/Entry -game -nullrhi -NoSound -unattended -NoSplash -NoLiveCoding -NoP4 -NoAnalytics -AlpinSmoke -Piste='+$Piste+' -Rider='+$Rider+$skiOptions+' -abslog="'+$log+'"') -PassThru -WindowStyle Hidden
        if(!$proc.WaitForExit(240000)){$proc.Kill(); throw "Unreal smoke timeout, see $log"}
        $name=if($Piste -eq 'Sonnenjoch'){'sonnenjoch-sc6'}else{$Piste}
        if($proc.ExitCode -ne 0 -or !(Select-String -Path $log -Pattern "ALPIN_SMOKE_OK .*course=$name\s*$" -Quiet)){throw "Smoke failed. ExitCode $($proc.ExitCode), see $log"}
        if(!(Select-String -Path $log -SimpleMatch "ALPIN_MODE $RacingMode " -Quiet)){throw "Mode mismatch, see $log"}
        if($sourceOnly -and !(Select-String -Path $log -SimpleMatch 'ALPIN_PROCEDURAL_OK ' -Quiet)){throw "Procedural check failed, see $log"}
        if($RacingMode -eq 'Legacy' -and !(Select-String -Path $log -SimpleMatch 'ALPIN_LEGACY_OK' -Quiet)){throw "Legacy check failed, see $log"}
        if($RacingMode -eq 'Modern' -and (Select-String -Path $log -Pattern 'ALPIN_SC16_SESSION|ALPIN_LEGACY integrator' -Quiet)){throw "Unexpected SC16 worker, see $log"}
        Write-Output 'ALPIN_SMOKE_OK'
    }
    if($Run -or $Demo){
        & (Join-Path $PSScriptRoot 'Source\AlpinRacing\TeamRadio.ps1')
        $extra=if($Demo){' -AlpinDemo'}else{''}
        $p=Start-Process -FilePath $editor -ArgumentList ('"'+$project+'" /Engine/Maps/Entry -game -windowed -ResX=1600 -ResY=900 -NoSplash -NoLiveCoding -Piste='+$Piste+' -Rider='+$Rider+$skiOptions+$extra) -PassThru -WindowStyle Normal
        Write-Output "Unreal game PID $($p.Id)"
    }
} finally {Pop-Location}
