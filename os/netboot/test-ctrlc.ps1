# Checks Ctrl-C on the fileserver's console, with netbootd running: it must
# stop `sleep 500`, and afterwards the shell answers, netbootd still runs, and a
# workstation (or, with -Icon2, an ICON2) netboots and logs in.
#   .\test-ctrlc.ps1 [-Disk ..\..\disks\release\LEXICON-ELKS-fileserver.img] [-Icon2]
param(
    [string]$Disk = (Join-Path $PSScriptRoot '..\..\disks\release\LEXICON-ELKS-fileserver.img'),
    [ValidateSet(512, 1024)] [int]$RamKb = 512,
    [switch]$Icon2,
    [switch]$NoWorkstation
)
$ErrorActionPreference = 'Stop'
$tools = Join-Path $PSScriptRoot '..\..\tools\icon-cli'
$cli = Join-Path $tools 'icon-cli.exe'
$ci  = Join-Path $tools 'icon-ci.exe'
$sock = Join-Path $env:TEMP ("icc-{0}.sock" -f $PID)
Remove-Item $sock -ErrorAction SilentlyContinue
$srv = Start-Process $cli -ArgumentList 'serve','--socket',$sock,'--workstations','1','--ram-kb',$RamKb,'--hd',(Resolve-Path $Disk) `
    -PassThru -WindowStyle Hidden
function Fs([string]$t, [int]$secs) { & $ci --socket $sock type 0 $t | Out-Null; & $ci --socket $sock idle $secs | Out-Null }
function Ws([string]$t, [int]$secs) {
    if ($Icon2) { & $ci --socket $sock icon2-type 0 $t | Out-Null } else { & $ci --socket $sock type 1 $t | Out-Null }
    & $ci --socket $sock idle $secs | Out-Null
}
# prints MARK1 six times, in case the screen reader misses a letter
$mark = 'for i in 1 1 1 1 1 1; do echo MARK$i; done\r'
try {
    for ($i = 0; $i -lt 50 -and -not (Test-Path $sock); $i++) { Start-Sleep -Milliseconds 200 }
    & $ci --socket $sock power 0 --no-wait | Out-Null
    & $ci --socket $sock idle 100 | Out-Null
    Fs 'root\r' 5
    Fs 'sleep 500\r' 4
    foreach ($k in '21', '33', 'B3', 'A1') { & $ci --socket $sock key 0 $k | Out-Null }     # Ctrl-C
    & $ci --socket $sock idle 3 | Out-Null
    Fs $mark 4
    Fs 'ps\r' 5
    $screen = (& $ci --socket $sock screen 0) -join "`n"
    $screen
    if ($screen -match '(?m)^MARK1') { 'PASS: Ctrl-C stopped sleep' } else { 'FAIL: Ctrl-C did not stop sleep' }
    if (-not $NoWorkstation) {
        if ($Icon2) { & $ci --socket $sock icon2 0 on 24 | Out-Null } else { & $ci --socket $sock power 1 --no-wait | Out-Null }
        & $ci --socket $sock idle 90 | Out-Null
        Ws 'root\r' 5
        Ws 'uname -a; ls -l /share\r' 6
        Ws $mark 6
        $screen = if ($Icon2) { (& $ci --socket $sock icon2-screen 0) -join "`n" } else { (& $ci --socket $sock screen 1) -join "`n" }
        $screen
        if ($screen -match '(?m)^MARK1') { 'PASS: the workstation netbooted' } else { 'FAIL: no workstation shell' }
        '===== the fileserver afterwards ====='
        & $ci --socket $sock screen 0
    }
    & $ci --socket $sock quit | Out-Null
} finally {
    Start-Sleep -Milliseconds 500
    if (-not $srv.HasExited) { Stop-Process $srv -Force }
}
