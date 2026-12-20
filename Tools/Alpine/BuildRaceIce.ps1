param([string]$EngineRoot='E:\Epic Games\UE_5.9',[switch]$DyeOnly)
# Create a derived local material. Never edit the original race surface in place.
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot\..\..").Path
$lab="$root\Saved\RaceIce\$([guid]::NewGuid().ToString('N'))\KitLab"
New-Item -ItemType Directory -Force $lab | Out-Null
'{"FileVersion":3,"Plugins":[{"Name":"PythonScriptPlugin","Enabled":true},{"Name":"EditorScriptingUtilities","Enabled":true},{"Name":"Fab","Enabled":false},{"Name":"Bridge","Enabled":false}]}' | Set-Content -Encoding ascii "$lab\KitLab.uproject"
foreach($dir in 'SC16World2027\Piste\Textures','Alpine\FreeKit\Snow02'){
    New-Item -ItemType Directory -Force "$lab\Content\$dir" | Out-Null
    Copy-Item "$root\Content\$dir\*.uasset" -Destination "$lab\Content\$dir"
}
Copy-Item -LiteralPath "$root\Content\Alpine\FreeKit\M_BankedRace.uasset" -Destination "$lab\Content\Alpine\FreeKit"
$editor="$EngineRoot\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$log="$lab\build.log"
$argsUE="`"$lab\KitLab.uproject`" -run=pythonscript -script=`"$PSScriptRoot\build_race_ice.py`" -nullrhi -unattended -NoSound -nosplash -nop4 -NoLiveCoding -NoAnalytics -Multiprocess -abslog=`"$log`""
$proc=Start-Process -FilePath $editor -ArgumentList $argsUE -PassThru -WindowStyle Hidden
if(!$proc.WaitForExit(300000)){throw "Timeout PID $($proc.Id), $log"}
if($proc.ExitCode -ne 0 -or !(Select-String -Path $log -Pattern 'ALPINE_DYE_READY' -SimpleMatch -Quiet)){
    throw "ExitCode $($proc.ExitCode), $log"
}
$names=if($DyeOnly){'M_GuidedRace'}else{'M_PolishedRace','M_GuidedRace'}
foreach($name in $names){
    $asset="Content\Alpine\FreeKit\$name.uasset"
    if(Test-Path -LiteralPath "$root\$asset"){Copy-Item -LiteralPath "$root\$asset" -Destination "$lab\previous-$name.uasset"}
    $limit=(Get-Date).AddMinutes(3)
    while($true){
        try{
            Copy-Item -LiteralPath "$lab\$asset" -Destination "$root\$asset"
            break
        }catch [System.IO.IOException]{
            if((Get-Date) -ge $limit){throw}
            Start-Sleep -Seconds 3
        }
    }
    Write-Output "$root\$asset"
}
