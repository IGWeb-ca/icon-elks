# Boots the release disks on a headless ICONNET, shows the sample NAPLPS
# pictures with napview on the workstation and saves screenshots (PNG) in
# -Out (default out\test):
#   NAME.png        each sample, 320 x 240 in four colours
#   NAME-hi.png     some in 640 x 240, two colours (napview -h)
#   pipe.png        a picture piped in: cat lake.nap | napview
#   console.png     the text console afterwards
#   .\test-naplps.ps1 [-Disk ..\..\disks\release\LEXICON-ELKS-fileserver.img] [-Draw 20]
param(
    [string]$Disk = (Join-Path $PSScriptRoot '..\..\disks\release\LEXICON-ELKS-fileserver.img'),
    [string]$Out = (Join-Path $PSScriptRoot 'out\test'),
    [int]$Draw = 20                     # seconds to let a picture draw
)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path $Out).Path
$tools = Join-Path $PSScriptRoot '..\..\tools\icon-cli'
$cli = Join-Path $tools 'icon-cli.exe'
$ci  = Join-Path $tools 'icon-ci.exe'
$ppm2png = Join-Path $PSScriptRoot '..\..\os\iconbios\test\ppm2png.ps1'
$sock = Join-Path $env:TEMP ("icn-{0}.sock" -f $PID)
$work = Join-Path $env:TEMP ("icn-{0}.img" -f $PID)
Copy-Item $Disk $work                      # the emulator may write to its disk
function Save-Shot($name) {
    $p = Join-Path $Out "$name.ppm"
    & $ci --socket $sock screenshot 1 $p | Out-Null
    & $ppm2png $p (Join-Path $Out "$name.png") | Out-Null
    Remove-Item $p
}
function Send($text, $secs) {
    & $ci --socket $sock type 1 $text | Out-Null
    & $ci --socket $sock idle $secs | Out-Null
}
$srv = Start-Process $cli -ArgumentList 'serve','--socket',$sock,'--workstations','1','--hd',$work `
    -PassThru -WindowStyle Hidden
try {
    for ($i = 0; $i -lt 50 -and -not (Test-Path $sock); $i++) { Start-Sleep -Milliseconds 200 }
    & $ci --socket $sock power 0 --no-wait | Out-Null
    & $ci --socket $sock idle 100 | Out-Null
    & $ci --socket $sock type 0 'root\r' | Out-Null
    & $ci --socket $sock power 1 --no-wait | Out-Null
    & $ci --socket $sock idle 90 | Out-Null
    Send 'root\r' 5
    Send 'ls -l /bin/napview /lib/naplps\r' 3
    $names = 'testcard', 'canada', 'lake', 'telidon'
    Send ('napview ' + (($names | ForEach-Object { "/lib/naplps/$_.nap" }) -join ' ') + '\r') $Draw
    foreach ($n in $names) {
        Save-Shot $n
        Send ' ' $Draw                  # next picture
    }
    Send 'napview -h /lib/naplps/testcard.nap /lib/naplps/telidon.nap\r' $Draw
    Save-Shot 'testcard-hi'
    Send ' ' $Draw
    Save-Shot 'telidon-hi'
    Send 'q' 3
    Send 'cat /lib/naplps/lake.nap | napview\r' $Draw
    Save-Shot 'pipe'
    Send 'q' 3
    Send 'napview\r' $Draw              # no file: the samples, until q
    Save-Shot 'demo'
    Send 'q' 3
    Send 'echo napview exit $?\r' 3
    Save-Shot 'console'
    & $ci --socket $sock screen 1 | Out-File -Encoding utf8 (Join-Path $Out 'screen.txt')
    & $ci --socket $sock quit | Out-Null
} finally {
    Start-Sleep -Milliseconds 500
    if (-not $srv.HasExited) { Stop-Process $srv -Force }
    Remove-Item $work -ErrorAction SilentlyContinue
}
