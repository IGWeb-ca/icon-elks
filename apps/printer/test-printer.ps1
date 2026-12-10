# Boots a fileserver disk in a headless icon-emu, logs in as root, runs
# commands that print, and saves every printout as a PDF (and its raw bytes).
# The disk file is never written.
#   .\test-printer.ps1 -Disk ..\..\disks\release\LEXICON-ELKS-fileserver.img
#   .\test-printer.ps1 -Disk ... -Type 'lp /etc/passwd' -Style clean -OffLine
param(
    [Parameter(Mandatory)] [string]$Disk,
    [string]$Out,               # default: the out folder here
    [string[]]$Type = @('lp /etc/rc.sys', 'ls -l / | lp', 'ps >/dev/lp'),
    [int]$Wait = 100,
    [int]$TypeWait = 15,
    [ValidateSet('authentic', 'clean')] [string]$Style = 'authentic',
    [int]$RamKb = 512,
    [switch]$OffLine        # run the commands with the printer off line, then put it on line
)
$ErrorActionPreference = 'Stop'
if (-not $Out) { $Out = Join-Path $PSScriptRoot 'out' }
$tools = Join-Path $PSScriptRoot '..\..\tools\icon-cli'
$ci  = Join-Path $tools 'icon-ci.exe'
$sock = Join-Path $env:TEMP ("icp-{0}.sock" -f $PID)
Remove-Item $sock -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $Out | Out-Null
$srv = Start-Process (Join-Path $tools 'icon-cli.exe') -PassThru -WindowStyle Hidden `
    -ArgumentList 'serve', '--socket', $sock, '--ram-kb', $RamKb, '--hd', (Resolve-Path $Disk).Path
try {
    for ($i = 0; $i -lt 50 -and -not (Test-Path $sock); $i++) { Start-Sleep -Milliseconds 200 }
    & $ci --socket $sock power 0 --no-wait | Out-Null
    & $ci --socket $sock idle $Wait | Out-Null
    & $ci --socket $sock type 0 'root\r' | Out-Null
    & $ci --socket $sock idle 5 | Out-Null
    if ($OffLine) { & $ci --socket $sock printer 0 off }
    foreach ($t in $Type) {
        & $ci --socket $sock type 0 ($t + '\r') | Out-Null
        & $ci --socket $sock idle $TypeWait | Out-Null
    }
    & $ci --socket $sock screen 0
    if ($OffLine) {
        'printouts while off line:'
        & $ci --socket $sock printouts
        & $ci --socket $sock printer 0 on
        & $ci --socket $sock idle 20 | Out-Null
    }
    $jobs = @((& $ci --socket $sock printouts | Out-String | ConvertFrom-Json) | ForEach-Object { $_ })
    foreach ($j in $jobs) {
        $f = Join-Path $Out ("print-{0}" -f $j.index)
        & $ci --socket $sock printout $j.index "$f.pdf" --style $Style | Out-Null
        & $ci --socket $sock printout-raw $j.index "$f.bin" | Out-Null
        "job {0}: {1} bytes, {2} page(s) -> {3}.pdf" -f $j.index, $j.bytes, $j.pages, $f
    }
    if (-not $jobs) { 'no printouts' }
    & $ci --socket $sock quit | Out-Null
} finally {
    Start-Sleep -Milliseconds 500
    if (-not $srv.HasExited) { Stop-Process $srv -Force }
}
