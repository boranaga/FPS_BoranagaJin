# Labelled contact sheet for one batch: sheet_batch.ps1 -Batch b2 -Start 13
param([string]$Batch, [int]$Start = 1)
Add-Type -AssemblyName System.Drawing
$files = @(Get-ChildItem "$PSScriptRoot\preview\$Batch\*.png" | Sort-Object LastWriteTime)
$cell = 360
$sheet = New-Object System.Drawing.Bitmap ($cell * 4), ($cell * [math]::Ceiling($files.Count / 4))
$g = [System.Drawing.Graphics]::FromImage($sheet)
$g.InterpolationMode = 'HighQualityBicubic'
$font = New-Object System.Drawing.Font 'Segoe UI', 15, ([System.Drawing.FontStyle]::Bold)
for ($i = 0; $i -lt $files.Count; $i++) {
    $img = [System.Drawing.Image]::FromFile($files[$i].FullName)
    $x = ($i % 4) * $cell; $y = [math]::Floor($i / 4) * $cell
    $g.DrawImage($img, $x, $y, $cell, $cell)
    $g.DrawString("$($Start + $i). $($files[$i].BaseName)", $font, [System.Drawing.Brushes]::White, $x + 8, $y + 6)
    $img.Dispose()
}
$sheet.Save("$PSScriptRoot\preview\_sheet_$Batch.png")
$g.Dispose(); $sheet.Dispose()
