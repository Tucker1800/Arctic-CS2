param([switch]$DryRun)

. (Join-Path $PSScriptRoot '00_common.ps1')

$root  = Get-RepoRoot
$cppRel = 'src\visuals\esp\Spectator_esp.cpp'
$hRel   = 'src\visuals\esp\Spectator_esp.h'
$projs  = Get-ChildItem $root -Filter *.vcxproj -File -Recurse |
          Where-Object { $_.FullName -notmatch '\\_patch\\' }

if ($projs.Count -eq 0) {
    $cm = Join-Path $root 'CMakeLists.txt'
    if (Test-Path $cm) {
        $t = [IO.File]::ReadAllText($cm)
        if ($t -match 'file\s*\(\s*GLOB') {
            Write-Host '[ok] CMake uses GLOB - no registration needed' -ForegroundColor Green
        } else {
            Write-Host '[MANUAL] CMakeLists uses an explicit source list.' -ForegroundColor Yellow
            Write-Host '         Add these two lines to the project target:' -ForegroundColor Yellow
            Write-Host ('         target_sources(${PROJECT_NAME} PRIVATE "{0}" "{1}")' -f ($cppRel -replace '\\','/'), ($hRel -replace '\\','/'))
        }
    } else {
        Write-Host '[MANUAL] No .vcxproj and no CMakeLists.txt found.' -ForegroundColor Yellow
    }
    return
}

foreach ($p in $projs) {
    $t = [IO.File]::ReadAllText($p.FullName)
    $nl = Get-Newline $t
    $changed = $false

    if ($t -notmatch 'Spectator_esp\.cpp') {
        $m = [regex]::Match($t, '(?m)^[ \t]*<ClCompile[ \t]+Include="[^"]+"')
        if (-not $m.Success) { Write-Host ("[warn] no ClCompile in {0}" -f $p.Name) -ForegroundColor Yellow; continue }
        $indent = Get-Indent $m.Value
        $line = $indent + '<ClCompile Include="' + $cppRel + '" />' + $nl
        $t = $t.Insert($m.Index, $line)
        $changed = $true
        Write-Host ("[ok] added ClCompile -> {0}" -f $p.Name) -ForegroundColor Green
    } else {
        Write-Host ("[ok] ClCompile already present in {0}" -f $p.Name) -ForegroundColor DarkGray
    }

    if ($t -notmatch 'Spectator_esp\.h') {
        $m = [regex]::Match($t, '(?m)^[ \t]*<ClInclude[ \t]+Include="[^"]+"')
        if ($m.Success) {
            $indent = Get-Indent $m.Value
            $line = $indent + '<ClInclude Include="' + $hRel + '" />' + $nl
            $t = $t.Insert($m.Index, $line)
            $changed = $true
            Write-Host ("[ok] added ClInclude -> {0}" -f $p.Name) -ForegroundColor Green
        }
    }

    if ($changed) {
        if ($DryRun) { Write-Host ("[dry] would save {0}" -f $p.Name) -ForegroundColor DarkYellow }
        else {
            Copy-Item $p.FullName ($p.FullName + '.bak') -Force
            [IO.File]::WriteAllText($p.FullName, $t, [Text.UTF8Encoding]::new($false))
        }
    }
}
