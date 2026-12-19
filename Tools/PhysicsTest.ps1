[CmdletBinding()]
param([switch]$Demo,[switch]$Smoke)
$ErrorActionPreference='Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    $focus=Get-Content -LiteralPath 'Config\Rennfokus.json' -Raw -Encoding UTF8 | ConvertFrom-Json
    $course=[string]$focus.course
    if($focus.mode -ne 'Modern' -or $course -cnotmatch '^[A-Za-z0-9]+$'){throw 'Invalid Modern course in Config\Rennfokus.json'}
    & .\Tools\Build.cmd --physics $course
    if($LASTEXITCODE -ne 0){throw "Physics test ExitCode $LASTEXITCODE"}
    & .\Tools\JumpAudit.cmd $course
    if($LASTEXITCODE -ne 0){throw "Jump audit ExitCode $LASTEXITCODE"}
    if($Demo -or $Smoke){
        & .\Build-Unreal.ps1 -RacingMode Modern -Piste $course -Technique -Demo:$Demo -Smoke:$Smoke
    }
} finally {Pop-Location}
