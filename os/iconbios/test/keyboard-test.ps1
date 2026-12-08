# Types the ICON keyboard's extra keys into ELKS (headless) and shows what
# arrives: accented letters (direct and through the dead accent keys) are
# echoed on screen, and Help / ACTION / PAUSE codes are dumped with hd.
#   .\keyboard-test.ps1 [-Disk ..\..\..\disks\work\elks-icon.img] [-Png keys.png]
param(
    [string]$Disk = (Join-Path $PSScriptRoot '..\..\..\disks\work\elks-icon.img'),
    [int]$Wait = 90,
    [string]$Png
)
$ErrorActionPreference = 'Stop'
$tools = Join-Path $PSScriptRoot '..\..\..\tools\icon-cli'
$cli = Join-Path $tools 'icon-cli.exe'
$ci  = Join-Path $tools 'icon-ci.exe'
$sock = Join-Path $env:TEMP ("ick-{0}.sock" -f $PID)
$srv = Start-Process $cli -ArgumentList 'serve','--socket',$sock,'--hd',(Resolve-Path $Disk) -PassThru -WindowStyle Hidden

function Send-Key([string]$hex) {          # press and release one ICON key
    & $ci --socket $sock key 0 $hex | Out-Null
    & $ci --socket $sock key 0 ('{0:X2}' -f ([Convert]::ToInt32($hex, 16) -bor 0x80)) | Out-Null
}
function Send-Shifted([string]$hex) {
    & $ci --socket $sock key 0 30 | Out-Null
    Send-Key $hex
    & $ci --socket $sock key 0 B0 | Out-Null
}
function Send-Text([string]$t) { & $ci --socket $sock type 0 $t | Out-Null }

try {
    for ($i = 0; $i -lt 50 -and -not (Test-Path $sock); $i++) { Start-Sleep -Milliseconds 200 }
    & $ci --socket $sock power 0 --no-wait | Out-Null
    & $ci --socket $sock idle $Wait | Out-Null
    Send-Text 'root\r'
    & $ci --socket $sock idle 6 | Out-Null

    # direct keys: é É ç Ç » «, then dead keys: ^e "u `a ´e ^space
    Send-Text 'echo '
    Send-Key 1C; Send-Shifted 1C; Send-Key 1D; Send-Shifted 1D; Send-Key 3C; Send-Shifted 3C
    Send-Text ' '
    Send-Key 1E;      Send-Text 'e'
    Send-Shifted 1E;  Send-Text 'u'
    Send-Key 2E;      Send-Text 'a'
    Send-Shifted 2E;  Send-Text 'e'
    Send-Shifted 1E;  Send-Text 'O'
    Send-Key 1E;      Send-Text ' '
    Send-Text '\r'
    & $ci --socket $sock idle 3 | Out-Null

    # special keys, captured raw: Help, ACTION L/R, trackball keys, Pause
    Send-Text 'cat > /tmp/k\r'
    & $ci --socket $sock idle 2 | Out-Null
    Send-Key 3D; Send-Key 45; Send-Key 52; Send-Key 46; Send-Key 51; Send-Key 3E
    Send-Text '\r'
    & $ci --socket $sock key 0 21 | Out-Null; Send-Text 'd'; & $ci --socket $sock key 0 A1 | Out-Null
    & $ci --socket $sock idle 2 | Out-Null
    Send-Text 'hd /tmp/k\r'
    & $ci --socket $sock idle 4 | Out-Null

    & $ci --socket $sock screen 0
    if ($Png) {
        $ppm = [IO.Path]::ChangeExtension($Png, '.ppm')
        & $ci --socket $sock screenshot 0 $ppm | Out-Null
        & (Join-Path $PSScriptRoot 'ppm2png.ps1') $ppm $Png
    }
    & $ci --socket $sock quit | Out-Null
} finally {
    Start-Sleep -Milliseconds 500
    if (-not $srv.HasExited) { Stop-Process $srv -Force }
}
