# Builds the three disk images for a GitHub Release, in disks\release:
#   LEXICON-ELKS-fileserver.img  the fileserver's hard disk: ICON BIOS, ELKS, netbootd,
#                           every program, and the workstation disk it serves
#   ICON-ELKS-workstation.img    that workstation disk on its own (a 3.5 MB hard disk, ELKS)
#   ICON2-ELKS-standalone.img   the hard disk of an ICON2 on its own: ELKS and every
#                           program, without the boot server
# Needs the ELKS build (os/elks, see the top README) and WSL.
#   .\make-release.ps1 [-Out ..\..\disks\release]
param([string]$Out = (Join-Path $PSScriptRoot '..\..\disks\release'))
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path $Out).Path
$bios = Join-Path $PSScriptRoot '..\iconbios'
$nasm = Join-Path $PSScriptRoot '..\..\tools\nasm-2.16.03\nasm.exe'

& $nasm -f bin -DNET -i "$bios\" -o (Join-Path $bios 'ws_boot.bin') (Join-Path $bios 'iconbios.asm')
if ($LASTEXITCODE -ne 0) { throw 'nasm failed' }
$wslHere = (wsl wslpath -a ($PSScriptRoot -replace '\\', '/')).Trim()
wsl bash "$wslHere/make-images.sh"
if ($LASTEXITCODE -ne 0) { throw 'make-images.sh failed' }
& (Join-Path $bios 'make-disk.ps1') -Hd (Join-Path $PSScriptRoot 'fileserver-hd.img') `
    -Out (Join-Path $Out 'LEXICON-ELKS-fileserver.img')
& (Join-Path $bios 'make-disk.ps1') -Hd (Join-Path $PSScriptRoot 'standalone-hd.img') `
    -Out (Join-Path $Out 'ICON2-ELKS-standalone.img')
Copy-Item (Join-Path $PSScriptRoot 'ICON-ELKS-workstation.img') (Join-Path $Out 'ICON-ELKS-workstation.img') -Force
Get-ChildItem $Out -Filter *.img | ForEach-Object {
    '{0}  {1,10} bytes  SHA-256 {2}' -f $_.Name, $_.Length, (Get-FileHash $_.FullName -Algorithm SHA256).Hash
}
