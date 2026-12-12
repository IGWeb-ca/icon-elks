# Headless test of apb and who: boots a fileserver disk with two ICON
# workstations (and, with -Icon2, an ICON2 one), logs in everywhere, sends
# bulletins from a workstation and from the fileserver, and prints the screens.
# The disk file is never written.
#   .\test-apb.ps1 -Disk ..\..\disks\work\messaging\LEXICON-ELKS-fileserver-apb.img [-RamKb 1024] [-Icon2]
param([Parameter(Mandatory)] [string]$Disk, [ValidateSet(512, 1024)] [int]$RamKb = 512, [switch]$Icon2)
$ErrorActionPreference = 'Stop'
$t = Join-Path $PSScriptRoot '..\..\tools\icon-cli'; $ci = "$t\icon-ci.exe"
$sock = Join-Path $env:TEMP ("apb-{0}.sock" -f $PID)
$work = Join-Path $env:TEMP ("apb-{0}.img" -f $PID)
Copy-Item $Disk $work
$srv = Start-Process "$t\icon-cli.exe" -ArgumentList 'serve','--socket',$sock,'--workstations','2','--ram-kb',$RamKb,'--hd',$work -PassThru -WindowStyle Hidden
function C { & $ci --socket $sock @args }
function Show($label, $slot) { "===== $label"; (C screen $slot) | Where-Object { $_.Trim() } | Select-Object -Last 12 }
try {
    for ($i = 0; $i -lt 50 -and -not (Test-Path $sock); $i++) { Start-Sleep -Milliseconds 200 }
    C power 0 --no-wait | Out-Null
    C idle 100 | Out-Null
    C type 0 'root\r' | Out-Null
    C power 1 --no-wait | Out-Null
    C power 2 --no-wait | Out-Null
    if ($Icon2) { C icon2 0 on 24 | Out-Null }
    C idle 120 | Out-Null
    C type 1 'root\r' | Out-Null
    C type 2 'root\r' | Out-Null
    if ($Icon2) { C icon2-type 0 'root\r' | Out-Null }
    C idle 10 | Out-Null
    C type 1 'who net\r' | Out-Null
    C idle 8 | Out-Null
    Show 'ws1 who net' 1
    C type 1 'apb Remember to save your stories\r' | Out-Null
    C idle 6 | Out-Null
    C type 2 'who net\r' | Out-Null
    C idle 8 | Out-Null
    C type 0 'echo fs-enter\r' | Out-Null
    if ($Icon2) { C icon2-type 0 'echo i2-enter\r' | Out-Null }
    C idle 8 | Out-Null
    Show 'ws1 after apb' 1
    Show 'ws2 (who net then apb shown?)' 2
    Show 'fileserver' 0
    # from the fileserver
    C type 0 'apb Lunch is at noon, from the LEXICON\r' | Out-Null
    C idle 5 | Out-Null
    C type 1 '\r' | Out-Null
    C idle 6 | Out-Null
    C type 2 'who\r' | Out-Null
    C idle 6 | Out-Null
    C type 0 'who net\r' | Out-Null
    C idle 6 | Out-Null
    C type 1 'apb This message is much too long for an all points bulletin on the ICON\r' | Out-Null
    C idle 6 | Out-Null
    C type 2 'who am i\r' | Out-Null
    C idle 6 | Out-Null
    C type 2 'exit\r' | Out-Null
    C idle 8 | Out-Null
    C type 1 'who net\r' | Out-Null
    C idle 8 | Out-Null
    Show 'ws1 end' 1
    Show 'ws2 end' 2
    Show 'fileserver end' 0
    if ($Icon2) { "===== ICON2"; C icon2-screen 0 | Where-Object { $_.Trim() } | Select-Object -Last 14 }
    C quit | Out-Null
} finally {
    Start-Sleep -Milliseconds 500
    if (-not $srv.HasExited) { Stop-Process $srv -Force }
    Remove-Item $work -ErrorAction SilentlyContinue
}
