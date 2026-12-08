# Boots the ELKS fileserver and one workstation on a headless ICONNET and
# shows both screens. -NetLog writes every packet to netlog.txt here.
#   .\test-net.ps1 [-Disk ..\..\disks\release\LEXICON-ELKS-fileserver.img] [-FsWait 100] [-WsWait 90] [-Type 'ls']
param(
    [string]$Disk = (Join-Path $PSScriptRoot '..\..\disks\release\LEXICON-ELKS-fileserver.img'),
    [int]$FsWait = 100,
    [int]$WsWait = 90,
    [string[]]$Type = @(),
    [switch]$NetLog,
    [string]$SaveHd,
    [string]$Shots = $PSScriptRoot
)
$ErrorActionPreference = 'Stop'
$tools = Join-Path $PSScriptRoot '..\..\tools\icon-cli'
$cli = Join-Path $tools 'icon-cli.exe'
$ci  = Join-Path $tools 'icon-ci.exe'
$sock = Join-Path $env:TEMP ("icn-{0}.sock" -f $PID)
if ($NetLog) { $env:ICON_NET_LOG = '1' } else { Remove-Item Env:ICON_NET_LOG -ErrorAction SilentlyContinue }
$log = Join-Path $PSScriptRoot 'netlog.txt'
$srv = Start-Process $cli -ArgumentList 'serve','--socket',$sock,'--workstations','1','--hd',(Resolve-Path $Disk) `
    -PassThru -WindowStyle Hidden -RedirectStandardError $log
try {
    for ($i = 0; $i -lt 50 -and -not (Test-Path $sock); $i++) { Start-Sleep -Milliseconds 200 }
    & $ci --socket $sock power 0 --no-wait | Out-Null
    & $ci --socket $sock idle $FsWait | Out-Null
    & $ci --socket $sock type 0 'root\r' | Out-Null
    & $ci --socket $sock power 1 --no-wait | Out-Null
    & $ci --socket $sock idle $WsWait | Out-Null
    if ($Type.Count) {
        & $ci --socket $sock type 1 'root\r' | Out-Null
        & $ci --socket $sock idle 5 | Out-Null
        foreach ($t in $Type) {
            & $ci --socket $sock type 1 ($t + '\r') | Out-Null
            & $ci --socket $sock idle 8 | Out-Null
        }
    }
    '===== fileserver (slot 0) ====='
    & $ci --socket $sock screen 0
    '===== workstation (slot 1) ====='
    & $ci --socket $sock screen 1
    & $ci --socket $sock screenshot 0 (Join-Path $Shots 'fileserver.ppm') | Out-Null
    & $ci --socket $sock screenshot 1 (Join-Path $Shots 'workstation.ppm') | Out-Null
    & $ci --socket $sock nvram 1 | Select-Object -First 12
    if ($SaveHd) { & $ci --socket $sock type 1 'sync\r' | Out-Null; & $ci --socket $sock idle 10 | Out-Null; & $ci --socket $sock type 0 'sync\r' | Out-Null; & $ci --socket $sock idle 10 | Out-Null; & $ci --socket $sock hd-save $SaveHd }
    & $ci --socket $sock quit | Out-Null
} finally {
    Start-Sleep -Milliseconds 500
    if (-not $srv.HasExited) { Stop-Process $srv -Force }
}
