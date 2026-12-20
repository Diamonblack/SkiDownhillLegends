[CmdletBinding()]
param(
    [ValidatePattern('^[a-zA-Z0-9_-]{1,32}$')][string]$Person = "P01",
    [ValidateSet('Gamepad','Tastatur')][string]$Device = "Gamepad",
    [string]$Csv = "Saved/StelvioReview/new/ref.csv",
    [string]$Output = "Saved/StelvioFahrprobe",
    [switch]$Start
)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../..").Path
$focus=Get-Content "$root/Config/Rennfokus.json" -Raw | ConvertFrom-Json
if($focus.mode -ne 'Modern' -or $focus.course -ne 'Stelvio'){throw 'Wrong focus'}
function Resolve-TestFile([string]$Path) {
    if([IO.Path]::IsPathRooted($Path)){return $Path}
    return Join-Path $root $Path
}
$dest=Resolve-TestFile $Output
New-Item -ItemType Directory -Force $dest | Out-Null
$out=Join-Path $dest ("{0}-{1}.csv" -f $Person,(Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
$replay=Resolve-TestFile $Csv
$rows=if(Test-Path -LiteralPath $replay){Import-Csv -LiteralPath $replay}
$sections=@(
    @{name='Wald';start=1500;end=2900;video='Paris 00:07,32 / 00:16,16';check='Waldschatten und Tore im Wechsel, kurze Ruckler'},
    @{name='SanPietro_approach';start=6900;end=7589;video='Paris 00:57';check='Sicht auf die Kante und Einlenkpunkt'},
    @{name='SanPietro_landing';start=7590;end=7820;video='Ravelli 02:05,5';check='Flug, Landeton, Vibration und Reserve vor Tor 28'},
    @{name='Netze';start=9300;end=10000;video='Paris 01:08,16';check='Seitliche Orientierung, Torgeraeusch und Abstand'}
)
$summary=foreach($s in $sections){
    $part=@($rows | Where-Object {$_ -and [int]$_.tick -ge $s.start -and [int]$_.tick -le $s.end})
    $v=@($part|ForEach-Object {[double]$_.speed_kmh}|Sort-Object)
    $median=$null
    if($v.Count){
        $lo=[int][Math]::Floor(($v.Count-1)/2)
        $hi=[int][Math]::Floor($v.Count/2)
        $median=[Math]::Round(($v[$lo]+$v[$hi])/2,2)
    }
    [pscustomobject]@{
        person=$Person;device=$Device;section=$s.name;check=$s.check;video=$s.video
        ref_tick_start=$s.start;ref_tick_end=$s.end;ref_samples=$part.Count
        ref_median_kmh=$median
        human_time_s='';human_errors='';human_dnf='';human_rating_1_to_5='';human_notes=''
    }
}
$summary|Export-Csv -NoTypeInformation -Encoding utf8 -Delimiter ';' -LiteralPath $out -NoClobber
Write-Output "Protokoll $out"
Write-Output "ref_* stammt aus dem Referenzlauf. human_* nach eigener Fahrt ausfuellen. Bewertung 1 schlecht bis 5 sehr gut."
if($Start){
    & "$root/Build-Unreal.ps1" -Piste Stelvio -RacingMode Modern -Rider Classic -Run
}
