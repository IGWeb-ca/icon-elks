# Boots the graphics disk on a headless ICONNET, runs gfxdemo and sketch on the
# workstation and saves screenshots (PNG) in -Out (default out\test):
#   demo-NN.png    gfxdemo, every 2 seconds
#   sketch-N.png   sketch, drawn with the trackball
#   console.png    the text console after both have quit
# -Icon2 makes the workstation an ICON2 (node 24), which also shows the
# 16-colour modes; -Napview adds napview's pictures (napview-N.png).
# -Standalone runs them on an ICON2 on its own (node 1, no fileserver), from
# its own hard disk: give it ICON2-ELKS-standalone.img.
#   .\test-graphics.ps1 [-Disk ..\..\disks\release\LEXICON-ELKS-fileserver.img] [-Icon2] [-Napview]
#   .\test-graphics.ps1 -Standalone -Napview -Disk ..\..\disks\release\ICON2-ELKS-standalone.img
param(
    [string]$Disk = (Join-Path $PSScriptRoot '..\..\disks\release\LEXICON-ELKS-fileserver.img'),
    [string]$Out = (Join-Path $PSScriptRoot 'out\test'),
    [int]$Seconds = 0,
    [switch]$Icon2,
    [switch]$Standalone,
    [switch]$Napview
)
if ($Standalone) { $Icon2 = $true }
if (-not $Seconds) { $Seconds = if ($Icon2) { 64 } else { 48 } }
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
# the workstation: an ICON in slot 1, or ICON2 0
function Ws-Type([string]$t) { if ($Icon2) { & $ci --socket $sock icon2-type 0 $t } else { & $ci --socket $sock type 1 $t } }
function Ws-Mouse($dx, $dy) { if ($Icon2) { & $ci --socket $sock icon2-mouse 0 $dx $dy } else { & $ci --socket $sock mouse 1 $dx $dy } }
function Save-Shot($name) {
    $p = Join-Path $Out "$name.ppm"
    if ($Icon2) { & $ci --socket $sock icon2-screenshot 0 $p | Out-Null } else { & $ci --socket $sock screenshot 1 $p | Out-Null }
    & $ppm2png $p (Join-Path $Out "$name.png") | Out-Null
    Remove-Item $p
}
$sargs = @('serve', '--socket', $sock)
if (-not $Standalone) { $sargs += @('--workstations', '1', '--hd', $work) }
$srv = Start-Process $cli -ArgumentList $sargs -PassThru -WindowStyle Hidden
try {
    for ($i = 0; $i -lt 50 -and -not (Test-Path $sock); $i++) { Start-Sleep -Milliseconds 200 }
    if ($Standalone) {
        & $ci --socket $sock icon2 0 on 1 disk $work | Out-Null
        & $ci --socket $sock idle 100 | Out-Null
    } else {
        & $ci --socket $sock power 0 --no-wait | Out-Null
        & $ci --socket $sock idle 100 | Out-Null
        & $ci --socket $sock type 0 'root\r' | Out-Null
        if ($Icon2) { & $ci --socket $sock icon2 0 on 24 | Out-Null } else { & $ci --socket $sock power 1 --no-wait | Out-Null }
        & $ci --socket $sock idle 90 | Out-Null
    }
    Ws-Type 'root\r' | Out-Null
    & $ci --socket $sock idle 5 | Out-Null
    Ws-Type 'echo console before graphics\r' | Out-Null
    & $ci --socket $sock idle 2 | Out-Null
    Ws-Type 'gfxdemo 2\r' | Out-Null
    for ($s = 2; $s -le $Seconds; $s += 2) {
        & $ci --socket $sock idle 2 | Out-Null
        Save-Shot ('demo-{0:D2}' -f $s)
    }
    & $ci --socket $sock idle 3 | Out-Null
    Ws-Type 'sketch\r' | Out-Null
    & $ci --socket $sock idle 4 | Out-Null
    Ws-Type ' ' | Out-Null          # pen down
    & $ci --socket $sock idle 1 | Out-Null
    foreach ($m in @('60 0', '0 50', '-60 0', '0 -50', '30 25')) {
        Ws-Mouse ($m -split ' ')[0] ($m -split ' ')[1] | Out-Null
        & $ci --socket $sock idle 1 | Out-Null
    }
    Ws-Type '2' | Out-Null
    Ws-Type ' ' | Out-Null          # pen up
    & $ci --socket $sock idle 1 | Out-Null
    Ws-Mouse 80 -60 | Out-Null
    & $ci --socket $sock idle 1 | Out-Null
    Ws-Type ' ' | Out-Null          # pen down, a diagonal in colour 2
    & $ci --socket $sock idle 1 | Out-Null
    Ws-Mouse -40 100 | Out-Null
    & $ci --socket $sock idle 1 | Out-Null
    Save-Shot 'sketch-1'
    Ws-Type 'q' | Out-Null
    & $ci --socket $sock idle 3 | Out-Null
    if ($Napview) {
        Ws-Type 'napview -s 1\r' | Out-Null
        for ($n = 1; $n -le 4; $n++) {
            & $ci --socket $sock idle 25 | Out-Null
            Save-Shot "napview-$n"
        }
        Ws-Type 'q' | Out-Null
        & $ci --socket $sock idle 3 | Out-Null
    }
    Ws-Type 'echo console after graphics\r' | Out-Null
    & $ci --socket $sock idle 3 | Out-Null
    Save-Shot 'console'
    if ($Icon2) { & $ci --socket $sock icon2-screen 0 | Out-File -Encoding utf8 (Join-Path $Out 'screen.txt') } else { & $ci --socket $sock screen 1 | Out-File -Encoding utf8 (Join-Path $Out 'screen.txt') }
    & $ci --socket $sock quit | Out-Null
} finally {
    Start-Sleep -Milliseconds 500
    if (-not $srv.HasExited) { Stop-Process $srv -Force }
    Remove-Item $work -ErrorAction SilentlyContinue
}
