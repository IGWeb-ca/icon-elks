# Headless test of file sharing (/share, mount -t net): boots a fileserver disk
# with two ICON workstations, writes, appends, copies, renames, runs and deletes
# files in /share from both and checks them on the fileserver.
# The disk file is never written.
#   .\test-share.ps1 -Disk ..\..\disks\work\sharing\LEXICON-ELKS-fileserver-share.img [-RamKb 1024]
param([Parameter(Mandatory)] [string]$Disk, [ValidateSet(512, 1024)] [int]$RamKb = 512)
$ErrorActionPreference = 'Stop'
$t = Join-Path $PSScriptRoot '..\..\tools\icon-cli'; $ci = "$t\icon-ci.exe"
$sock = Join-Path $env:TEMP ("sh-{0}.sock" -f $PID)
$work = Join-Path $env:TEMP ("sh-{0}.img" -f $PID)
Copy-Item $Disk $work
$srv = Start-Process "$t\icon-cli.exe" -ArgumentList 'serve','--socket',$sock,'--workstations','2','--ram-kb',$RamKb,'--hd',$work -PassThru -WindowStyle Hidden
function C { & $ci --socket $sock @args }
function T($slot, $cmd, $wait = 6) { C type $slot ($cmd + '\r') | Out-Null; C idle $wait | Out-Null }
function Show($label, $slot, $n = 22) { "===== $label"; (C screen $slot) | Where-Object { $_.Trim() } | Select-Object -Last $n }
try {
    for ($i = 0; $i -lt 50 -and -not (Test-Path $sock); $i++) { Start-Sleep -Milliseconds 200 }
    C power 0 --no-wait | Out-Null
    C idle 100 | Out-Null
    T 0 'root' 4
    C power 1 --no-wait | Out-Null
    C power 2 --no-wait | Out-Null
    C idle 120 | Out-Null
    T 1 'root' 5
    T 2 'root' 5
    T 1 'clear' 2
    T 1 'mount; ls -la /share'
    T 1 'echo hello from node 16 > /share/note.txt; cat /share/note.txt'
    T 1 'mkdir /share/class; cp /etc/passwd /share/class/pw; ls -l /share /share/class' 8
    Show 'ws1' 1
    T 2 'clear' 2
    T 2 'cat /share/note.txt; echo and node 17 >> /share/note.txt; cat /share/note.txt'
    T 2 'mv /share/class/pw /share/class/pw2; ls -l /share/class'
    T 2 'cp /bin/ls /share/myls; /share/myls -l /share' 25
    T 2 'cd /share/class; pwd; rm pw2; cd ..; rmdir class; ls' 8
    Show 'ws2' 2
    T 0 'clear' 2
    T 0 'ls -l /share; cat /share/note.txt'
    T 0 'cmp /bin/ls /share/myls && echo SAME' 8
    Show 'fileserver' 0
    T 1 'cp /bin/sh /share/sh2; ls -l /bin/sh /share/sh2; cmp /bin/sh /share/sh2 && echo SAME' 90
    Show 'ws1 big copy' 1 6
    C quit | Out-Null
} finally {
    Start-Sleep -Milliseconds 500
    if (-not $srv.HasExited) { Stop-Process $srv -Force }
    Remove-Item $work -ErrorAction SilentlyContinue
}
