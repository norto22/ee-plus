# @EEP_TITLE@ 3.9 - The Art of Conquest: the @EEP_RENDERER_NAME@ only (3.9.9: and the launcher, for its
# graphics settings and the game picker that switches between the copies of the game).
# The Art of Conquest (EE-AOC.exe) is a different game build: @EEP_NAME@'s menus, HUD, rules and the in-game
# tools that read the game's memory are made for Empire Earth and stay off there. What it can use is the
# renderer (Direct3D 11 graphics, anti-aliasing, shadows, the settings panel on F12): the game loads it as
# one more renderer ("@EEP_RENDERER_NAME@") from @EEP_DLL@ next to EE-AOC.exe.
#   -GameDir <folder with EE-AOC.exe>       installs it and makes it the game's renderer
#   -GameDir <folder> -Uninstall            removes it and puts the game's renderer back
#   -GameDir <folder> -CheckOnly            only looks for @EEP_FOREIGN_NAME@ there: exit code 0 (none) or 2
# Exit codes: 0 done, 1 stopped (run it again), 2 @EEP_FOREIGN_NAME@ is there, 4 not installed there,
#             5 the game or the launcher is running (2, 4, 5: nothing was changed)
param([string]$GameDir = '', [switch]$Uninstall, [switch]$CheckOnly)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
function Say($msg, $color = 'Gray') { Write-Host $msg -ForegroundColor $color }
if ($Uninstall -and $CheckOnly) { Say '-CheckOnly changes nothing and -Uninstall does: use one of them. Nothing was changed.' Red; exit 1 }

if (-not $GameDir) { $GameDir = Split-Path $here -Parent }
if (-not (Test-Path -LiteralPath (Join-Path $GameDir 'EE-AOC.exe'))) { Say "No EE-AOC.exe in $GameDir" Red; exit 1 }
# GOG / Gold: Software\SSSI\Art of Conquest; NeoEE's copy: Software\Neo\Art of Conquest
$key = if (Test-Path -LiteralPath (Join-Path $GameDir 'neoee.dll')) { 'HKCU:\Software\Neo\Art of Conquest' } else { 'HKCU:\Software\SSSI\Art of Conquest' }
$backup = Join-Path $GameDir '@EEP_BACKUP_DIR@'
$regBackup = Join-Path $backup 'aoc_registry.txt'
$names = @('Rasterizer Name', 'Game Bit Depth', 'Texture Bit Depth')
# paths, the list of copies, shortcuts: the same code as Empire Earth's
. (Join-Path $here '@EEP_FILE_PREFIX@uninstall.ps1') -Library -GameDir $GameDir
function Stop-WhenBusy {
    $on = Get-Running $GameDir
    if ($on.Count) { Say "Close it first, then try again: $($on -join ', '). Nothing was changed." Red; exit 5 }
    foreach ($p in $backup, (Join-Path $GameDir '@EEP_DIR@')) { if (Test-Link $p) { Say "$p is a link to another place. Nothing was changed." Red; exit 1 } }
}

if ($Uninstall) {
    if (-not (Test-Path -LiteralPath $backup) -and -not (Test-Path -LiteralPath (Join-Path $GameDir '@EEP_DLL@'))) { Say "@EEP_NAME@ is not installed in $GameDir" Yellow; exit 4 }
    Stop-WhenBusy
    # the game's renderer: Steam's and GOG's copies share the setting, it stays while another copy needs it
    $twin = @(Get-OtherCopies $GameDir | Where-Object { (Test-Path -LiteralPath (Join-Path $_ 'EE-AOC.exe')) -and (Test-Path -LiteralPath (Join-Path $_ 'neoee.dll')) -eq ($key -like '*\Neo\*') })
    $lines = Read-Lines $regBackup
    if ($twin.Count) {
        $theirs = Join-Path $twin[0] '@EEP_BACKUP_DIR@\aoc_registry.txt'
        if ($lines.Count -and (Read-Lines $theirs) -contains "Rasterizer Name`tString`t@EEP_RENDERER_NAME@") { Write-Lines $theirs $lines }
        Say "The game's renderer setting stays: $($twin[0]) uses it too"
    } elseif (Test-Path -LiteralPath $key) {
        if (-not $lines.Count) { $lines = @("Rasterizer Name`tString`tDirect3D Hardware TnL") }
        foreach ($l in $lines) {
            $p = $l -split "`t", 3
            if ($p.Count -lt 3 -or $p[0] -notin $names) { continue }
            if ($p[2] -eq '@EEP_RENDERER_NAME@') { $p[2] = 'Direct3D Hardware TnL' }
            if ($p[1] -eq '-') { Remove-ItemProperty -LiteralPath $key -Name $p[0] -ErrorAction SilentlyContinue }
            elseif ($p[1] -eq 'String') { Set-ItemProperty -LiteralPath $key -Name $p[0] -Value $p[2] -Type String }
            elseif ($p[2] -match '^\d{1,9}$') { Set-ItemProperty -LiteralPath $key -Name $p[0] -Value ([int]$p[2]) -Type DWord }
        }
        Say 'The game''s renderer setting is back as it was.'
    }
    $layers = 'HKCU:\Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers'
    if (Test-Path -LiteralPath $layers) { Remove-ItemProperty -LiteralPath $layers -Name (Get-Literal (Join-Path $GameDir 'EE-AOC.exe')) -ErrorAction SilentlyContinue }
    foreach ($f in '@EEP_DLL@', '@EEP_INI@', '@EEP_INI@.new', '@EEP_LOG@', '@EEP_FILE_PREFIX@cursor.txt', '@EEP_LAUNCHER_EXE@') { Remove-One (Join-Path $GameDir $f) }
    if ($env:OS -eq 'Windows_NT') { Remove-Shortcuts $GameDir @(Get-OtherCopies $GameDir) }
    Remove-Copy $GameDir
    foreach ($d in '@EEP_DIR@', '@EEP_BACKUP_DIR@') { Remove-Tree (Join-Path $GameDir $d) }
    Say "Removed the @EEP_RENDERER_NAME@ from $GameDir" Green
    exit 0
}

