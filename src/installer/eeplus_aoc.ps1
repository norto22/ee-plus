# @EEP_TITLE@ 3.9 - The Art of Conquest: the @EEP_RENDERER_NAME@ only (3.9.9: and the launcher, for its
# graphics settings and the game picker that switches between the copies of the game).
# The Art of Conquest (EE-AOC.exe) is a different game build: @EEP_NAME@'s menus, HUD, rules and the in-game
# tools that read the game's memory are made for Empire Earth and stay off there. What it can use is the
# renderer (Direct3D 11 graphics, anti-aliasing, shadows, the settings panel on F12): the game loads it as
# one more renderer ("@EEP_RENDERER_NAME@") from @EEP_DLL@ next to EE-AOC.exe.
#   -GameDir <folder with EE-AOC.exe>       installs it and makes it the game's renderer
#   -GameDir <folder> -Uninstall            removes it and puts the game's renderer back
#   -GameDir <folder> -CheckOnly            only looks for @EEP_FOREIGN_NAME@ there: exit code 0 (none) or 2
param([string]$GameDir = '', [switch]$Uninstall, [switch]$CheckOnly)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
function Say($msg, $color = 'Gray') { Write-Host $msg -ForegroundColor $color }
if ($Uninstall -and $CheckOnly) { Say '-CheckOnly changes nothing and -Uninstall does: use one of them. Nothing was changed.' Red; exit 1 }

if (-not $GameDir) { $GameDir = Split-Path $here -Parent }
if (-not (Test-Path (Join-Path $GameDir 'EE-AOC.exe'))) { Say "No EE-AOC.exe in $GameDir" Red; exit 1 }
# GOG / Gold: Software\SSSI\Art of Conquest; NeoEE's copy: Software\Neo\Art of Conquest
$key = if (Test-Path (Join-Path $GameDir 'neoee.dll')) { 'HKCU:\Software\Neo\Art of Conquest' } else { 'HKCU:\Software\SSSI\Art of Conquest' }
$backup = Join-Path $GameDir '@EEP_BACKUP_DIR@'
$regBackup = Join-Path $backup 'aoc_registry.txt'
$names = @('Rasterizer Name', 'Game Bit Depth', 'Texture Bit Depth')

