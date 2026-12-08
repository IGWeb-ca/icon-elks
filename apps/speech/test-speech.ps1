# Boots the speech disk on a headless ICONNET, runs `say` on the workstation
# and saves what the speech chip said, one WAV per phrase (tts-N.wav), plus the
# screen and transcript, in -Out (default out\test). -Cmd runs commands first.
#   .\test-speech.ps1 [-Disk ..\..\disks\release\LEXICON-ELKS-fileserver.img] [-Say 'hello there','Zed']
param(
    [string]$Disk = (Join-Path $PSScriptRoot '..\..\disks\release\LEXICON-ELKS-fileserver.img'),
    [string[]]$Say = @('Hello, I am an ICON computer from Ontario.', 'The quick brown fox jumps over the lazy dog.'),
    [string]$Out = (Join-Path $PSScriptRoot 'out\test'),
    [int]$Wait = 20,
    [string[]]$Cmd = @('say -p colour zebra ontario knight')
)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force $Out | Out-Null
$tools = Join-Path $PSScriptRoot '..\..\tools\icon-cli'
$cli = Join-Path $tools 'icon-cli.exe'
$ci  = Join-Path $tools 'icon-ci.exe'
$sock = Join-Path $env:TEMP ("icn-{0}.sock" -f $PID)
$srv = Start-Process $cli -ArgumentList 'serve','--socket',$sock,'--workstations','1','--hd',(Resolve-Path $Disk) `
    -PassThru -WindowStyle Hidden
try {
    for ($i = 0; $i -lt 50 -and -not (Test-Path $sock); $i++) { Start-Sleep -Milliseconds 200 }
    & $ci --socket $sock power 0 --no-wait | Out-Null
    & $ci --socket $sock idle 100 | Out-Null
    & $ci --socket $sock type 0 'root\r' | Out-Null
    & $ci --socket $sock power 1 --no-wait | Out-Null
    & $ci --socket $sock idle 90 | Out-Null
    & $ci --socket $sock type 1 'root\r' | Out-Null
    & $ci --socket $sock idle 5 | Out-Null
    foreach ($c in $Cmd) {
        & $ci --socket $sock type 1 ($c + '\r') | Out-Null
        & $ci --socket $sock idle 8 | Out-Null
    }
    $n = 0
    foreach ($s in $Say) {
        $n++
        # the emulator keeps only the last 4-8 s of speech: collect it in 3 s pieces
        $tmp = Join-Path $env:TEMP ("icsp-{0}.wav" -f $PID)
        & $ci --socket $sock speech-wav 1 $tmp | Out-Null
        & $ci --socket $sock type 1 ("say $s" + '\r') | Out-Null
        $pcm = New-Object System.Collections.Generic.List[byte]
        for ($k = 0; $k -lt [Math]::Ceiling($Wait / 3); $k++) {
            & $ci --socket $sock idle 3 | Out-Null
            & $ci --socket $sock speech-wav 1 $tmp | Out-Null
            $b = [IO.File]::ReadAllBytes($tmp)
            $pcm.AddRange([byte[]]$b[44..($b.Length - 1)])
        }
        $wav = Join-Path $Out ("tts-{0}.wav" -f $n)
        $h = [IO.File]::ReadAllBytes($tmp)[0..43]
        [BitConverter]::GetBytes([uint32](36 + $pcm.Count)).CopyTo($h, 4)
        [BitConverter]::GetBytes([uint32]$pcm.Count).CopyTo($h, 40)
        [IO.File]::WriteAllBytes($wav, [byte[]]($h + $pcm.ToArray()))
        Remove-Item $tmp
        "$wav : say $s"
    }
    & $ci --socket $sock screen 1 | Out-File -Encoding utf8 (Join-Path $Out 'screen.txt')
    & $ci --socket $sock transcript 1 | Out-File -Encoding utf8 (Join-Path $Out 'transcript.txt')
    & $ci --socket $sock quit | Out-Null
} finally {
    Start-Sleep -Milliseconds 500
    if (-not $srv.HasExited) { Stop-Process $srv -Force }
}
