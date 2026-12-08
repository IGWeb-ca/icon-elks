# Builds hello.bin and puts it on a blank 10 MB LEXICON hard-disk image that the
# ICON boot ROM will boot from. Usage: .\make-disk.ps1 [-Out ..\..\disks\work\hello-10mb.img]
param(
    [string]$Out = (Join-Path $PSScriptRoot '..\..\disks\work\hello-10mb.img')
)
$ErrorActionPreference = 'Stop'
$nasm = Join-Path $PSScriptRoot '..\..\tools\nasm-2.16.03\nasm.exe'
$src  = Join-Path $PSScriptRoot 'hello.asm'
$bin  = Join-Path $PSScriptRoot 'hello.bin'
& $nasm -f bin -o $bin $src
if ($LASTEXITCODE -ne 0) { throw 'nasm failed' }

$code = [IO.File]::ReadAllBytes($bin)
$count = [int][Math]::Ceiling($code.Length / 512)
if ($count -gt 16) { throw "hello.bin is $count sectors; the loader area is 16" }

# 10 MB drive as hdformat makes it: 306 cylinders x 4 heads x 17 sectors
$heads = 4; $spt = 17; $total = 306 * $heads * $spt
$img = New-Object byte[] ($total * 512)

function Put16([byte[]]$b, [int]$o, [int]$v) { $b[$o] = $v -band 0xFF; $b[$o+1] = ($v -shr 8) -band 0xFF }
function Put32([byte[]]$b, [int]$o, [long]$v) { for ($i = 0; $i -lt 4; $i++) { $b[$o+$i] = ($v -shr (8*$i)) -band 0xFF } }

# Block 1 (sector 0): drive record
Put16 $img 0x02 2            # loader: first block (1-based)
Put16 $img 0x04 $count       # loader: block count
$img[0x10] = 2; $img[0x11] = 1; $img[0x12] = 0; $img[0x13] = $heads
Put32 $img 0x14 $total
Put32 $img 0x18 ($heads * $spt)
Put16 $img 0x1C $spt
Put16 $img 0x1E 0
Put32 $img 0x20 0
Put32 $img 0x24 2
$img[0x2F] = 3
$img[0x1FE] = 0x55; $img[0x1FF] = 0xAA

[Array]::Copy($code, 0, $img, 512, $code.Length)   # block 2 onwards
$dir = Split-Path $Out
if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Force $dir | Out-Null }
[IO.File]::WriteAllBytes($Out, $img)
"hello.bin: $($code.Length) bytes, $count sectors -> $Out"
