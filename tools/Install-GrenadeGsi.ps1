param([Parameter(Mandatory=$true)][string]$GameDirectory)
$ErrorActionPreference='Stop'
$cfg=Join-Path $GameDirectory 'csgo\cfg'
if(!(Test-Path -LiteralPath (Join-Path $GameDirectory 'bin\win64\cs2.exe')) -or
   !(Test-Path -LiteralPath $cfg -PathType Container)) {throw 'Expected the installed CS2 game directory'}
$local=Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'ArcticCS2'
New-Item -ItemType Directory -Force $local | Out-Null
$tokenFile=Join-Path $local 'gsi-token.txt'
$token=if(Test-Path -LiteralPath $tokenFile){([IO.File]::ReadAllText($tokenFile)).Trim()}else{''}
if($token -notmatch '^[0-9a-f]{32}$') {
    $token=[Guid]::NewGuid().ToString('N')
    [IO.File]::WriteAllText($tokenFile,$token)
}
$output=Join-Path $cfg 'gamestate_integration_arctic.cfg'
if(Test-Path -LiteralPath $output) {
    Copy-Item -LiteralPath $output -Destination ($output+'.before-grenade-collision') -Force
}
$text=@"
"Arctic CS2"
{
 "uri" "http://127.0.0.1:3000/"
 "timeout" "5.0"
 "buffer" "0.1"
 "throttle" "0.1"
 "heartbeat" "1.0"
 "auth" { "token" "$token" }
 "data"
 {
  "provider" "1"
  "map" "1"
  "round" "1"
  "player_id" "1"
  "player_state" "1"
 }
}
"@
[IO.File]::WriteAllText($output,$text,[Text.Encoding]::ASCII)
Write-Output 'Installed Arctic loopback map feed; restart CS2 to load this configuration.'
