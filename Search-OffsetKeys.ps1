$ErrorActionPreference = 'Continue'
$root = (Get-Location).Path
$files = @(Get-ChildItem -Path $root -Recurse -File -Filter *.json -ErrorAction SilentlyContinue |
           Where-Object { $_.Length -lt 16MB })
Write-Host ("json files: " + $files.Count)
foreach ($f in $files) {
    $text = [System.IO.File]::ReadAllText($f.FullName)
    $names = [regex]::Matches($text, '"name"\s*:\s*"([^"]+)"') |
             ForEach-Object { $_.Groups[1].Value } |
             Where-Object { $_ -match 'artic|esourc|recache|ffect|Particle' } |
             Select-Object -Unique
    if ($names) {
        Write-Host ("`n" + $f.FullName.Replace($root, '')) -ForegroundColor Cyan
        foreach ($n in $names) { Write-Host ('  ' + $n) -ForegroundColor Green }
    }
}
$text = [System.IO.File]::ReadAllText((Join-Path $root 'Runtime-Offsets.json'))
Write-Host "`ntotal rows in root Runtime-Offsets.json: $(([regex]::Matches($text, '\"sig\"')).Count)" -ForegroundColor Yellow
