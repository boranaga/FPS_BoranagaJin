# Combine preview renders into one labelled contact sheet.
Add-Type -AssemblyName System.Drawing
$names = 'OxygenRack','CryoPod','HydroponicsRack','HoloTable','ReactorCore','MedScanBed','CommDish','EVAChargeStation','VentFan','MaintDrone','AirlockHatch','ServerRack'
$cell = 480
$sheet = New-Object System.Drawing.Bitmap ($cell * 4), ($cell * 3)
$g = [System.Drawing.Graphics]::FromImage($sheet)
$g.InterpolationMode = 'HighQualityBicubic'
$font = New-Object System.Drawing.Font 'Segoe UI', 18, ([System.Drawing.FontStyle]::Bold)
for ($i = 0; $i -lt $names.Count; $i++) {
    $img = [System.Drawing.Image]::FromFile("$PSScriptRoot\preview\$($names[$i]).png")
    $x = ($i % 4) * $cell; $y = [math]::Floor($i / 4) * $cell
    $g.DrawImage($img, $x, $y, $cell, $cell)
    $g.DrawString("$($i + 1). $($names[$i])", $font, [System.Drawing.Brushes]::White, $x + 12, $y + 10)
    $img.Dispose()
}
$sheet.Save("$PSScriptRoot\preview\_sheet.png")
$g.Dispose(); $sheet.Dispose()
