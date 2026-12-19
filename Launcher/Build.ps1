[CmdletBinding()]
param([switch]$Check,[switch]$Smoke)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$framework=Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319'
$wpf=Join-Path $framework 'WPF'
$exe=Join-Path $root 'Ski Downhill Legends.exe'
$flags=@('/nologo','/optimize+',"/win32icon:$PSScriptRoot\Alpine.ico",
    "/resource:$PSScriptRoot\Menu.xaml,Menu.xaml","/resource:$PSScriptRoot\Downhill.png,Downhill.png",
    "/r:$framework\System.Security.dll","/r:$wpf\WindowsBase.dll","/r:$wpf\PresentationFramework.dll","/r:$wpf\PresentationCore.dll","/r:$framework\System.Xaml.dll")
if($Check -or $Smoke){
    $preview=Join-Path $root 'Saved\Menu'
    [void][IO.Directory]::CreateDirectory($preview)
    $flags+='/target:exe','/main:MenuCheck',"$PSScriptRoot\Check.cs"
    $exe=Join-Path $root 'MenuCheck.exe'
} else {$flags+='/target:winexe'}
& "$framework\csc.exe" "/out:$exe" @flags "$PSScriptRoot\Menu.cs" "$PSScriptRoot\Cup.cs"
if($LASTEXITCODE -ne 0){throw "csc.exe ExitCode $LASTEXITCODE"}
if($Check -or $Smoke){
    try{
        if($Smoke){& $exe -Smoke}else{& $exe}
        if($LASTEXITCODE -ne 0){throw "MenuCheck ExitCode $LASTEXITCODE"}
    } finally {Remove-Item -LiteralPath $exe}
} else {Write-Output $exe}
