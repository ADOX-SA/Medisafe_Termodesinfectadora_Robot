Add-Type -AssemblyName System.Drawing
$privateFonts = New-Object System.Drawing.Text.PrivateFontCollection
$privateFonts.AddFontFile((Join-Path $PSScriptRoot 'Roboto-Variable.ttf'))
$roboto = $privateFonts.Families[0]

$basePath = 'C:\Users\ADOX\Desktop\Electronica_I-D\MATIAS PROGRAMAS\4.6_Reprocesadora_Endoscopios\Varios\PantallasNextion\Salidas\PantallasNextion_800x480----12.png'
$outputDir = 'C:\Users\ADOX\Desktop\Electronica_I-D\MATIAS PROGRAMAS\4.6_Reprocesadora_Endoscopios\Medisafe_Termodesinfectadora\output\images'
New-Item -ItemType Directory -Force -Path $outputDir | Out-Null

$rowsCommon = @(
    @('Prelavado', 'min', '3', '0', '3', '3', '3', '3'),
    @('Detergente', 'ml', '360', '360', '360', '360', '360', '360'),
    @('Temp. lavado', '°C', '40', '40', '40', '40', '40', '40'),
    @('Desgasificado', 'min', '3', '3', '3', '3', '3', '3'),
    @('Tiempo lavado', 'min', '5', '10', '20', '5', '10', '20'),
    @('Temp. enjuague', '°C', '60', '60', '60', '60', '60', '60'),
    @('Tiempo enjuague', 'min', '2', '2', '2', '2', '2', '2')
)

