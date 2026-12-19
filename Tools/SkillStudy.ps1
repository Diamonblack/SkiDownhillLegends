[CmdletBinding()]
param()
$ErrorActionPreference='Stop'
$priorPath=$env:Path
Push-Location (Join-Path $PSScriptRoot '..')
try {
    $selection=Get-Content 'Config\Rennfokus.json' -Raw -Encoding UTF8 | ConvertFrom-Json
    $key=[string]$selection.course
    if($selection.mode -ne 'Modern' -or $key -cnotmatch '^[A-Za-z0-9]+$'){throw 'Invalid Modern course'}
    New-Item 'Saved\Test' -ItemType Directory -Force | Out-Null
    $dev=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat'
    if(!(Test-Path -LiteralPath $dev)){throw "Missing $dev"}
    # Leave room for the toolchain paths within cmd.exe's line limit.
    $env:Path="$env:SystemRoot\System32;$env:SystemRoot;$env:SystemRoot\System32\WindowsPowerShell\v1.0"
    & $env:ComSpec /d /c ('call "'+$dev+'" -arch=x64 -host_arch=x64 -no_logo && cl /nologo /std:c++20 /utf-8 /EHsc /O2 /W4 /fp:precise /I Source\AlpinRacing\Core Tools\SkillStudy.cpp /FoSaved\Test\SkillStudy.obj /Fe:Saved\Test\SkillStudy.exe')
    if($LASTEXITCODE -ne 0){throw "SkillStudy build ExitCode $LASTEXITCODE"}
    & .\Saved\Test\SkillStudy.exe $key
    if($LASTEXITCODE -ne 0){throw "SkillStudy ExitCode $LASTEXITCODE"}
} finally {$env:Path=$priorPath;Pop-Location}
