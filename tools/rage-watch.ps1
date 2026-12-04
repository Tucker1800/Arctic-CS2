# rage-watch.ps1 — live monitor for the Arctic rage bot test loop.
# Usage:  powershell -ExecutionPolicy Bypass -File .\rage-watch.ps1
# Keys:   [d] dump rage-diag.txt    [c] recent cs2 crash events    [q] quit

$ErrorActionPreference = 'SilentlyContinue'
$dataDir    = Join-Path $env:LOCALAPPDATA 'ArcticCS2'
$heartbeat  = Join-Path $dataDir  'rage-heartbeat.txt'
$diag       = Join-Path $dataDir  'rage-diag.txt'
$crashLog   = Join-Path $env:TEMP 'arctic_early.log'

function Read-Heartbeat {
    $h = @{}
    if (Test-Path $heartbeat) {
        foreach ($line in Get-Content $heartbeat) {
            $i = $line.IndexOf('=')
            if ($i -gt 0) { $h[$line.Substring(0, $i)] = $line.Substring($i + 1) }
        }
    }
    return $h
}

function Get-StatusColor([string]$s) {
    if     ($s -match 'firing')            { 'Green' }
    elseif ($s -match 'stopping')          { 'Yellow' }
    elseif ($s -match 'armed|paused')     { 'Cyan' }
    elseif ($s -match '0 targets|no solution') { 'DarkYellow' }
    elseif ($s -match 'failed|bypass|no schema|unresolved|null') { 'Red' }
    else                                  { 'Gray' }
}

function Show-Diag {
    Clear-Host
    if (Test-Path $diag) {
        Write-Host "=== rage-diag.txt ($((Get-Item $diag).LastWriteTime)) ===`n" -ForegroundColor White
        Get-Content $diag
    } else {
        Write-Host "No diag file yet — hold F11 in game once spawned and stable." -ForegroundColor Yellow
    }
    Write-Host "`nPress any key to return to the monitor..." -ForegroundColor DarkGray
    [Console]::ReadKey($true) | Out-Null
}

function Show-Crashes {
    Clear-Host
    Write-Host "=== cs2.exe application errors (last 5) ===`n" -ForegroundColor White
    $events = Get-WinEvent -FilterHashtable @{LogName='Application'; ProviderName='Application Error'} -MaxEvents 5 |
        Where-Object { $_.Message -match 'cs2' }
    if ($events) {
        foreach ($e in $events) {
            $code = ($e.Message -split "`n" | Select-String 'Exception code').ToString().Trim()
            Write-Host ("{0}  {1}" -f $e.TimeCreated, $code) -ForegroundColor Red
        }
    } else {
        Write-Host "None found." -ForegroundColor Green
    }
    Write-Host "`nPress any key to return to the monitor..." -ForegroundColor DarkGray
    [Console]::ReadKey($true) | Out-Null
}

Clear-Host
Write-Host "Arctic rage monitor — [d] diag  [c] crashes  [q] quit`n" -ForegroundColor White

while ($true) {
    if ([Console]::KeyAvailable) {
        $k = [Console]::ReadKey($true)
        switch ($k.Key) {
            'D' { Show-Diag }
            'C' { Show-Crashes }
            'Q' { Clear-Host; return }
        }
    }

    $lines = New-Object System.Collections.Generic.List[string]
    $h = Read-Heartbeat

    $cs2 = Get-Process cs2 -ErrorAction SilentlyContinue
    $lines.Add(("{0,-22} {1}" -f 'cs2.exe:', $(if ($cs2) { "running (pid $($cs2.Id), responding=$($cs2.Responding))" } else { 'NOT RUNNING' })))

    if (-not $h.Count) {
        $lines.Add(("{0,-22} {1}" -f 'heartbeat:', 'missing — DLL not injected or Tick() not reached'))
    }
    else {
        $age = if (Test-Path $heartbeat) { (Get-Date) - (Get-Item $heartbeat).LastWriteTime } else { [timespan]::maxValue }
        $fresh = $age.TotalSeconds -lt 15
        $lines.Add(("{0,-22} {1}" -f 'heartbeat age:', "$([int]$age.TotalSeconds)s $(if ($fresh) { '(live)' } else { '(STALE - worker stalled or unloaded)' })"))

        $status = $h['status']
        $lines.Add(("{0,-22} {1}" -f 'status:', $status))
        $lines.Add(("{0,-22} {1}" -f 'ticks:', $h['ticks']))
        $lines.Add(("{0,-22} {1}" -f 'targets:', $h['targets']))
        $lines.Add(("{0,-22} {1}" -f 'stride:', $h['stride']))

        $aa    = $h['antiAim']
        $aaVal = $h['aaValid']
        $nr    = $h['noRecoil']
        $lines.Add(("{0,-22} {1}" -f 'antiAim / aaValid:', "$aa / $aaVal $(if ($aa -eq '1' -and $aaVal -ne '1') { '(ON but never computed - frame hook missing?)' })"))
        $lines.Add(("{0,-22} {1}" -f 'noRecoil:', $nr))
        $lines.Add(("{0,-22} {1}" -f 'rageEnabled / mode:', "$($h['rageEnabled']) / $($h['mode'])"))
        $lines.Add(("{0,-22} {1}" -f 'occlusion:', $h['occlusion']))
    }

    if (Test-Path $diag) {
        $dage = [int]((Get-Date) - (Get-Item $diag).LastWriteTime).TotalSeconds
        $lines.Add(("{0,-22} {1}" -f 'diag file:', "${dage}s old $(if ($dage -lt 60) { '(fresh)' } else { '(hold F11 in game to refresh)' })"))
    }

    if (Test-Path $crashLog) {
        $cage = (Get-Date) - (Get-Item $crashLog).LastWriteTime
        if ($cage.TotalMinutes -lt 30) {
            $last = (Get-Content $crashLog | Select-Object -Last 1)
            $lines.Add('')
            $lines.Add("CRASH LOG (last 30 min): $last")
        }
    }

    # Redraw without flicker: home the cursor, pad each line to clear remnants.
    [Console]::SetCursorPosition(0, 2)
    foreach ($line in $lines) {
        $padded = $line.PadRight([Console]::WindowWidth - 1)
        if ($line -match 'CRASH LOG') { Write-Host $padded -ForegroundColor Red }
        elseif ($line -match '^status:') { Write-Host $padded -ForegroundColor (Get-StatusColor $status) }
        elseif ($line -match 'STALE|NOT RUNNING|frame hook missing') { Write-Host $padded -ForegroundColor Yellow }
        elseif ($line -match 'live|fresh|running \(pid') { Write-Host $padded -ForegroundColor Green }
        else { Write-Host $padded -ForegroundColor Gray }
    }

    Start-Sleep -Milliseconds 500
}
