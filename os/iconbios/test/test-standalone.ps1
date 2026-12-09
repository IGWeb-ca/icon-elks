# Boots a hard disk on a machine of its own, with no fileserver and no network:
# a solo ICON (the LEXICON's board, which the ICON ROM boots from the WD1002)
# or, with -Icon2, a standalone ICON2 (node 1, the Disk card, its AT disk).
# Logs in as root, types the commands and prints the screen (the ICON) or
# saves a screenshot (both). The disk file is never written.
#   .\test-standalone.ps1 -Disk ..\..\..\disks\work\ELKS-standalone.img -Type 'uname -a','date'
#   .\test-standalone.ps1 -Disk ... -Icon2 -Png icon2.png
param(
    [Parameter(Mandatory)] [string]$Disk,
    [switch]$Icon2,
    [ValidateSet(512, 1024)] [int]$RamKb = 512,
    [int]$Wait = 100,
    [string[]]$Type = @(),
    [int]$TypeWait = 8,
    [string]$Png
)
$ErrorActionPreference = 'Stop'
$tools = Join-Path $PSScriptRoot '..\..\..\tools\icon-cli'
$cli = Join-Path $tools 'icon-cli.exe'
$ci  = Join-Path $tools 'icon-ci.exe'
$sock = Join-Path $env:TEMP ("ics-{0}.sock" -f $PID)
Remove-Item $sock -ErrorAction SilentlyContinue
$disk = (Resolve-Path $Disk).Path
$sargs = @('serve', '--socket', $sock, '--ram-kb', $RamKb)
if (-not $Icon2) { $sargs += @('--hd', $disk) }
$srv = Start-Process $cli -ArgumentList $sargs -PassThru -WindowStyle Hidden
function Send([string]$t) {
    if ($Icon2) { & $ci --socket $sock icon2-type 0 $t } else { & $ci --socket $sock type 0 $t }
}
try {
    for ($i = 0; $i -lt 50 -and -not (Test-Path $sock); $i++) { Start-Sleep -Milliseconds 200 }
    if ($Icon2) { & $ci --socket $sock icon2 0 on 1 disk $disk | Out-Null }
    else { & $ci --socket $sock power 0 --no-wait | Out-Null }
    & $ci --socket $sock idle $Wait | Out-Null
    if ($Type.Count) {
        Send 'root\r' | Out-Null
        & $ci --socket $sock idle 5 | Out-Null
        foreach ($t in $Type) {
            Send ($t + '\r') | Out-Null
            & $ci --socket $sock idle $TypeWait | Out-Null
        }
    }
    if (-not $Icon2) { & $ci --socket $sock screen 0 }
    if ($Png) {
        $ppm = [IO.Path]::ChangeExtension($Png, '.ppm')
        if ($Icon2) { & $ci --socket $sock icon2-screenshot 0 $ppm | Out-Null }
        else { & $ci --socket $sock screenshot 0 $ppm | Out-Null }
        & (Join-Path $PSScriptRoot 'ppm2png.ps1') $ppm $Png | Out-Null
        Remove-Item $ppm
        "screenshot: $Png"
    }
    & $ci --socket $sock quit | Out-Null
} finally {
    Start-Sleep -Milliseconds 500
    if (-not $srv.HasExited) { Stop-Process $srv -Force }
}
