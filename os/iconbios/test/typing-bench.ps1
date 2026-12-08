# Measures typing throughput: boots a disk, logs in, types a long line and
# counts emulated seconds until all of it has been echoed on the screen.
#   .\typing-bench.ps1 [-Disk ..\..\..\disks\work\elks-icon.img] [-Chars 120]
param(
    [string]$Disk = (Join-Path $PSScriptRoot '..\..\..\disks\work\elks-icon.img'),
    [int]$Chars = 120,
    [int]$Wait = 100
)
$ErrorActionPreference = 'Stop'
$tools = Join-Path $PSScriptRoot '..\..\..\tools\icon-cli'
$cli = Join-Path $tools 'icon-cli.exe'
$ci  = Join-Path $tools 'icon-ci.exe'
$sock = Join-Path $env:TEMP ("icb-{0}.sock" -f $PID)
$srv = Start-Process $cli -ArgumentList 'serve','--socket',$sock,'--hd',(Resolve-Path $Disk) -PassThru -WindowStyle Hidden
try {
    for ($i = 0; $i -lt 50 -and -not (Test-Path $sock); $i++) { Start-Sleep -Milliseconds 200 }
    & $ci --socket $sock power 0 --no-wait | Out-Null
    & $ci --socket $sock idle $Wait | Out-Null
    & $ci --socket $sock type 0 'root\r' | Out-Null
    & $ci --socket $sock idle 3 | Out-Null
    $marker = 'qwertyuiopasdfghjklzxcvbnm'
    $text = ''
    while ($text.Length -lt $Chars) { $text += $marker }
    $text = $text.Substring(0, $Chars - 1) + 'Z'
    $sw = 0.0
    & $ci --socket $sock type 0 $text | Out-Null
    for ($t = 0.25; $t -le 60; $t += 0.25) {
        & $ci --socket $sock idle 0.25 | Out-Null
        $scr = (& $ci --socket $sock screen 0) -join ''
        if ($scr.Contains('Z')) { $sw = $t; break }
    }
    "typed $Chars characters; all echoed after $sw s of emulated time (0 = not within 60 s)"
    if ($sw -gt 0) { "{0:N1} characters per second" -f ($Chars / $sw) }
    & $ci --socket $sock quit | Out-Null
} finally {
    Start-Sleep -Milliseconds 500
    if (-not $srv.HasExited) { Stop-Process $srv -Force }
}
