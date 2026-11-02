param([string]$OutputDirectory = "$PSScriptRoot/../generated/embedded-assets")
$ErrorActionPreference = 'Stop'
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
    $name = 'ARCTIC_' + ($relative.ToUpperInvariant() -replace '[^A-Z0-9]', '_')
    $escapedPath = $resourcePath.Replace('\', '\\')
    $entries.Add(('{0} 10 "{1}"' -f $name, $escapedPath))
}
$rcPath = Join-Path $destination 'ArcticAssets.rc'
$content = ($entries -join "`r`n") + "`r`n"
if (!(Test-Path -LiteralPath $rcPath) -or [IO.File]::ReadAllText($rcPath) -ne $content) {
    [IO.File]::WriteAllText($rcPath, $content, [Text.UTF8Encoding]::new($false))
}
Write-Host "Embedded $($files.Count) offline assets (original catalogue artwork preserved)."
