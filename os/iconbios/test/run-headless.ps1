# Boots a LEXICON disk image in a headless icon-emu, optionally types
# commands, then prints the screen text and saves a screenshot.
#   .\run-headless.ps1 -Disk ..\..\..\disks\work\elks-icon.img -Wait 90 -Type 'uname -a','date' -Png out.png
param(
    [Parameter(Mandatory)] [string]$Disk,
    [int]$Wait = 60,
    [string[]]$Type = @(),
    [int]$TypeWait = 5,
    [string]$Png
)
$ErrorActionPreference = 'Stop'
$tools = Join-Path $PSScriptRoot '..\..\..\tools\icon-cli'
$cli = Join-Path $tools 'icon-cli.exe'
$ci  = Join-Path $tools 'icon-ci.exe'
$sock = Join-Path $env:TEMP ("ic-{0}.sock" -f $PID)
$srv = Start-Process $cli -ArgumentList 'serve','--socket',$sock,'--hd',(Resolve-Path $Disk) -PassThru -WindowStyle Hidden
try {
    for ($i = 0; $i -lt 50 -and -not (Test-Path $sock); $i++) { Start-Sleep -Milliseconds 200 }
    & $ci --socket $sock power 0 --no-wait | Out-Null
    & $ci --socket $sock idle $Wait | Out-Null
    foreach ($t in $Type) {
        & $ci --socket $sock type 0 ($t + '\r') | Out-Null
        & $ci --socket $sock idle $TypeWait | Out-Null
    }
    & $ci --socket $sock screen 0
    if ($Png) {
        $ppm = [IO.Path]::ChangeExtension($Png, '.ppm')
        & $ci --socket $sock screenshot 0 $ppm | Out-Null
    }
    & $ci --socket $sock quit | Out-Null
} finally {
    Start-Sleep -Milliseconds 500
    if (-not $srv.HasExited) { Stop-Process $srv -Force }
}