# @EEP_FOREIGN_NAME@ (the project @EEP_NAME@ comes from) keeps the player's original files in its own backup folder:
# installing over it would back up its files as if they were the game's. Nothing is written before this check.
foreach ($f in '@EEP_FOREIGN_BACKUP@', '@EEP_FOREIGN_DLL@', '@EEP_FOREIGN_TOOLS@') {
    if (Test-Path -LiteralPath (Join-Path $GameDir $f)) {
        Say "@EEP_FOREIGN_NAME@ is installed in $GameDir ($f)." Red
        Say 'Uninstall it first (Windows Settings > Apps, or the "Uninstall" file in the folder it was installed from), then run this again. Nothing was changed.' Yellow
        if ($f -eq '@EEP_FOREIGN_TOOLS@') { Say 'If you have uninstalled it already, only this folder is left: delete it and run this again.' Yellow }
        exit 2
    }
}
if ($CheckOnly) { Say "Ready to install into $GameDir" Green; exit 0 }
Stop-WhenBusy
[void][IO.Directory]::CreateDirectory((Get-FullPath $backup))
$pkg = $here
$dll = Join-Path $pkg 'files\@EEP_DLL@'
if (-not (Test-Path -LiteralPath $dll)) { $dll = Join-Path $pkg '@EEP_DLL@' }
Copy-One $dll (Join-Path $GameDir '@EEP_DLL@')
$ini = Join-Path $GameDir '@EEP_INI@'
if (-not (Test-Path -LiteralPath $ini)) {
    $src = Join-Path $pkg 'files\@EEP_INI@'
    if (-not (Test-Path -LiteralPath $src)) { $src = Join-Path $pkg '@EEP_INI@' }
    Copy-One $src $ini
}
Say 'Copied the @EEP_RENDERER_NAME@ (@EEP_DLL@, @EEP_INI@)'
# 3.9.9: the launcher: The Art of Conquest's graphics settings, and the game picker of every copy
$la = Join-Path $pkg 'files\@EEP_LAUNCHER_EXE@'
if (-not (Test-Path -LiteralPath $la)) { $la = Join-Path $pkg '@EEP_LAUNCHER_EXE@' }
if (Test-Path -LiteralPath $la) {
    Copy-One $la (Join-Path $GameDir '@EEP_LAUNCHER_EXE@')
    Say 'Copied the @EEP_NAME@ launcher'
}
if ($env:OS -eq 'Windows_NT') {
    $name = switch (Get-Edition $GameDir) { 'NeoEE' { 'NeoAoC' } 'Steam' { 'SteamAoC' } default { 'AoC' } }
    Add-Copy $name $GameDir
    try { [void](Add-Shortcuts $GameDir -OnlyNew) } catch { Say "Could not create the shortcuts: $($_.Exception.Message)" Yellow }
}
if (-not (Test-Path -LiteralPath $key)) { New-Item -Path $key -Force | Out-Null }
if (-not (Test-Path -LiteralPath $regBackup)) {                      # the first install keeps what was there
    $lines = foreach ($n in $names) {
        $v = (Get-ItemProperty -LiteralPath $key -ErrorAction SilentlyContinue).$n
        if ($null -eq $v) { "$n`t-`t" } elseif ($v -is [string]) { "$n`tString`t$v" } else { "$n`tDWord`t$v" }
    }
    Write-Lines $regBackup $lines
}
Set-ItemProperty -Path $key -Name 'Rasterizer Name' -Value '@EEP_RENDERER_NAME@' -Type String
Set-ItemProperty -Path $key -Name 'Game Bit Depth' -Value 32 -Type DWord
Set-ItemProperty -Path $key -Name 'Texture Bit Depth' -Value 32 -Type DWord
$layers = 'HKCU:\Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers'
if (-not (Test-Path -LiteralPath $layers)) { New-Item -Path $layers -Force | Out-Null }
New-ItemProperty -Path $layers -Name (Join-Path $GameDir 'EE-AOC.exe') -Value '~ HIGHDPIAWARE' -PropertyType String -Force | Out-Null
Say "The Art of Conquest now draws with the @EEP_RENDERER_NAME@ ($key)" Green
exit 0
