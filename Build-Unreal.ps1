[CmdletBinding()]
param([string]$EngineRoot = 'E:\Epic Games\UE_5.9', [switch]$Run, [switch]$Smoke, [switch]$Demo, [switch]$Procedural,
    [ValidateSet('Sonnenjoch','Saslong','SaslongSprint','Stelvio','Beaver26','Streif','Lauberhorn','LauberhornKurz','Saslong24','Stelvio24','Streif25','Beaver25','LaVolata','LaVolata1',
        'SC16Gro','SC16Bor','SC16Bcr','SC16Kiz','SC16Wen','SC16Gar','SC16Mor','SC16Soc','SC16Schl','SC16Vdi')]
    [string]$Piste='Sonnenjoch', [switch]$SC16TrackOnly, [switch]$SC16ImpactTest,
    [ValidateSet('Auto','Legacy','Modern')][string]$RacingMode='Auto',
    [ValidateSet('Classic','Sport','Woman','Alpin')][string]$Rider='Classic',
    [ValidatePattern('^[0-9]{1,3}-[0-9]{1,3}-[0-9]{1,3}$')][string]$SkiSetup,
    [ValidateSet('Sun','Ice','Snow','ExtremeIce')][string]$Weather='Sun', [switch]$Technique)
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
if($Technique){
    if($RacingMode -ne 'Modern' -or $Piste -like 'SC16*' -or $Piste -eq 'Sonnenjoch' -or $SkiSetup -or $Weather -ne 'Sun'){
        throw 'Technique requires a Modern training layout, default skis and Sun.'
    }
    $referenceKey=if($Piste -eq 'Stelvio'){'Stelvio-geo2'}else{$Piste}
    foreach($line in 'late','cut-press'){
        if(!(Test-Path -LiteralPath "$PSScriptRoot\Saved\Test\$referenceKey-$line-sc8.run")){
            throw "Missing $referenceKey-$line-sc8.run. Run Tools\PhysicsTest.ps1 first."
        }
    }
    $skiOptions+=' -AlpinTechnique -AlpinGroundInfo'
}
if($Procedural -and $Piste -like 'SC16*'){throw 'Procedural scenery requires a built-in Modern course.'}
$sourceOnly = $Procedural -or ($Piste -notlike 'SC16*' -and !(Test-Path "$PSScriptRoot\Content\AlpinKit") -and
    !(Test-Path "$PSScriptRoot\Content\SC16World2027"))
function Install-RemasterRider([string]$variant){
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $checksums=@{
        Classic='5d1d36a16d7a2dea8ce00bed993d37525a7cb05e5e9a09c3db4c1f4c5d0b3e8f'
        Normals='a508fc99c9a47a8abff3047bee33e9afbb903ce91b6d9d056fdc78a47ff03b52'
        Shared='65ab0857189b74a1871225333099cae9180f879d12828651b48b4175d3ca743e'
        Skin='738861ba211e7e6067b33fe1d9f6f4d94543e3db9edea7219b08ae0a4c2f793e'
        Sport='480ab18c652ea2b5613666c59aca677f2cf02315cdd747abaaf7cafc24a4f416'
        Woman='78e2aa20ed18cb71e04436811a6497ca642920bff9b421f07e8f61332916b1e9'
    }
    $content=[IO.Path]::GetFullPath("$PSScriptRoot\Content\")
    $packs=if($variant -eq 'Skin'){'Skin'}else{
        'Shared','Normals','Skin',$variant
        # The in-game Modern editor can change outfits and rigs without restarting.
        if($RacingMode -eq 'Modern'){
            foreach($other in 'Classic','Sport','Woman'){
                if($other -ne $variant -and (Test-Path -LiteralPath "$PSScriptRoot\Remaster2027\$other.zip")){$other}
            }
        }
    }
    foreach($pack in $packs){
        $path="$PSScriptRoot\Remaster2027\$pack.zip"
        if((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $checksums[$pack]){
            throw "Unexpected SHA256 for $pack.zip. Restore the archive from this checkout."
        }
        $zip=[IO.Compression.ZipFile]::OpenRead($path)
        try {
            foreach($entry in $zip.Entries){
                $dest=[IO.Path]::GetFullPath([IO.Path]::Combine($content,$entry.FullName))
                if(!$dest.StartsWith($content,[StringComparison]::OrdinalIgnoreCase) -or $dest -notlike '*.uasset'){
                    throw "Invalid asset path: $($entry.FullName)"
                }
                # Local reimports take precedence over the distributed packages.
                if([IO.File]::Exists($dest)){continue}
                [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest))
                [IO.Compression.ZipFileExtensions]::ExtractToFile($entry,$dest,$false)
            }
        }finally{$zip.Dispose()}
    }
}
# A full local install already has the rider. Only add the optional face materials.
if(!$sourceOnly -and $RacingMode -eq 'Modern' -and $Rider -ne 'Alpin' -and
   (Test-Path -LiteralPath "$PSScriptRoot\Content\SC16Rider\Remaster2027\Textures") -and
   (Test-Path -LiteralPath "$PSScriptRoot\Remaster2027\Skin.zip")){
    Install-RemasterRider 'Skin'
}
if($sourceOnly){
    $model=@{Classic='SC16Rider';Sport='SC16Sport';Woman='SC16Woman'}[$Rider]
    if($model -and (Test-Path -LiteralPath "$PSScriptRoot\Remaster2027")){
        Install-RemasterRider $Rider
    }
    if($model -and (Test-Path -LiteralPath "$PSScriptRoot\Content\SC16Rider\$model\SkeletalMeshes\$model.uasset")){
        foreach($asset in 'SC16Equipment\Skis\SM_SkiSC16\StaticMeshes\SM_SkiSC16.uasset',
                          'SC16Equipment\Poles\SM_PoleSC16\StaticMeshes\SM_PoleSC16.uasset'){
            if(!(Test-Path -LiteralPath "$PSScriptRoot\Content\$asset")){throw "Missing remaster equipment: $asset"}
        }
        Write-Output "Using procedural scenery with Remaster 2027 ($Rider)."
        $skiOptions+=' -AlpinRemaster'
    }else{
        Write-Output 'Using procedural scenery and fallback rider (no matching remaster installed).'
    }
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
        $name=if($Piste -eq 'Sonnenjoch'){'sonnenjoch-sc8'}else{$Piste}
        if($proc.ExitCode -ne 0 -or !(Select-String -Path $log -Pattern "ALPIN_SMOKE_OK .*course=$name\s*$" -Quiet)){throw "Smoke failed. ExitCode $($proc.ExitCode), see $log"}
        if(!(Select-String -Path $log -SimpleMatch "ALPIN_MODE $RacingMode " -Quiet)){throw "Mode mismatch, see $log"}
        if($Technique -and (!(Select-String -Path $log -SimpleMatch 'ALPIN_TECHNIQUE_OK ' -Quiet) -or
            !(Select-String -Path $log -SimpleMatch 'ALPIN_REVIEW_OK ' -Quiet) -or
            !(Select-String -Path $log -SimpleMatch 'ALPIN_PHYSICS SC8 hz=100 ski=33-33-34 weather=0 ' -Quiet))){
            throw "Technique test failed, see $log"
        }
        if($sourceOnly -and !(Select-String -Path $log -SimpleMatch 'ALPIN_PROCEDURAL_OK ' -Quiet)){throw "Procedural check failed, see $log"}
        if($sourceOnly -and $model -and $skiOptions.Contains(' -AlpinRemaster') -and
            !(Select-String -Path $log -SimpleMatch "model=$model slots=13" -Quiet)){throw "Rider mismatch, see $log"}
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
