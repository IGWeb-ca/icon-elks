# Headless test of apb -n and -u (a message for one node or one user): boots a
# fileserver disk with two ICON workstations, logs in as root on the
# fileserver and the first one and as user1 on the second, sends messages
# between them and prints the screens. The disk file is never written.
#   .\test-apb-to.ps1 -Disk ..\..\disks\work\apb-to\LEXICON-ELKS-fileserver-apbto.img [-RamKb 1024]
param([Parameter(Mandatory)] [string]$Disk, [ValidateSet(512, 1024)] [int]$RamKb = 512)
$ErrorActionPreference = 'Stop'
$t = Join-Path $PSScriptRoot '..\..\tools\icon-cli'; $ci = "$t\icon-ci.exe"
$sock = Join-Path $env:TEMP ("apbto-{0}.sock" -f $PID)
$work = Join-Path $env:TEMP ("apbto-{0}.img" -f $PID)
Copy-Item $Disk $work
$srv = Start-Process "$t\icon-cli.exe" -ArgumentList 'serve','--socket',$sock,'--workstations','2','--ram-kb',$RamKb,'--hd',$work -PassThru -WindowStyle Hidden
function C { & $ci --socket $sock @args }
function T($slot, $cmd, $wait = 6) { C type $slot ($cmd + '\r') | Out-Null; C idle $wait | Out-Null }
function Show($label, $slot, $n = 14) { "===== $label"; (C screen $slot) | Where-Object { $_.Trim() } | Select-Object -Last $n }
try {
    for ($i = 0; $i -lt 50 -and -not (Test-Path $sock); $i++) { Start-Sleep -Milliseconds 200 }
    C power 0 --no-wait | Out-Null
    C idle 100 | Out-Null
    T 0 'root' 4
    C power 1 --no-wait | Out-Null
    C power 2 --no-wait | Out-Null
    C idle 120 | Out-Null
    T 1 'root' 5
    T 2 'user1' 5
    T 0 'clear' 2
    T 1 'clear' 2
    T 2 'clear' 2
    T 1 'who net' 8
    T 1 'apb -n 17 For node 17 only'
    T 1 'apb -u user1 For user1 only'
    T 1 'apb -u nobody Nobody gets this'
    T 1 'apb -n 99 Nor this'
    T 1 'who net' 8
    T 2 'echo ws2-enter'
    T 0 'echo fs-enter'
    T 0 'apb -n 16 From the fileserver to node 16'
    T 2 'apb -u root Hello root from user1'
    T 1 'echo ws1-enter'
    T 0 'echo fs-enter2'
    T 2 'apb Everybody: a bulletin'
    T 2 'echo ws2-again'
    T 1 'echo ws1-again'
    Show 'ws1 (root, node 16)' 1 24
    Show 'ws2 (user1, node 17)' 2 16
    Show 'fileserver (root)' 0 16
} finally {
    C quit 2>$null | Out-Null
    Start-Sleep -Milliseconds 500
    if (-not $srv.HasExited) { Stop-Process -Id $srv.Id -Force }
    Remove-Item $work, $sock -ErrorAction SilentlyContinue
}