if ($Uninstall) {
    if (Test-Path $regBackup) {
        if (-not (Test-Path $key)) { New-Item -Path $key -Force | Out-Null }
        foreach ($l in Get-Content $regBackup) {
            $p = $l -split "`t", 3
            if ($p.Count -lt 3) { continue }
            if ($p[1] -eq '-') { Remove-ItemProperty -Path $key -Name $p[0] -ErrorAction SilentlyContinue }
            elseif ($p[1] -eq 'String') { Set-ItemProperty -Path $key -Name $p[0] -Value $p[2] -Type String }
            else { Set-ItemProperty -Path $key -Name $p[0] -Value ([int]$p[2]) -Type DWord }
        }
        Say 'The game''s renderer setting is back as it was.'
    } else {
        Set-ItemProperty -Path $key -Name 'Rasterizer Name' -Value 'Direct3D Hardware TnL' -Type String -ErrorAction SilentlyContinue
    }
    $copies = 'HKCU:\@EEP_REG_KEY@\Copies'
    if (Test-Path $copies) {
        $cp = Get-ItemProperty -Path $copies -ErrorAction SilentlyContinue
        foreach ($n in 'AoC', 'NeoAoC') { if ($cp.$n -and $cp.$n.TrimEnd('\') -ieq $GameDir.TrimEnd('\')) { Remove-ItemProperty -Path $copies -Name $n -ErrorAction SilentlyContinue } }
    }
    foreach ($f in '@EEP_DLL@', '@EEP_INI@', '@EEP_LOG@', '@EEP_FILE_PREFIX@cursor.txt', '@EEP_LAUNCHER_EXE@') {
        $p = Join-Path $GameDir $f
        if (Test-Path $p) { Remove-Item $p -Force -ErrorAction SilentlyContinue }
    }
    foreach ($d in '@EEP_DIR@', '@EEP_BACKUP_DIR@') { $p = Join-Path $GameDir $d; if (Test-Path $p) { Remove-Item $p -Recurse -Force -ErrorAction SilentlyContinue } }
    Say "Removed the @EEP_RENDERER_NAME@ from $GameDir" Green
    exit 0
}

# @EEP_FOREIGN_NAME@ (the project @EEP_NAME@ comes from) keeps the player's original files in its own backup folder:
# installing over it would back up its files as if they were the game's. Nothing is written before this check.
foreach ($f in '@EEP_FOREIGN_BACKUP@', '@EEP_FOREIGN_DLL@', '@EEP_FOREIGN_TOOLS@') {
    if (Test-Path (Join-Path $GameDir $f)) {
        Say "@EEP_FOREIGN_NAME@ is installed in $GameDir ($f)." Red
        Say 'Uninstall it first (Windows Settings > Apps, or the "Uninstall" file in the folder it was installed from), then run this again. Nothing was changed.' Yellow
        if ($f -eq '@EEP_FOREIGN_TOOLS@') { Say 'If you have uninstalled it already, only this folder is left: delete it and run this again.' Yellow }
        exit 2
    }
}
if ($CheckOnly) { Say "Ready to install into $GameDir" Green; exit 0 }
New-Item -ItemType Directory -Force -Path $backup | Out-Null
$pkg = $here
$dll = Join-Path $pkg 'files\@EEP_DLL@'
if (-not (Test-Path $dll)) { $dll = Join-Path $pkg '@EEP_DLL@' }
Copy-Item $dll (Join-Path $GameDir '@EEP_DLL@') -Force
$ini = Join-Path $GameDir '@EEP_INI@'
if (-not (Test-Path $ini)) {
    $src = Join-Path $pkg 'files\@EEP_INI@'
    if (-not (Test-Path $src)) { $src = Join-Path $pkg '@EEP_INI@' }
    Copy-Item $src $ini
}
Say 'Copied the @EEP_RENDERER_NAME@ (@EEP_DLL@, @EEP_INI@)'
# 3.9.9: the launcher: The Art of Conquest's graphics settings, and the game picker of every copy
$la = Join-Path $pkg 'files\@EEP_LAUNCHER_EXE@'
if (-not (Test-Path $la)) { $la = Join-Path $pkg '@EEP_LAUNCHER_EXE@' }
if (Test-Path $la) {
    try { Copy-Item $la (Join-Path $GameDir '@EEP_LAUNCHER_EXE@') -Force; Say 'Copied the @EEP_NAME@ launcher' }
    catch { Say "Could not copy the launcher (is it open?): $($_.Exception.Message)" Yellow }
}
try {
    $copies = 'HKCU:\@EEP_REG_KEY@\Copies'
    if (-not (Test-Path $copies)) { New-Item -Path $copies -Force | Out-Null }
    Set-ItemProperty -Path $copies -Name $(if ($key -like '*\Neo\*') { 'NeoAoC' } else { 'AoC' }) -Value $GameDir -Type String
} catch { }
if (-not (Test-Path $key)) { New-Item -Path $key -Force | Out-Null }
if (-not (Test-Path $regBackup)) {                      # the first install keeps what was there
    $lines = foreach ($n in $names) {
        $v = (Get-ItemProperty -Path $key -Name $n -ErrorAction SilentlyContinue).$n
        if ($null -eq $v) { "$n`t-`t" } elseif ($v -is [string]) { "$n`tString`t$v" } else { "$n`tDWord`t$v" }
    }
    Set-Content -Path $regBackup -Value $lines
}
Set-ItemProperty -Path $key -Name 'Rasterizer Name' -Value '@EEP_RENDERER_NAME@' -Type String
Set-ItemProperty -Path $key -Name 'Game Bit Depth' -Value 32 -Type DWord
Set-ItemProperty -Path $key -Name 'Texture Bit Depth' -Value 32 -Type DWord
$layers = 'HKCU:\Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers'
if (-not (Test-Path $layers)) { New-Item -Path $layers -Force | Out-Null }
New-ItemProperty -Path $layers -Name (Join-Path $GameDir 'EE-AOC.exe') -Value '~ HIGHDPIAWARE' -PropertyType String -Force | Out-Null
Say "The Art of Conquest now draws with the @EEP_RENDERER_NAME@ ($key)" Green
exit 0
