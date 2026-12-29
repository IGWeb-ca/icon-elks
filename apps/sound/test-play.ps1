# Plays WAV files with `play` on a headless ICON2, records what its DAC puts
# out and compares it with the files (check-play.py): every part must be heard,
# in time, without gaps.
#   .\test-play.ps1 -From cd                the workstation (node 24), from a CD-ROM
#   .\test-play.ps1 -From standalone        a standalone ICON2, from its hard disk
#   .\test-play.ps1 -From share             the workstation, from the fileserver's /share
#                                         (which is only quick enough for 8 KB a second)
#   .\test-play.ps1 -From icon              an ICON workstation: play must only say why not
# -Fileserver and -Standalone are disk images; the sounds are put on copies.
param(
    [ValidateSet('cd', 'standalone', 'share', 'icon')] [string]$From = 'cd',
    [string]$Fileserver = (Join-Path $PSScriptRoot '..\..\disks\release\LEXICON-ELKS-fileserver.img'),
    [string]$Standalone = (Join-Path $PSScriptRoot '..\..\disks\release\ICON2-ELKS-standalone.img'),
    [string[]]$Sounds = $(if ($From -eq 'share') { 'm8' } else { 'm8', 'm16', 'm11', 's22' }),
    [string]$Play                           # a newer play than the disk's
)
$ErrorActionPreference = 'Stop'
$tools = Join-Path $PSScriptRoot '..\..\tools\icon-cli'
$cli = Join-Path $tools 'icon-cli.exe'
$ci  = Join-Path $tools 'icon-ci.exe'
$out = Join-Path $PSScriptRoot 'out'
$disc = Join-Path $out 'disc'
New-Item -ItemType Directory -Force $disc | Out-Null
$here = (wsl wslpath -a ($PSScriptRoot -replace '\\', '/')).Trim()
if (-not (Test-Path "$disc\m8.wav")) { wsl python3 "$here/check-play.py" make "$here/out/disc" }
if ($Play) { Copy-Item $Play "$disc\play" -Force }
$bin = 'play'
$sock = Join-Path $env:TEMP ("icp-{0}.sock" -f $PID)
$work = Join-Path $env:TEMP ("icp-{0}.img" -f $PID)
$image = if ($From -eq 'standalone') { $Standalone } else { $Fileserver }
Copy-Item $image $work
$srv = $null
function Icon2([string]$t, [int]$secs) { & $ci --socket $sock icon2-type 0 ($t + '\r') | Out-Null; & $ci --socket $sock idle $secs | Out-Null }
try {
    if ($From -eq 'cd') {
        wsl python3 "$here/../cdrom/mkiso.py" -V SOUNDS "$here/out/sounds.iso" "$here/out/disc" | Out-Null
        $dir = '/mnt/cd'
    } elseif ($From -ne 'icon') {
        # the ELKS partition starts at sector 17 of our disks (make-disk.ps1)
        $dir = if ($From -eq 'share') { '/share' } else { '/root' }
        $w = (wsl wslpath -a ($work -replace '\\', '/')).Trim()
        $files = @($Sounds + 'bad' | ForEach-Object { "$_.wav" })
        if ($Play) { $files += 'play' }
        wsl bash "$here/put-sounds.sh" $w $dir @files
        if ($LASTEXITCODE) { throw 'put-sounds.sh failed' }
    } else { $dir = '/lib' }
    if ($Play) { $bin = "$dir/play" }
    $sargs = @('serve', '--socket', $sock)
    if ($From -ne 'standalone') { $sargs += @('--workstations', '1', '--ram-kb', '1024', '--hd', $work) }
    $srv = Start-Process $cli -ArgumentList $sargs -PassThru -WindowStyle Hidden
    for ($i = 0; $i -lt 50 -and -not (Test-Path $sock); $i++) { Start-Sleep -Milliseconds 200 }
    if ($From -eq 'standalone') {
        & $ci --socket $sock icon2 0 on 1 disk $work | Out-Null
    } else {
        & $ci --socket $sock power 0 --no-wait | Out-Null
        & $ci --socket $sock idle 100 | Out-Null
        if ($From -eq 'cd') { & $ci --socket $sock icon2 0 on 24 io "$out\sounds.iso" | Out-Null }
        elseif ($From -eq 'share') { & $ci --socket $sock icon2 0 on 24 | Out-Null }
        else { & $ci --socket $sock power 1 --no-wait | Out-Null }
    }
    & $ci --socket $sock idle 100 | Out-Null
    if ($From -eq 'icon') {
        & $ci --socket $sock type 1 'root\r' | Out-Null
        & $ci --socket $sock idle 5 | Out-Null
        & $ci --socket $sock type 1 'play /etc/passwd; echo status $?\r' | Out-Null
        & $ci --socket $sock idle 6 | Out-Null
        & $ci --socket $sock screen 1
        return
    }
    Icon2 'root' 5
    foreach ($s in $Sounds) {
        $secs = [int]((Get-Item "$disc\$s.wav").Length / $(if ($s -like 's22*') { 88200 } elseif ($s -eq 'm11') { 22050 } elseif ($s -eq 'm16') { 16000 } else { 8000 }))
        & $ci --socket $sock icon2-audio 0 start | Out-Null
        Icon2 "$bin $dir/$s.wav; echo status `$?" ($secs + 9)
        & $ci --socket $sock icon2-audio 0 save "$out\$From-$s.wav" | Out-Null
        "$From $s`: " + ((wsl python3 "$here/check-play.py" check "$here/out/$From-$s.wav" "$here/out/disc/$s.wav") -join "`n")
    }
    # Ctrl-C in the middle of a sound: silence, and the shell again
    & $ci --socket $sock icon2-audio 0 start | Out-Null
    Icon2 "$bin $dir/$($Sounds[0]).wav" 5
    & $ci --socket $sock icon2-key 0 '1D,2D,AD,9D' | Out-Null
    & $ci --socket $sock idle 1 | Out-Null
    & $ci --socket $sock icon2-audio 0 start | Out-Null
    & $ci --socket $sock idle 3 | Out-Null
    & $ci --socket $sock icon2-audio 0 save "$out\$From-stopped.wav" | Out-Null
    'after Ctrl-C (silence is right): ' + ((wsl python3 "$here/check-play.py" check "$here/out/$From-stopped.wav" "$here/out/disc/$($Sounds[0]).wav") -join "`n")
    Icon2 "$bin $dir/bad.wav $dir/none.wav; echo status `$?" 5
    & $ci --socket $sock icon2-screenshot 0 "$out\$From.ppm" | Out-Null
    & (Join-Path $PSScriptRoot '..\..\os\iconbios\test\ppm2png.ps1') "$out\$From.ppm" "$out\$From.png" | Out-Null
    Remove-Item "$out\$From.ppm"
    "the screen, with play's messages: $out\$From.png"
    & $ci --socket $sock quit | Out-Null
} finally {
    Start-Sleep -Milliseconds 500
    if ($srv -and -not $srv.HasExited) { Stop-Process $srv -Force }
    Remove-Item $work -ErrorAction SilentlyContinue
}
