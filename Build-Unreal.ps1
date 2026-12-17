[CmdletBinding()]
param([string]$EngineRoot = 'E:\Epic Games\UE_5.9', [switch]$Run, [switch]$Smoke, [switch]$Demo,
    [ValidateSet('Sonnenjoch','Saslong','SaslongSprint','Stelvio','Beaver26','Streif','Lauberhorn','LauberhornKurz','Saslong24','Stelvio24','Streif25','Beaver25','LaVolata','LaVolata1')]
    [string]$Piste='Sonnenjoch',
    [ValidateSet('Classic','Sport','Woman','Alpin')][string]$Rider='Classic')
$ErrorActionPreference='Stop'
$project = Join-Path $PSScriptRoot 'AlpinRacing.uproject'
$build = Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat'
$editor = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor.exe'
if(!(Test-Path -LiteralPath $build) -or !(Test-Path -LiteralPath $editor)){throw "Unreal Engine 5.9 fehlt unter $EngineRoot"}
Push-Location $PSScriptRoot
try {
    & $build AlpinRacingEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReloadFromIDE -NoUBA -NoUbaLocal -MaxParallelActions=1
    if($LASTEXITCODE -ne 0){throw "UnrealBuildTool ExitCode $LASTEXITCODE"}
    if($Smoke){
        $log = Join-Path $PSScriptRoot 'Saved\Logs\AlpinSmoke.log'
        $cmd = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
        $proc=Start-Process -FilePath $cmd -ArgumentList ('"'+$project+'" /Engine/Maps/Entry -game -nullrhi -NoSound -unattended -NoSplash -NoLiveCoding -NoP4 -NoAnalytics -AlpinSmoke -Piste='+$Piste+' -Rider='+$Rider+' -abslog="'+$log+'"') -PassThru -WindowStyle Hidden
        if(!$proc.WaitForExit(240000)){$proc.Kill(); throw "Unreal smoke timeout, see $log"}
        $name=if($Piste -eq 'Sonnenjoch'){'sonnenjoch-1'}else{$Piste}
        if($proc.ExitCode -ne 0 -or !(Select-String -Path $log -Pattern "ALPIN_SMOKE_OK .*course=$name\s*$" -Quiet)){throw "Smoke failed. ExitCode $($proc.ExitCode), see $log"}
        Write-Output 'ALPIN_SMOKE_OK'
    }
    if($Run -or $Demo){
        $extra=if($Demo){' -AlpinDemo'}else{''}
        $p=Start-Process -FilePath $editor -ArgumentList ('"'+$project+'" /Engine/Maps/Entry -game -windowed -ResX=1600 -ResY=900 -NoSplash -NoLiveCoding -Piste='+$Piste+' -Rider='+$Rider+$extra) -PassThru -WindowStyle Normal
        Write-Output "Unreal game PID $($p.Id)"
    }
} finally {Pop-Location}
