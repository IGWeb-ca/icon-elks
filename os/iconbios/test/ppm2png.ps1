# Converts a binary P6 PPM (as icon-ci screenshot writes) to PNG.
param([Parameter(Mandatory)] [string]$In, [Parameter(Mandatory)] [string]$Out)
Add-Type -AssemblyName System.Drawing
$b = [IO.File]::ReadAllBytes((Resolve-Path $In))
$hdr = [Text.Encoding]::ASCII.GetString($b, 0, [Math]::Min(64, $b.Length))
$m = [regex]::Match($hdr, '^P6\s+(\d+)\s+(\d+)\s+(\d+)\s')
if (-not $m.Success) { throw 'not a P6 PPM' }
$w = [int]$m.Groups[1].Value; $h = [int]$m.Groups[2].Value; $off = $m.Length
$bmp = New-Object System.Drawing.Bitmap $w, $h, ([System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
$rect = New-Object System.Drawing.Rectangle 0, 0, $w, $h
$data = $bmp.LockBits($rect, 'WriteOnly', $bmp.PixelFormat)
$row = New-Object byte[] ($data.Stride)
for ($y = 0; $y -lt $h; $y++) {
    $src = $off + $y * $w * 3
    for ($x = 0; $x -lt $w; $x++) {
        $i = $src + $x * 3
        $row[$x*3] = $b[$i+2]; $row[$x*3+1] = $b[$i+1]; $row[$x*3+2] = $b[$i]
    }
    [Runtime.InteropServices.Marshal]::Copy($row, 0, [IntPtr]($data.Scan0.ToInt64() + $y * $data.Stride), $data.Stride)
}
$bmp.UnlockBits($data)
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()
