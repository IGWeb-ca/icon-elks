# Headless test of write-protected diskettes: nothing may seem to be saved on
# one, and it must be said why. An ELKS (minix), a DOS and a QNX diskette go
# into the LEXICON's drive as IMD images, which icon-emu opens read-only, and
# the same commands run on the fileserver and on a workstation. Then a diskette
# that can be written, to see that nothing changed there.
#   .\test-writeprotect.ps1 -Disk IMG -Tools DIR [-Only fileserver|workstation]
# Needs icon-cli 2.4.0 or later in -Tools. Prints the screens. Never writes -Disk.
param([Parameter(Mandatory)] [string]$Disk, [Parameter(Mandatory)] [string]$Tools,
      [ValidateSet('both', 'fileserver', 'workstation')] [string]$Only = 'both')
$ErrorActionPreference = 'Stop'
$t = (Resolve-Path $Tools).Path; $ci = "$t\icon-ci.exe"
$rom = Join-Path $PSScriptRoot '..\..\tools\icon-cli\icon1_rom_rel2.11_combined.bin'
$sock = Join-Path $env:TEMP ("wp-{0}.sock" -f $PID)
$dir = Join-Path $env:TEMP ("wp-{0}" -f $PID)
New-Item -ItemType Directory $dir | Out-Null
$work = Join-Path $dir 'hd.img'
Copy-Item $Disk $work
function Wsl-Path($p) { (wsl wslpath -a ($p -replace '\\', '/')).Trim() }
$here = Wsl-Path $PSScriptRoot; $wd = Wsl-Path $dir
wsl bash -c @"
set -e; cd '$wd'
echo 'on the diskette' > note.txt
'$here/../elks/elks/tools/bin/mfs' elks.img mkfs -1 -n14 -i192 -s720 >/dev/null
'$here/../elks/elks/tools/bin/mfs' elks.img cp note.txt /note.txt
truncate -s 737280 elks.img
truncate -s 737280 dos.img
'$here/../elks/elks/tools/bin/mformat' -i dos.img -f 720 ::
'$here/../elks/elks/tools/bin/mcopy' -i dos.img note.txt ::/NOTE.TXT
gcc -O2 -o qnxfs-host '$here/../../apps/qnxfs/qnxfs.c'
./qnxfs-host dinit qnx.img 640
./qnxfs-host put -t qnx.img note.txt /note.txt
python3 '$here/img2imd.py' elks.img elks.imd
python3 '$here/img2imd.py' dos.img dos.imd
python3 '$here/img2imd.py' qnx.img qnx.imd
"@
if ($LASTEXITCODE -ne 0) { throw 'could not make the diskettes' }
$srv = Start-Process "$t\icon-cli.exe" -ArgumentList 'serve','--rom',$rom,'--socket',$sock,'--workstations','1','--ram-kb','512','--hd',$work -PassThru -WindowStyle Hidden
function C { & $ci --socket $sock @args }
function T($slot, $cmd, $wait = 6) { C type $slot ($cmd + '\r') | Out-Null; C idle $wait | Out-Null }
function Show($label, $slot) { "===== $label"; (C screen $slot) | Where-Object { $_.Trim() } }
function Run($name, $slot) {
    $w = if ($slot) { 20 } else { 8 }
    C floppy "$dir\elks.imd" | Out-Null
    T $slot 'clear' 2
    T $slot 'mount /dev/fd0 /mnt' $w
    T $slot 'cat /mnt/note.txt; cp /etc/passwd /mnt/new; echo st $?' $w
    T $slot 'rm -f /mnt/note.txt; mkdir /mnt/d; ls /mnt' $w
    T $slot 'mount -o remount,rw /dev/fd0 /mnt; umount /mnt; echo done' $w
    Show "$name, ELKS diskette" $slot
    C floppy "$dir\dos.imd" | Out-Null
    T $slot 'clear' 2
    T $slot 'mount /dev/fd0 /mnt; cp /etc/passwd /mnt/new; echo st $?' $w
    T $slot 'umount /mnt; mount -o ro /dev/fd0 /mnt; ls /mnt; umount /mnt' $w
    Show "$name, DOS diskette" $slot
    T $slot 'clear' 2
    T $slot 'mkfs /dev/fd0 720; echo st $?' $w
    T $slot 'mkfat /dev/fd0 720; echo st $?' $w
    T $slot 'dd if=/etc/passwd of=/dev/fd0 count=1; echo st $?' $w
    Show "$name, making a new diskette of it" $slot
    C floppy "$dir\qnx.imd" | Out-Null
    T $slot 'clear' 2
    T $slot 'qnxfs ls /dev/fd0; qnxfs cat /dev/fd0 /note.txt' $w
    T $slot 'qnxfs put -t /dev/fd0 /etc/passwd /new; echo st $?' $w
    T $slot 'qnxfs rm /dev/fd0 /note.txt; qnxfs mkdir /dev/fd0 /d' $w
    T $slot 'qnxfs dinit /dev/fd0; echo st $?' $w
    Show "$name, QNX diskette" $slot
    Copy-Item "$dir\elks.img" "$dir\rw.img" -Force
    C floppy "$dir\rw.img" | Out-Null
    T $slot 'clear' 2
    T $slot 'mount /dev/fd0 /mnt; cp /etc/passwd /mnt/new; mount; umount /mnt' ($w + 6)
    T $slot 'mount /dev/fd0 /mnt; cmp /etc/passwd /mnt/new && echo SAME; umount /mnt' ($w + 6)
    T $slot 'mount -o ro /dev/fd0 /mnt; echo x > /mnt/x' ($w + 6)
    T $slot 'mount -o remount,rw /dev/fd0 /mnt; echo y > /mnt/y; ls /mnt; umount /mnt' ($w + 6)
    Show "$name, a diskette that can be written" $slot
    C floppy-save "$dir\after.img" | Out-Null
    wsl bash -c "cd '$wd'; '$here/../elks/elks/tools/bin/mfs' after.img ls -l /; '$here/../elks/elks/tools/bin/mfsck' -f after.img 2>&1 | tail -5" | Out-String
    Copy-Item "$dir\dos.img" "$dir\rwdos.img" -Force
    C floppy "$dir\rwdos.img" | Out-Null
    T $slot 'clear' 2
    T $slot 'mount /dev/fd0 /mnt; cp /etc/passwd /mnt/new; ls /mnt; umount /mnt' ($w + 6)
    T $slot 'mount /dev/fd0 /mnt; cmp /etc/passwd /mnt/new && echo SAME; umount /mnt' ($w + 6)
    Show "$name, a DOS diskette that can be written" $slot
    C floppy "$dir\rw.img" | Out-Null
    T $slot 'clear' 2
    T $slot 'mount /dev/fd0 /mnt' $w
    C floppy "$dir\elks.imd" | Out-Null          # changed while it is mounted
    T $slot 'cp /etc/passwd /mnt/lost; umount /mnt; echo done' ($w + 6)
    Show "$name, a protected diskette put in while another is mounted" $slot
}
try {
    for ($i = 0; $i -lt 50 -and -not (Test-Path $sock); $i++) { Start-Sleep -Milliseconds 200 }
    C power 0 --no-wait | Out-Null
    C idle 100 | Out-Null
    T 0 'root' 4
    if ($Only -ne 'workstation') { Run 'fileserver' 0 }
    if ($Only -ne 'fileserver') {
        C power 1 --no-wait | Out-Null
        C idle 120 | Out-Null
        T 1 'root' 5
        Run 'workstation' 1
        Show 'the fileserver meanwhile' 0
    }
} finally {
    C quit 2>$null | Out-Null
    Start-Sleep -Milliseconds 500
    if (-not $srv.HasExited) { Stop-Process -Id $srv.Id -Force }
    Remove-Item $dir -Recurse -Force -ErrorAction SilentlyContinue
    Remove-Item $sock -ErrorAction SilentlyContinue
}
