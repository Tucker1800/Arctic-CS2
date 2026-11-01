param([string]$OutputDirectory = "$PSScriptRoot/../generated/embedded-assets")
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$sourceRoot = [IO.Path]::GetFullPath("$PSScriptRoot/..")
$destination = [IO.Path]::GetFullPath($OutputDirectory)
[IO.Directory]::CreateDirectory($destination) | Out-Null
$entries = [Collections.Generic.List[string]]::new()
$entries.Add('#pragma code_page(65001)')
$entries.Add('// Generated offline resources. Originals remain unchanged.')
$files = @('Fonts/Ubuntu-Regular.ttf', 'Fonts/Ubuntu-Bold.ttf',
    'catalogue/weapons.tsv', 'catalogue/skins.tsv',
    'assets/esp-tactical-scene.png', 'assets/esp-courtyard.png',
    'assets/menu/arctic_navy_header_background.png')
$files += @(Get-ChildItem -LiteralPath "$sourceRoot/assets/catalogue-cache" -File |
    Sort-Object Name | ForEach-Object { 'assets/catalogue-cache/' + $_.Name })
foreach ($relative in $files) {
    $inputPath = Join-Path $sourceRoot $relative
    if (!(Test-Path -LiteralPath $inputPath -PathType Leaf)) { throw "Missing asset: $relative" }
    $resourcePath = $inputPath
    if ($relative.StartsWith('assets/catalogue-cache/')) {
        $resourcePath = Join-Path $destination ([IO.Path]::GetFileName($relative) + '.png')
        if (!(Test-Path -LiteralPath $resourcePath) -or
            (Get-Item -LiteralPath $inputPath).LastWriteTimeUtc -gt (Get-Item -LiteralPath $resourcePath).LastWriteTimeUtc) {
            $image = [Drawing.Image]::FromFile($inputPath)
            try {
                $scale = [Math]::Min(1.0, 128.0 / [Math]::Max($image.Width, $image.Height))
                $width = [Math]::Max(1, [int][Math]::Round($image.Width * $scale))
                $height = [Math]::Max(1, [int][Math]::Round($image.Height * $scale))
                $bitmap = [Drawing.Bitmap]::new($width, $height, [Drawing.Imaging.PixelFormat]::Format32bppArgb)
                try {
                    $graphics = [Drawing.Graphics]::FromImage($bitmap)
                    try {
                        $graphics.CompositingMode = [Drawing.Drawing2D.CompositingMode]::SourceCopy
                        $graphics.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
                        $graphics.DrawImage($image, 0, 0, $width, $height)
                    } finally { $graphics.Dispose() }
                    $bitmap.Save($resourcePath, [Drawing.Imaging.ImageFormat]::Png)
                } finally { $bitmap.Dispose() }
            } finally { $image.Dispose() }
        }
        # Keep the original compressed file when it is smaller than the resized PNG.
        if ((Get-Item -LiteralPath $inputPath).Length -lt (Get-Item -LiteralPath $resourcePath).Length) {
            $resourcePath = $inputPath
        }
    }
    $name = 'ARCTIC_' + ($relative.ToUpperInvariant() -replace '[^A-Z0-9]', '_')
    $escapedPath = $resourcePath.Replace('\', '\\')
    $entries.Add(('{0} 10 "{1}"' -f $name, $escapedPath))
}
$rcPath = Join-Path $destination 'ArcticAssets.rc'
$content = ($entries -join "`r`n") + "`r`n"
if (!(Test-Path -LiteralPath $rcPath) -or [IO.File]::ReadAllText($rcPath) -ne $content) {
    [IO.File]::WriteAllText($rcPath, $content, [Text.UTF8Encoding]::new($false))
}
Write-Host "Embedded $($files.Count) offline assets (catalogue thumbnails capped at 128 pixels)."
