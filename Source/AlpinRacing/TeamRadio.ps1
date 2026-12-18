# Generate short German calls locally once. No speech service or microphone.
$dir=Join-Path $PSScriptRoot '..\..\Saved\TeamRadio'
$calls=@{
    Lead='Zwischenzeit. Du liegst vorne.'
    Chase='Zwischenzeit. Du liegst hinten.'
    Even='Zwischenzeit. Zeitgleich.'
    Gain='Du hast in diesem Abschnitt Zeit gutgemacht.'
    Loss='Hier hast du Zeit verloren.'
    Clear='Zwischenzeit erreicht.'
}
try {
    $missing=@($calls.Keys | Where-Object {!(Test-Path -LiteralPath (Join-Path $dir "$_.pcm"))})
    if(!$missing.Count){return}
    Add-Type -AssemblyName System.Speech
    $voice=New-Object System.Speech.Synthesis.SpeechSynthesizer
    $de=$voice.GetInstalledVoices() | Where-Object {$_.Enabled -and $_.VoiceInfo.Culture.Name -like 'de-*'} | Select-Object -First 1
    if(!$de){return}
    $voice.SelectVoice($de.VoiceInfo.Name)
    $voice.Rate=2
    $format=[System.Speech.AudioFormat.SpeechAudioFormatInfo]::new(22050,16,1)
    [void][IO.Directory]::CreateDirectory($dir)
    foreach($key in $missing){
        $buffer=New-Object IO.MemoryStream
        $voice.SetOutputToAudioStream($buffer,$format)
        $voice.Speak($calls[$key])
        $voice.SetOutputToNull()
        [IO.File]::WriteAllBytes((Join-Path $dir "$key.pcm"),$buffer.ToArray())
        $buffer.Dispose()
    }
} catch {Write-Warning "Team radio text only. $_"} finally {if($voice){$voice.Dispose()}}
