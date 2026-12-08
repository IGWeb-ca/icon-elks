# icon-cc.ps1 - compile a C program for ELKS on the ICON from Windows, and copy
# it onto the ICON disk. Runs apps/tools/icon-cc.sh inside WSL (Ubuntu-24.04).
#
#   .\icon-cc.ps1 hello\hello.c                    # build hello\hello, copy to C:/root
#   .\icon-cc.ps1 hello\hello.c -NoCopy            # build only
#   .\icon-cc.ps1 foo.c bar.c -Out foo -Dir /usr/bin -Disk ..\disks\work\other.img
#
# Close icon-emu first: it keeps the disk image open while it runs.
param(
    [Parameter(Mandatory, Position = 0, ValueFromRemainingArguments)] [string[]]$Sources,
    [string]$Out,
    [string]$Disk = (Join-Path $PSScriptRoot '..\disks\work\elks-icon.img'),
    [string]$Dir = '/root',
    [switch]$NoCopy
)
$ErrorActionPreference = 'Stop'
function ConvertTo-WslPath([string]$p) {
    if (-not [IO.Path]::IsPathRooted($p)) { $p = Join-Path (Get-Location) $p }
    $full = [IO.Path]::GetFullPath($p)
    '/mnt/' + $full.Substring(0,1).ToLower() + ($full.Substring(2) -replace '\\','/')
}
$a = @((ConvertTo-WslPath (Join-Path $PSScriptRoot 'tools\icon-cc.sh')))
if ($Out) { $a += '-o', (ConvertTo-WslPath $Out) }
if (-not $NoCopy) { $a += '--disk', (ConvertTo-WslPath $Disk), '-d', $Dir }
foreach ($s in $Sources) { $a += if ($s.StartsWith('-')) { $s } else { ConvertTo-WslPath $s } }
& wsl -d Ubuntu-24.04 -- bash @a
if ($LASTEXITCODE -ne 0) { throw "icon-cc failed ($LASTEXITCODE)" }
