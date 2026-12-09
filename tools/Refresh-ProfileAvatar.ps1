# Standalone opt-in public avatar refresh. No access to Steam or game processes.
[CmdletBinding()]
param(
    [string]$SteamId = $env:ARCTIC_PROFILE_STEAMID,
    [string]$AssetRoot = (Split-Path -Parent $PSScriptRoot)
)
$ErrorActionPreference = 'Stop'
if ($SteamId -notmatch '^[0-9]{17}$') {
    throw 'Set ARCTIC_PROFILE_STEAMID to your own 17-digit SteamID64.'
}
if ([string]::IsNullOrWhiteSpace($env:STEAM_WEB_API_KEY)) {
    throw 'Set STEAM_WEB_API_KEY locally to your own Steam user API key. Never share or commit it.'
}
$folder = Join-Path $AssetRoot 'assets'
if (-not (Test-Path -LiteralPath $folder -PathType Container)) {
    throw 'The specified asset root does not contain an assets directory.'
}
$destination = Join-Path $folder 'profile-avatar.png'
$temporary = Join-Path $folder ([IO.Path]::GetRandomFileName() + '.png')
$download = Join-Path ([IO.Path]::GetTempPath()) ([IO.Path]::GetRandomFileName())
try {
    $endpoint = "https://api.steampowered.com/ISteamUser/GetPlayerSummaries/v2/?steamids=$SteamId"
    $response = Invoke-RestMethod -Uri $endpoint -Headers @{'x-webapi-key'=$env:STEAM_WEB_API_KEY} -TimeoutSec 10 -MaximumRedirection 0
    $player = @($response.response.players | Where-Object { $_.steamid -eq $SteamId }) | Select-Object -First 1
    if (-not $player -or -not $player.avatarfull) { throw 'Avatar unavailable.' }
    $avatar = [uri]$player.avatarfull
    $allowed = @('avatars.steamstatic.com','avatars.akamai.steamstatic.com','avatars.cloudflare.steamstatic.com','steamcdn-a.akamaihd.net','cdn.akamai.steamstatic.com','cdn.cloudflare.steamstatic.com','media.steampowered.com')
    if ($avatar.Scheme -ne 'https' -or $avatar.Port -ne 443 -or $avatar.UserInfo -or $allowed -notcontains $avatar.Host) {
        throw 'Unexpected avatar address.'
    }
    Invoke-WebRequest -UseBasicParsing -Uri $avatar -OutFile $download -TimeoutSec 10 -MaximumRedirection 0
    if ((Get-Item -LiteralPath $download).Length -gt 2097152) { throw 'Avatar too large.' }
    Add-Type -AssemblyName System.Drawing
    $image = [Drawing.Image]::FromFile($download)
    try {
        if ($image.Width -lt 1 -or $image.Height -lt 1 -or $image.Width -gt 1024 -or $image.Height -gt 1024) {
            throw 'Unexpected avatar dimensions.'
        }
        $image.Save($temporary, [Drawing.Imaging.ImageFormat]::Png)
    } finally { $image.Dispose() }
    Move-Item -LiteralPath $temporary -Destination $destination -Force
    Write-Host 'Public avatar refreshed. Restart the standalone preview to load it.'
} catch {
    # Never print request headers or the API key.
    Write-Warning 'Avatar refresh failed. Existing avatar (if any) was preserved.'
    exit 1
} finally {
    Remove-Item -LiteralPath $download,$temporary -Force -ErrorAction SilentlyContinue
}
