# Headless test of qnxfs under ELKS: makes a QNX 2 diskette on the PC (host
# build of qnxfs, in WSL), puts it in the LEXICON's drive, then reads and
# writes it from the fileserver and from a workstation (the shared drive), and
# checks the result on the PC. The fileserver disk file is never written.
#   .\test-qnxfs.ps1 -Disk ..\..\disks\work\qnxfs\LEXICON-ELKS-fileserver.img [-Out after.img] [-RamKb 1024]
# -Out keeps the diskette as ELKS left it, for a check in real QNX.
param([Parameter(Mandatory)] [string]$Disk, [string]$Out, [ValidateSet(512, 1024)] [int]$RamKb = 512)
$ErrorActionPreference = 'Stop'
$t = Join-Path $PSScriptRoot '..\..\tools\icon-cli'; $ci = "$t\icon-ci.exe"
$sock = Join-Path $env:TEMP ("qf-{0}.sock" -f $PID)
$dir = Join-Path $env:TEMP ("qf-{0}" -f $PID)
New-Item -ItemType Directory $dir | Out-Null
$work = Join-Path $dir 'hd.img'
Copy-Item $Disk $work
function Wsl-Path($p) { (wsl wslpath -a ($p -replace '\\', '/')).Trim() }
$wd = Wsl-Path $dir
$src = Wsl-Path (Join-Path $PSScriptRoot 'qnxfs.c')

# The diskette: a text file, a 40 KB binary (several blocks, one extent) and a folder
wsl bash -c @"
set -e; cd '$wd'
gcc -O2 -o qnxfs-host '$src'
head -c 40000 /dev/urandom > rand.bin
printf 'Written on a PC.\nSecond line.\n' > notes.txt
./qnxfs-host dinit fd.img 640
./qnxfs-host put -t fd.img notes.txt /notes.txt
./qnxfs-host put fd.img rand.bin /rand.bin
./qnxfs-host mkdir fd.img /pc
./qnxfs-host put fd.img notes.txt /pc/raw.txt
"@
if ($LASTEXITCODE -ne 0) { throw 'could not make the diskette' }

$srv = Start-Process "$t\icon-cli.exe" -ArgumentList 'serve','--socket',$sock,'--workstations','1','--ram-kb',$RamKb,'--hd',$work -PassThru -WindowStyle Hidden
function C { & $ci --socket $sock @args }
function T($slot, $cmd, $wait = 6) { C type $slot ($cmd + '\r') | Out-Null; C idle $wait | Out-Null }
function Show($label, $slot, $n = 23) { "===== $label"; (C screen $slot) | Where-Object { $_.Trim() } | Select-Object -Last $n }
try {
    for ($i = 0; $i -lt 50 -and -not (Test-Path $sock); $i++) { Start-Sleep -Milliseconds 200 }
    C power 0 --no-wait | Out-Null
    C idle 100 | Out-Null
    C floppy (Join-Path $dir 'fd.img') | Out-Null
    T 0 'root' 4
    T 0 'clear' 2
    T 0 'qnxfs ls -l /dev/fd0; qnxfs cat /dev/fd0 /notes.txt' 10
    T 0 'qnxfs get /dev/fd0 /rand.bin /root/rand.bin; ls -l /root/rand.bin' 15
    T 0 'qnxfs mkdir /dev/fd0 /elks; qnxfs put -t /dev/fd0 /etc/passwd /elks/passwd' 10
    T 0 'qnxfs put -x /dev/fd0 /bin/ls /elks; qnxfs put /dev/fd0 /root/rand.bin /elks/rand2' 20
    T 0 'qnxfs rm /dev/fd0 /pc/raw.txt; qnxfs ls -l /dev/fd0 /elks; qnxfs check /dev/fd0' 15
    Show 'fileserver' 0
    C power 1 --no-wait | Out-Null
    C idle 120 | Out-Null
    T 1 'root' 5
    T 1 'clear' 2
    T 1 'qnxfs ls /dev/fd0 /elks; qnxfs cat /dev/fd0 /elks/passwd | head -3' 25
    T 1 'echo from a workstation > /root/ws.txt; qnxfs put -t /dev/fd0 /root/ws.txt /pc/ws.txt' 25
    T 1 'qnxfs df /dev/fd0' 15
    Show 'workstation' 1 12
    C floppy-save (Join-Path $dir 'after.img') | Out-Null
    C quit | Out-Null
} finally {
    Start-Sleep -Milliseconds 500
    if (-not $srv.HasExited) { Stop-Process $srv -Force }
}

# Back on the PC: the file system is clean, and the copies match
"===== on the PC"
wsl bash -c @"
cd '$wd'
./qnxfs-host check after.img
./qnxfs-host get after.img /elks/rand2 r2 && cmp r2 rand.bin && echo 'rand2 = rand.bin'
./qnxfs-host cat after.img /pc/ws.txt
./qnxfs-host ls after.img /pc
"@
if ($Out) { Copy-Item (Join-Path $dir 'after.img') $Out -Force; "diskette kept: $Out" }
Remove-Item -Recurse $dir -ErrorAction SilentlyContinue