function New-NextionTable {
    param(
        [string]$Title,
        [string[]]$DisinfectionTemperature,
        [string[]]$DisinfectionTime,
        [string[]]$TotalTime,
        [string]$OutputPath
    )

    $source = [System.Drawing.Bitmap]::FromFile($basePath)
    if (($source.Width -ne 800) -or ($source.Height -ne 480)) {
        $source.Dispose()
        throw 'La imagen base no mide 800x480.'
    }

    $bitmap = [System.Drawing.Bitmap]$source.Clone()
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    $graphics.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::None
    $graphics.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit

    $blue = [System.Drawing.Color]::FromArgb(43, 107, 161)
    $headerBlue = [System.Drawing.Color]::FromArgb(31, 91, 143)
    $central = [System.Drawing.Color]::FromArgb(215, 235, 240)
    $alternate = [System.Drawing.Color]::FromArgb(193, 218, 232)
    $textColor = [System.Drawing.Color]::FromArgb(10, 39, 72)
    $white = [System.Drawing.Color]::White

    $fontHeader = New-Object System.Drawing.Font($roboto, 14, ([System.Drawing.FontStyle]::Bold), [System.Drawing.GraphicsUnit]::Pixel)
    $fontCell = New-Object System.Drawing.Font($roboto, 13, ([System.Drawing.FontStyle]::Regular), [System.Drawing.GraphicsUnit]::Pixel)

    $center = New-Object System.Drawing.StringFormat
    $center.Alignment = [System.Drawing.StringAlignment]::Center
    $center.LineAlignment = [System.Drawing.StringAlignment]::Center
    $left = New-Object System.Drawing.StringFormat
    $left.Alignment = [System.Drawing.StringAlignment]::Near
    $left.LineAlignment = [System.Drawing.StringAlignment]::Center

    $graphics.FillRectangle((New-Object System.Drawing.SolidBrush($central)), 5, 58, 790, 359)
    $graphics.FillRectangle((New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(142, 178, 207))), 5, 5, 70, 47)
    $headers = @('Parámetro', 'Unidad', 'P1', 'P2', 'P3', 'P4', 'P5', 'P6')
    $rows = @($rowsCommon)
    $rows += ,(@('Temp. desinfección', '°C') + $DisinfectionTemperature)
    $rows += ,(@('Tiempo desinfección', 'min') + $DisinfectionTime)
    $rows += ,(@('Tiempo total típico', 'min') + $TotalTime)

    $xPositions = @(15, 245, 335, 410, 485, 560, 635, 710, 785)
    $tableY = 69
    $headerHeight = 27
    $rowHeight = 27
    $pen = New-Object System.Drawing.Pen($blue, 1)
    $graphics.FillRectangle((New-Object System.Drawing.SolidBrush($headerBlue)), 15, $tableY, 770, $headerHeight)

    for ($column = 0; $column -lt 8; $column++) {
        $rect = New-Object System.Drawing.RectangleF($xPositions[$column], $tableY, ($xPositions[$column + 1] - $xPositions[$column]), $headerHeight)
        $format = if ($column -eq 0) { $left } else { $center }
        $drawRect = if ($column -eq 0) { New-Object System.Drawing.RectangleF(($rect.X + 7), $rect.Y, ($rect.Width - 7), $rect.Height) } else { $rect }
        $graphics.DrawString($headers[$column], $fontHeader, (New-Object System.Drawing.SolidBrush($white)), $drawRect, $format)
    }

    for ($row = 0; $row -lt $rows.Count; $row++) {
        $y = $tableY + $headerHeight + ($row * $rowHeight)
        $fill = if (($row % 2) -eq 0) { $central } else { $alternate }
        $graphics.FillRectangle((New-Object System.Drawing.SolidBrush($fill)), 15, $y, 770, $rowHeight)
        for ($column = 0; $column -lt 8; $column++) {
            $rect = New-Object System.Drawing.RectangleF($xPositions[$column], $y, ($xPositions[$column + 1] - $xPositions[$column]), $rowHeight)
            $format = if ($column -eq 0) { $left } else { $center }
            $drawRect = if ($column -eq 0) { New-Object System.Drawing.RectangleF(($rect.X + 7), $rect.Y, ($rect.Width - 7), $rect.Height) } else { $rect }
            $graphics.DrawString($rows[$row][$column], $fontCell, (New-Object System.Drawing.SolidBrush($textColor)), $drawRect, $format)
        }
    }

    $tableBottom = $tableY + $headerHeight + ($rows.Count * $rowHeight)
    for ($column = 0; $column -le 8; $column++) {
        $graphics.DrawLine($pen, $xPositions[$column], $tableY, $xPositions[$column], $tableBottom)
    }
    $graphics.DrawLine($pen, 15, $tableY, 785, $tableY)
    $graphics.DrawLine($pen, 15, ($tableY + $headerHeight), 785, ($tableY + $headerHeight))
    for ($row = 1; $row -le $rows.Count; $row++) {
        $y = $tableY + $headerHeight + ($row * $rowHeight)
        $graphics.DrawLine($pen, 15, $y, 785, $y)
    }

    $temporaryOutput = "$OutputPath.new.png"
    $bitmap.Save($temporaryOutput, [System.Drawing.Imaging.ImageFormat]::Png)

    $pen.Dispose()
    $center.Dispose()
    $left.Dispose()
    $fontHeader.Dispose()
    $fontCell.Dispose()
    $graphics.Dispose()
    $bitmap.Dispose()
    $source.Dispose()
    Move-Item -LiteralPath $temporaryOutput -Destination $OutputPath -Force
}

New-NextionTable -Title 'PROGRAMAS ESTÁNDAR' `
    -DisinfectionTemperature @('0', '0', '0', '90', '90', '90') `
    -DisinfectionTime @('1', '0', '1', '1', '1', '1') `
    -TotalTime @('40', '10', '50', '55', '60', '70') `
    -OutputPath (Join-Path $outputDir 'Medisafe_Programas_Estandar_800x480.png')

New-NextionTable -Title 'PROGRAMAS ROBOT' `
    -DisinfectionTemperature @('0', '0', '0', '91', '91', '91') `
    -DisinfectionTime @('1', '0', '1', '3', '3', '3') `
    -TotalTime @('45', '10', '60', '65', '70', '80') `
    -OutputPath (Join-Path $outputDir 'Medisafe_Programas_Robot_800x480.png')
