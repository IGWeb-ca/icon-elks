# Boots the ELKS fileserver and one workstation on a headless ICONNET and
# shows both screens. -NetLog writes every packet to netlog.txt here.
# -RamKb 1024 fits the 1 MB card to every ICON (an ICON2 network's fileserver
# has it); -Icon2 makes the workstation an ICON2 (node 24, icon-emu's ROM).
#   .\test-net.ps1 [-Disk ..\..\disks\release\LEXICON-ELKS-fileserver.img] [-FsWait 100] [-WsWait 90] [-Type 'ls']
#   .\test-net.ps1 -RamKb 1024 -Icon2 -Type 'uname -a'
param(
    [string]$Disk = (Join-Path $PSScriptRoot '..\..\disks\release\LEXICON-ELKS-fileserver.img'),
    [int]$FsWait = 100,
    [int]$WsWait = 90,
    [string[]]$Type = @(),
    [ValidateSet(512, 1024)] [int]$RamKb = 512,
    [switch]$Icon2,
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
Remove-Item $sock -ErrorAction SilentlyContinue      # a stale one from an earlier run
$srv = Start-Process $cli -ArgumentList 'serve','--socket',$sock,'--workstations','1','--ram-kb',$RamKb,'--hd',(Resolve-Path $Disk) `
    -PassThru -WindowStyle Hidden -RedirectStandardError $log
# the workstation's commands: an ICON in slot 1, or ICON2 0
function Ws-Type([string]$t) { if ($Icon2) { & $ci --socket $sock icon2-type 0 $t } else { & $ci --socket $sock type 1 $t } }
try {
    for ($i = 0; $i -lt 50 -and -not (Test-Path $sock); $i++) { Start-Sleep -Milliseconds 200 }
    & $ci --socket $sock power 0 --no-wait | Out-Null
    & $ci --socket $sock idle $FsWait | Out-Null
    & $ci --socket $sock type 0 'root\r' | Out-Null
    if ($Icon2) { & $ci --socket $sock icon2 0 on 24 | Out-Null } else { & $ci --socket $sock power 1 --no-wait | Out-Null }
    & $ci --socket $sock idle $WsWait | Out-Null
    if ($Type.Count) {
        Ws-Type 'root\r' | Out-Null
        & $ci --socket $sock idle 5 | Out-Null
        foreach ($t in $Type) {
            Ws-Type ($t + '\r') | Out-Null
            & $ci --socket $sock idle 8 | Out-Null
        }
    }
    '===== fileserver (slot 0) ====='
    & $ci --socket $sock screen 0
    & $ci --socket $sock screenshot 0 (Join-Path $Shots 'fileserver.ppm') | Out-Null
    if ($Icon2) {
        '===== ICON2 workstation (node 24): see workstation.ppm ====='
        & $ci --socket $sock icon2-screenshot 0 (Join-Path $Shots 'workstation.ppm') | Out-Null
    } else {
        '===== workstation (slot 1) ====='
        & $ci --socket $sock screen 1
        & $ci --socket $sock screenshot 1 (Join-Path $Shots 'workstation.ppm') | Out-Null
        & $ci --socket $sock nvram 1 | Select-Object -First 12
    }
    if ($SaveHd) { Ws-Type 'sync\r' | Out-Null; & $ci --socket $sock idle 10 | Out-Null; & $ci --socket $sock type 0 'sync\r' | Out-Null; & $ci --socket $sock idle 10 | Out-Null; & $ci --socket $sock hd-save $SaveHd }
    & $ci --socket $sock quit | Out-Null
} finally {
    Start-Sleep -Milliseconds 500
    if (-not $srv.HasExited) { Stop-Process $srv -Force }
}
