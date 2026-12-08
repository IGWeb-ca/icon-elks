# Boots the graphics disk on a headless ICONNET, runs gfxdemo and sketch on the
# workstation and saves screenshots (PNG) in -Out (default out\test):
#   demo-NN.png    gfxdemo, every 2 seconds
#   sketch-N.png   sketch, drawn with the trackball
#   console.png    the text console after both have quit
#   .\test-graphics.ps1 [-Disk ..\..\disks\release\LEXICON-ELKS-fileserver.img]
param(
    [string]$Disk = (Join-Path $PSScriptRoot '..\..\disks\release\LEXICON-ELKS-fileserver.img'),
    [string]$Out = (Join-Path $PSScriptRoot 'out\test'),
    [int]$Seconds = 48
)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path $Out).Path
$tools = Join-Path $PSScriptRoot '..\..\tools\icon-cli'
$cli = Join-Path $tools 'icon-cli.exe'
$ci  = Join-Path $tools 'icon-ci.exe'
$ppm2png = Join-Path $PSScriptRoot '..\..\os\iconbios\test\ppm2png.ps1'
$sock = Join-Path $env:TEMP ("icg-{0}.sock" -f $PID)
$work = Join-Path $env:TEMP ("icg-{0}.img" -f $PID)
Copy-Item $Disk $work                      # the emulator may write to its disk
function Save-Shot($name) {
    $p = Join-Path $Out "$name.ppm"
    & $ci --socket $sock screenshot 1 $p | Out-Null
    & $ppm2png $p (Join-Path $Out "$name.png") | Out-Null
    Remove-Item $p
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
    & $ci --socket $sock type 1 'root\r' | Out-Null
    & $ci --socket $sock idle 5 | Out-Null
    & $ci --socket $sock type 1 'echo console before graphics\r' | Out-Null
    & $ci --socket $sock idle 2 | Out-Null
    & $ci --socket $sock type 1 'gfxdemo 2\r' | Out-Null
    for ($s = 2; $s -le $Seconds; $s += 2) {
        & $ci --socket $sock idle 2 | Out-Null
        Save-Shot ('demo-{0:D2}' -f $s)
    }
    & $ci --socket $sock type 1 'q' | Out-Null          # gfxdemo, if still running
    & $ci --socket $sock idle 3 | Out-Null
    & $ci --socket $sock type 1 'sketch\r' | Out-Null
    & $ci --socket $sock idle 4 | Out-Null
    & $ci --socket $sock type 1 ' ' | Out-Null          # pen down
    & $ci --socket $sock idle 1 | Out-Null
    foreach ($m in @('60 0', '0 50', '-60 0', '0 -50', '30 25')) {
        & $ci --socket $sock mouse 1 ($m -split ' ')[0] ($m -split ' ')[1] | Out-Null
        & $ci --socket $sock idle 1 | Out-Null
    }
    & $ci --socket $sock type 1 '2' | Out-Null
    & $ci --socket $sock type 1 ' ' | Out-Null          # pen up
    & $ci --socket $sock idle 1 | Out-Null
    & $ci --socket $sock mouse 1 80 -60 | Out-Null
    & $ci --socket $sock idle 1 | Out-Null
    & $ci --socket $sock type 1 ' ' | Out-Null          # pen down, a diagonal in colour 2
    & $ci --socket $sock idle 1 | Out-Null
    & $ci --socket $sock mouse 1 -40 100 | Out-Null
    & $ci --socket $sock idle 1 | Out-Null
    Save-Shot 'sketch-1'
    & $ci --socket $sock type 1 'q' | Out-Null
    & $ci --socket $sock idle 3 | Out-Null
    & $ci --socket $sock type 1 'echo console after graphics\r' | Out-Null
    & $ci --socket $sock idle 3 | Out-Null
    Save-Shot 'console'
    & $ci --socket $sock screen 1 | Out-File -Encoding utf8 (Join-Path $Out 'screen.txt')
    & $ci --socket $sock quit | Out-Null
} finally {
    Start-Sleep -Milliseconds 500
    if (-not $srv.HasExited) { Stop-Process $srv -Force }
    Remove-Item $work -ErrorAction SilentlyContinue
}
