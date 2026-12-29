# Headless test that no message is lost while its reader is busy: two
# workstations (nodes 16 and 17) each send while nobody presses Enter on the
# third (node 18) or on the fileserver; then each reader presses Enter once
# and must see every message, in order.
#   .\test-apb-queue.ps1 -Disk ..\..\disks\release\LEXICON-ELKS-fileserver.img [-RamKb 1024] [-Icon2]
# -Icon2 makes the third workstation an ICON2 (node 24): see its screenshot,
# out\apb-queue-icon2.png. -Shared puts nodes 17 and 18 in a second emulator that
# joins the network over TCP/IP (127.0.0.1); it needs icon-emu 2.4.0 or later in
# the folder -Tools. The disk file is never written.
param([Parameter(Mandatory)] [string]$Disk, [ValidateSet(512, 1024)] [int]$RamKb = 512, [switch]$Icon2,
      [switch]$Shared, [string]$Tools)
$ErrorActionPreference = 'Stop'
if ($Shared -and $Icon2) { throw 'use -Shared or -Icon2, not both' }
if (-not $Tools) { $Tools = Join-Path $PSScriptRoot '..\..\tools\icon-cli' }
$t = (Resolve-Path $Tools).Path; $ci = "$t\icon-ci.exe"
$rom = Join-Path $PSScriptRoot '..\..\tools\icon-cli\icon1_rom_rel2.11_combined.bin'
$sock = Join-Path $env:TEMP ("apbq-{0}.sock" -f $PID)
$work = Join-Path $env:TEMP ("apbq-{0}.img" -f $PID)
Copy-Item $Disk $work
$n = if ($Icon2) { 2 } else { 3 }
$here = if ($Shared) { 1 } else { $n }           # workstations in the fileserver's emulator
$sargs = @('serve', '--rom', $rom, '--socket', $sock, '--workstations', $here, '--ram-kb', $RamKb, '--hd', $work)
$srv2 = $null; $on2 = $false                     # is a machine on in the second emulator?
if ($Shared) { $port = 20000 + $PID % 20000; $sargs += @('--hub', "127.0.0.1:$port") }
$srv = Start-Process "$t\icon-cli.exe" -ArgumentList $sargs -PassThru -WindowStyle Hidden
# run icon-ci for a machine: slots 2 and 3 of -Shared are 1 and 2 in the second emulator
function C {
    $a = $args
    if ($Shared -and $a.Count -gt 1 -and $a[0] -ne 'idle' -and $a[1] -ge 2) {
        $a[1] = $a[1] - 1; & $ci --socket "$sock.2" @a
    } elseif ($on2 -and $a[0] -eq 'idle') {
        # both must run on: they keep to real time only while they are asked to
        $j = Start-Process $ci -ArgumentList '--socket', "$sock.2", 'idle', $a[1] -PassThru -WindowStyle Hidden
        & $ci --socket $sock @a
        if (-not $j.WaitForExit(600000)) { $j.Kill(); throw 'the second emulator does not run' }
    } else { & $ci --socket $sock @a }
}
function T($slot, $cmd, $wait = 5) {
    if ($Icon2 -and $slot -eq 3) { C icon2-type 0 ($cmd + '\r') | Out-Null } else { C type $slot ($cmd + '\r') | Out-Null }
    C idle $wait | Out-Null
}
# is $text on the screen? The screen reader gives ? for a letter it can't make out
function Row($lines, $text) {
    for ($r = 0; $r -lt $lines.Count; $r++) {
        for ($c = 0; $c + $text.Length -le $lines[$r].Length; $c++) {
            $ok = 0; $bad = $false
            for ($k = 0; $k -lt $text.Length; $k++) {
                $x = $lines[$r][$c + $k]
                if ($x -ceq $text[$k]) { $ok++ } elseif ($x -ne '?') { $bad = $true; break }
            }
            if (-not $bad -and $ok -ge $text.Length * 0.7) { return $r }
        }
    }
    -1
}
function Check($label, $slot, $texts) {
    if ($Icon2 -and $slot -eq 3) {
        $out = Join-Path $PSScriptRoot 'out'; New-Item -ItemType Directory -Force $out | Out-Null
        C icon2-screenshot 0 "$out\apb-queue-icon2.ppm" | Out-Null
        & (Join-Path $PSScriptRoot '..\..\os\iconbios\test\ppm2png.ps1') "$out\apb-queue-icon2.ppm" "$out\apb-queue-icon2.png" | Out-Null
        Remove-Item "$out\apb-queue-icon2.ppm"; "SEE   $label`: $out\apb-queue-icon2.png"; return
    }
    $lines = @(C screen $slot)
    $rows = @($texts | ForEach-Object { Row $lines $_ })
    $lost = @(0..($texts.Count - 1) | Where-Object { $rows[$_] -lt 0 } | ForEach-Object { $texts[$_] })
    if ($lost) { "FAIL  $label`: not shown: $($lost -join ', ')"; $lines | Where-Object { $_.Trim() } | Select-Object -Last 16 }
    elseif ("$rows" -ne "$($rows | Sort-Object)") { "FAIL  $label`: out of order ($rows)" }
    else { "PASS  $label`: all $($texts.Count)" }
}
try {
    for ($i = 0; $i -lt 50 -and -not (Test-Path $sock); $i++) { Start-Sleep -Milliseconds 200 }
    C power 0 --no-wait | Out-Null
    & $ci --socket $sock idle 100 | Out-Null
    if ($Shared) {
        $srv2 = Start-Process "$t\icon-cli.exe" -PassThru -WindowStyle Hidden -ArgumentList 'serve', '--rom', $rom, `
            '--socket', "$sock.2", '--workstations', 2, '--ram-kb', $RamKb, '--join', "127.0.0.1:$port"
        for ($i = 0; $i -lt 50 -and -not (Test-Path "$sock.2"); $i++) { Start-Sleep -Milliseconds 200 }
        C nvram 2 set node=17 | Out-Null
        C nvram 3 set node=18 | Out-Null
    }
    T 0 'root' 4
    1..$n | ForEach-Object { C power $_ --no-wait | Out-Null }
    $on2 = [bool]$Shared
    if ($Icon2) { C icon2 0 on 24 | Out-Null }
    C idle 130 | Out-Null
    1..3 | ForEach-Object { T $_ 'root' 4 }
    $node = if ($Icon2) { 24 } else { 18 }
    foreach ($s in 0, 3) { T $s 'clear' 2 }
    T 1 'apb Bulletin alpha'                       # one from each station
    T 2 'apb Bulletin bravo'
    foreach ($s in 0, 3) { T $s '' }
    Check 'two bulletins, workstation' 3 'Bulletin alpha', 'Bulletin bravo'
    Check 'two bulletins, fileserver' 0 'Bulletin alpha', 'Bulletin bravo'
    foreach ($s in 0, 3) { T $s 'clear' 2 }
    T 1 "apb -n $node Node note one"               # both to one node, then to a user
    T 2 "apb -n $node Node note two"
    T 1 'apb -u root User note three'
    T 0 '' ; T 3 ''
    Check 'three notes, workstation' 3 'Node note one', 'Node note two', 'User note three'
    Check 'a note, fileserver' 0 @('User note three')
    foreach ($s in 0, 3) { T $s 'clear' 2 }
    T 1 'apb -u root Both note one' ; T 2 'apb -u root Both note two'
    T 1 'apb Bulletin 1'; T 2 'apb Bulletin 2'; T 1 'apb Bulletin 3'; T 2 'apb Bulletin 4'
    T 0 'who net' 8 ; T 3 ''
    Check 'four bulletins and two notes, workstation' 3 'Both note one'
    Check 'four bulletins, workstation' 3 'Bulletin 1', 'Bulletin 2', 'Bulletin 3', 'Bulletin 4'
    Check 'four bulletins, fileserver' 0 'Bulletin 1', 'Bulletin 2', 'Bulletin 3', 'Bulletin 4'
    Check 'two notes, fileserver' 0 'Both note one', 'Both note two'
    foreach ($s in 0, 3) { T $s 'clear' 2 ; T $s '' 3 }
    '--- both readers after another Enter: nothing may come twice'
    if ((Row @(C screen 0) 'ulletin') -ge 0) { 'FAIL  the fileserver shows a message again' } else { 'PASS  fileserver' }
    if (-not $Icon2) { if ((Row @(C screen 3) 'ulletin') -ge 0) { 'FAIL  the workstation shows a message again' } else { 'PASS  workstation' } }
    T 0 'ls -l /var/apb /var/who'
    '===== fileserver'; C screen 0 | Where-Object { $_.Trim() }
} finally {
    C quit 2>$null | Out-Null
    if ($srv2) { & $ci --socket "$sock.2" quit 2>$null | Out-Null }
    Start-Sleep -Milliseconds 500
    if (-not $srv.HasExited) { Stop-Process -Id $srv.Id -Force }
    if ($srv2 -and -not $srv2.HasExited) { Stop-Process -Id $srv2.Id -Force }
    Remove-Item $work, $sock, "$sock.2" -ErrorAction SilentlyContinue
}
