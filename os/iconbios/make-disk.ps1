# Builds a LEXICON hard-disk image that boots ELKS (or any PC-style OS) through
# ICON BIOS. The disk holds, after the ICON drive record and the 8 KB BIOS:
#   -Hd     a hard-disk image, served as BIOS drive C: (80h)
#   -Floppy a 720 KB diskette image, served as BIOS drive A: (00h)
# Give either or both; -Boot picks which one INT 19h boots (default C: if given).
#
#   .\make-disk.ps1 -Hd ..\elks\image\hd32-icon.img -Out ..\..\disks\work\elks-icon.img
param(
    [string]$Hd,
    [int]$HdSpt = 63, [int]$HdHeads = 16,
    [string]$Floppy,
    [ValidateSet('A','C','')] [string]$Boot = '',
    [Parameter(Mandatory)] [string]$Out
)
$ErrorActionPreference = 'Stop'
if (-not $Hd -and -not $Floppy) { throw 'give -Hd and/or -Floppy' }
if (-not $Boot) { $Boot = if ($Hd) { 'C' } else { 'A' } }

$nasm = Join-Path $PSScriptRoot '..\..\tools\nasm-2.16.03\nasm.exe'
$bin  = Join-Path $PSScriptRoot 'iconbios.bin'
& $nasm -f bin -i "$PSScriptRoot\" -o $bin (Join-Path $PSScriptRoot 'iconbios.asm')
if ($LASTEXITCODE -ne 0) { throw 'nasm failed' }
$bios = [IO.File]::ReadAllBytes($bin)
if ($bios.Length -ne 8192) { throw 'iconbios.bin must be 8 KB' }

$hdBytes = if ($Hd) { [IO.File]::ReadAllBytes((Resolve-Path $Hd)) } else { $null }
$fdBytes = if ($Floppy) { [IO.File]::ReadAllBytes((Resolve-Path $Floppy)) } else { $null }
if ($fdBytes -and $fdBytes.Length -gt 1440 * 512) { throw 'drive A: image larger than 720 KB' }

# physical layout in 0-based blocks
$next = 17
$fdBase = 0; $fdTotal = 0
if ($fdBytes) { $fdBase = $next; $fdTotal = 1440; $next += 1440 }
$hdBase = 0; $hdTotal = 0; $hdCyls = 0
if ($hdBytes) {
    $hdBase = $next
    $hdCyls = [int][Math]::Floor($hdBytes.Length / 512 / ($HdSpt * $HdHeads))
    $hdTotal = $hdCyls * $HdSpt * $HdHeads
    $next += $hdTotal
}
# the ICON drive: 8 heads x 17 sectors, as many cylinders as needed (+1 spare)
$heads = 8; $spt = 17
$cyls = [int][Math]::Ceiling($next / ($heads * $spt)) + 1
$total = $cyls * $heads * $spt
$img = New-Object byte[] ($total * 512)

function Put16([byte[]]$b, [int]$o, [int]$v) { $b[$o] = $v -band 0xFF; $b[$o+1] = ($v -shr 8) -band 0xFF }
function Put32([byte[]]$b, [int]$o, [long]$v) { for ($i = 0; $i -lt 4; $i++) { $b[$o+$i] = ($v -shr (8*$i)) -band 0xFF } }
# ICON drive record (block 1)
Put16 $img 0x02 2            # loader: first block (1-based)
Put16 $img 0x04 16           # loader: 16 blocks = 8 KB
$img[0x10] = 2; $img[0x11] = 1; $img[0x12] = 0; $img[0x13] = $heads
Put32 $img 0x14 $total
Put32 $img 0x18 ($heads * $spt)
Put16 $img 0x1C $spt
Put16 $img 0x1E 1            # first sector number: 1, which the ICON2 ROM wants (the ICON ROM ignores it)
Put32 $img 0x24 2
$img[0x2F] = 3
# ICON BIOS layout (+40h): 'ICBI', A: {base, total, cyls, heads, spt}, C: {...}, boot drive
[Text.Encoding]::ASCII.GetBytes('ICBI').CopyTo($img, 0x40)
Put32 $img 0x44 $fdBase; Put32 $img 0x48 $fdTotal; Put16 $img 0x4C 80; $img[0x4E] = 2; $img[0x4F] = 9
Put32 $img 0x50 $hdBase; Put32 $img 0x54 $hdTotal; Put16 $img 0x58 $hdCyls; $img[0x5A] = $HdHeads; $img[0x5B] = $HdSpt
$img[0x5C] = if ($Boot -eq 'C') { 0x80 } else { 0 }
$img[0x1FE] = 0x55; $img[0x1FF] = 0xAA

[Array]::Copy($bios, 0, $img, 512, 8192)
if ($fdBytes) { [Array]::Copy($fdBytes, 0, $img, $fdBase * 512, $fdBytes.Length) }
if ($hdBytes) { [Array]::Copy($hdBytes, 0, $img, $hdBase * 512, $hdTotal * 512) }
$dir = Split-Path $Out
if ($dir -and -not (Test-Path $dir)) { New-Item -ItemType Directory -Force $dir | Out-Null }
[IO.File]::WriteAllBytes($Out, $img)
"ICON disk: $cyls cyl x $heads heads x $spt spt; A: $fdTotal sectors at $fdBase; C: $hdTotal sectors ($hdCyls/$HdHeads/$HdSpt) at $hdBase; boots ${Boot}: -> $Out"
