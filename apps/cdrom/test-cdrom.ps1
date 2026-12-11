# Runs, headless, the ELKS fileserver and an ICON2 workstation (node 24) with
# the I/O card and a CD-ROM drive holding -Iso. Logs in at the workstation,
# types each -Type command and saves its screen as -Png. The fileserver has the
# 1 MB card, as on an ICON2 network. The disk and disc files are not written.
#   .\test-cdrom.ps1                                  the sample disc, 'ls -l /mnt/cd'
#   .\test-cdrom.ps1 -Iso my.iso -Type 'ls /mnt/cd','cat /mnt/cd/readme.txt'
#   .\test-cdrom.ps1 -Card video                      no CD-ROM drive (Video card)
param(
    [string]$Disk = (Join-Path $PSScriptRoot '..\..\disks\work\cdrom\LEXICON-ELKS-fileserver-cdrom.img'),
    [string]$Iso = (Join-Path $PSScriptRoot '..\..\disks\work\cdrom\ELKS-sample-cd.iso'),
    [ValidateSet('io', 'video')] [string]$Card = 'io',
    [int]$FsWait = 100,
    [int]$WsWait = 90,
    [int]$CmdWait = 8,
    [string[]]$Type = @('ls -l /mnt/cd'),
    [string]$Png = (Join-Path $PSScriptRoot 'workstation.png')
)
$ErrorActionPreference = 'Stop'
$tools = Join-Path $PSScriptRoot '..\..\tools\icon-cli'
$cli = Join-Path $tools 'icon-cli.exe'
$ci  = Join-Path $tools 'icon-ci.exe'
$ppm2png = Join-Path $PSScriptRoot '..\..\os\iconbios\test\ppm2png.ps1'
$sock = Join-Path $env:TEMP ("icd-{0}.sock" -f $PID)
$ppm = [IO.Path]::ChangeExtension($Png, '.ppm')
Remove-Item $sock -ErrorAction SilentlyContinue
$srv = Start-Process $cli -ArgumentList 'serve','--socket',$sock,'--workstations','0','--ram-kb','1024','--hd',(Resolve-Path $Disk) `
    -PassThru -WindowStyle Hidden
try {
    for ($i = 0; $i -lt 50 -and -not (Test-Path $sock); $i++) { Start-Sleep -Milliseconds 200 }
    & $ci --socket $sock power 0 --no-wait | Out-Null
    & $ci --socket $sock idle $FsWait | Out-Null
    $on = @('icon2', '0', 'on', '24', $Card)
    if ($Card -eq 'io' -and $Iso) { $on += (Resolve-Path $Iso).Path }
    & $ci --socket $sock @on
    & $ci --socket $sock idle $WsWait | Out-Null
    & $ci --socket $sock icon2-type 0 'root\r' | Out-Null
    & $ci --socket $sock idle 5 | Out-Null
    foreach ($t in $Type) {
        & $ci --socket $sock icon2-type 0 ($t + '\r') | Out-Null
        & $ci --socket $sock idle $CmdWait | Out-Null
    }
    & $ci --socket $sock icon2-screenshot 0 $ppm | Out-Null
    & $ci --socket $sock quit | Out-Null
} finally {
    Start-Sleep -Milliseconds 500
    if (-not $srv.HasExited) { Stop-Process $srv -Force }
}
& $ppm2png $ppm $Png | Out-Null
Remove-Item $ppm
"The workstation's screen: $Png"
