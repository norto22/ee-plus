# @EEP_TITLE@ - The Art of Conquest: the @EEP_RENDERER_NAME@, the launcher and, when this package was made with your
# copy of the game (files-aoc), its menus, HUD and sharper pictures for your screen.
# The game (EE-AOC.exe) loads @EEP_DLL@ next to it as one more renderer ("@EEP_RENDERER_NAME@"); the tools inside it
# check the program's bytes and stay off one by one where they do not fit.
#   -GameDir <folder with EE-AOC.exe>       installs it and makes it the game's renderer
#   -Screen 1920x1080|2560x1440|3440x1440|3840x2160  -HudSize 100|115|130     (empty = keep, or the monitor's own)
#   -NoHD                                    without the sharper textures
#   -GameDir <folder> -Uninstall            removes it and puts the game's renderer back
#   -GameDir <folder> -CheckOnly            only looks for @EEP_FOREIGN_NAME@ there: exit code 0 (none) or 2
# Exit codes: 0 done, 1 stopped (run it again), 2 @EEP_FOREIGN_NAME@ is there, 4 not installed there,
#             5 the game or the launcher is running (2, 4, 5: nothing was changed)
param([string]$GameDir = '', [switch]$Uninstall, [switch]$CheckOnly, [string]$Screen = '', [string]$HudSize = '', [switch]$NoHD)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
function Say($msg, $color = 'Gray') { Write-Host $msg -ForegroundColor $color }
if ($Uninstall -and $CheckOnly) { Say '-CheckOnly changes nothing and -Uninstall does: use one of them. Nothing was changed.' Red; exit 1 }

if (-not $GameDir) { $GameDir = Split-Path $here -Parent }
if (-not (Test-Path -LiteralPath (Join-Path $GameDir 'EE-AOC.exe'))) { Say "No EE-AOC.exe in $GameDir" Red; exit 1 }
$exe = Join-Path $GameDir 'EE-AOC.exe'
$backup = Join-Path $GameDir '@EEP_BACKUP_DIR@'
$regBackup = Join-Path $backup 'aoc_registry.txt'
$names = @('Rasterizer Name', 'Game Bit Depth', 'Texture Bit Depth', 'Game Window Width', 'Game Window Height')
# paths, the list of copies, shortcuts: the same code as Empire Earth's
. (Join-Path $here '@EEP_FILE_PREFIX@uninstall.ps1') -Library -GameDir $GameDir
# the key the program names, and the one EE+ used for every copy until 3.12.0
$key = Get-GameKey $exe
$usual = Get-UsualKey $exe
# the other copies whose program keeps its settings under this key
function Get-Sharing([string]$k) {
    return @(Get-OtherCopies $GameDir | Where-Object { $p = Join-Path $_ 'EE-AOC.exe'; (Test-Path -LiteralPath $p) -and (Get-GameKey $p) -eq $k })
}
# was the saved list made from this key? (lists before 3.13.0 do not say: they were made from the usual one)
function Test-SavedFrom($lines, [string]$k) {
    $said = @($lines | Where-Object { $_ -like "Key`t*" })
    if ($said.Count) { return ($said[0] -split "`t", 3)[2] -eq $k }
    return $k -eq $usual
}
# the three settings back as the saved list has them; without one, only what EE+ itself chose goes
function Restore-Settings([string]$k, $lines) {
    if (-not (Test-Path -LiteralPath $k)) { return }
    if (-not @($lines).Count) {
        if ((Get-ItemProperty -LiteralPath $k).'Rasterizer Name' -ne '@EEP_RENDERER_NAME@') { return }
        $lines = @("Rasterizer Name`tString`tDirect3D Hardware TnL")
    }
    foreach ($l in $lines) {
        $p = $l -split "`t", 3
        if ($p.Count -lt 3 -or $p[0] -notin $names) { continue }
        if ($p[2] -eq '@EEP_RENDERER_NAME@') { $p[2] = 'Direct3D Hardware TnL' }
        if ($p[1] -eq '-') { Remove-ItemProperty -LiteralPath $k -Name $p[0] -ErrorAction SilentlyContinue }
        elseif ($p[1] -eq 'String') { Set-ItemProperty -LiteralPath $k -Name $p[0] -Value $p[2] -Type String }
        elseif ($p[2] -match '^\d{1,9}$') { Set-ItemProperty -LiteralPath $k -Name $p[0] -Value ([int]$p[2]) -Type DWord }
    }
}
# what an earlier EE+ wrote under the usual key, where this program never looks: it goes, unless another copy reads it
function Clear-WrongKey {
    if ($usual -eq $key -or (Get-Sharing $usual).Count) { return }
    $lines = @(Read-Lines $regBackup)
    if ($lines.Count -and (Test-SavedFrom $lines $usual)) { Restore-Settings $usual $lines; return }
    if ((Test-Path -LiteralPath $usual) -and (Get-ItemProperty -LiteralPath $usual).'Rasterizer Name' -eq '@EEP_RENDERER_NAME@') {
        foreach ($n in $names[0..2]) { Remove-ItemProperty -LiteralPath $usual -Name $n -ErrorAction SilentlyContinue }
    }
}
# the menus, HUD and pictures. Each name goes into the list before its file is copied, after the game's own file at
# that place is saved: an install that is broken off can be repeated or undone.
$manifestPath = Join-Path $backup 'manifest.txt'
function Install-Menus([string]$src, [string[]]$skip = @(), [string]$under = '') {
    $root = (Get-FullPath $src).TrimEnd('\', '/')
    $listed = New-Object System.Collections.Generic.HashSet[string]([StringComparer]::OrdinalIgnoreCase)
    foreach ($l in Read-Lines $manifestPath) { [void]$listed.Add(($l -replace '/', '\')) }
    $copied = 0
    foreach ($f in Get-ChildItem -LiteralPath $root -Recurse -File) {
        $rel = $under + ($f.FullName.Substring($root.Length + 1) -replace '/', '\')
        if (-not (Test-Ours $rel) -or $skip -contains [IO.Path]::GetFileNameWithoutExtension($rel)) { continue }
        $to = Get-SafePath $GameDir $rel
        if (-not $to) { Say "A part of $rel is a link to another place. The menus are not complete." Red; exit 1 }
        if (-not $listed.Contains($rel)) {
            if (Test-Path -LiteralPath $to) { [void](Save-Original $GameDir $rel $to (Join-Path $backup "files\$rel")) }
            [void]$listed.Add($rel)
            [IO.File]::AppendAllText((Get-FullPath $manifestPath), "$rel`r`n")
        }
        [void][IO.Directory]::CreateDirectory((Split-Path $to -Parent))
        Copy-One $f.FullName $to
        $copied++
    }
    Say "Copied $copied files for The Art of Conquest"
}
# what Install-Menus put there goes, and the files that were there before come back
function Remove-Menus {
    $notBack = 0
    foreach ($rel in @(Read-Lines $manifestPath)) {
        if (-not (Test-Ours $rel)) { continue }
        $to = Get-SafePath $GameDir $rel
        if (-not $to) { continue }
        $saved = Join-Path $backup "files\$rel"
        if (Test-Path -LiteralPath $saved) {
            if (Test-Original $GameDir $rel $saved) { Copy-One $saved $to } else { $notBack++ }      # changed since: it stays in the backup
            continue
        }
        Remove-One $to
        for ($d = Split-Path $rel -Parent; $d; $d = Split-Path $d -Parent) {
            $full = Join-Path $GameDir $d
            if (-not (Test-Path -LiteralPath $full) -or @(Get-ChildItem -LiteralPath $full -Force).Count) { break }
            Remove-Item -LiteralPath $full -Force
        }
    }
    return $notBack
}
# the screen and HUD size asked for, else the ones kept, else the monitor's; their menu files into Data\db
function Set-Screen {
    $screens = @('1920x1080', '2560x1440', '3440x1440', '3840x2160')
    $was = @{ screen = @(Read-Lines (Join-Path $backup 'screen.txt')); hud = @(Read-Lines (Join-Path $backup 'hudsize.txt')) }
    $sc = $Screen; $hud = $HudSize
    if (-not $sc -and $was.screen.Count) { $sc = $was.screen[0].Trim() }
    if (-not $sc -and $env:OS -eq 'Windows_NT') {
        try {
            $vc = Get-CimInstance Win32_VideoController -ErrorAction Stop | Where-Object { $_.CurrentHorizontalResolution } | Select-Object -First 1
            $sc = "$($vc.CurrentHorizontalResolution)x$($vc.CurrentVerticalResolution)"
        } catch { }
    }
    if ($sc -notin $screens) { $sc = '2560x1440' }
    if (-not $hud -and $was.hud.Count) { $hud = $was.hud[0].Trim() }
    if ($hud -notin '100', '115', '130') { $hud = '100' }
    $from = Join-Path $GameDir "@EEP_DIR@\screen\$sc\$hud"
    if (-not (Test-Path -LiteralPath (Join-Path $from 'dbuicontrols.dat'))) { return }
    foreach ($f in Get-ChildItem -LiteralPath $from -Filter 'dbui*.dat') {
        $to = Get-SafePath $GameDir "Data\db\$($f.Name)"
        if ($to) { Copy-One $f.FullName $to }
    }
    Write-Lines (Join-Path $backup 'screen.txt') @($sc)
    Write-Lines (Join-Path $backup 'hudsize.txt') @($hud)
    $w, $h = $sc -split 'x'
    Set-ItemProperty -Path $key -Name 'Game Window Width' -Value ([int]$w) -Type DWord
    Set-ItemProperty -Path $key -Name 'Game Window Height' -Value ([int]$h) -Type DWord
    Say "Screen size: $sc, HUD and text size: $hud%" Green
}
function Stop-WhenBusy {
    $on = Get-Running $GameDir
    if ($on.Count) { Say "Close it first, then try again: $($on -join ', '). Nothing was changed." Red; exit 5 }
    foreach ($p in $backup, (Join-Path $GameDir '@EEP_DIR@')) { if (Test-Link $p) { Say "$p is a link to another place. Nothing was changed." Red; exit 1 } }
}

if ($Uninstall) {
    if (-not (Test-Path -LiteralPath $backup) -and -not (Test-Path -LiteralPath (Join-Path $GameDir '@EEP_DLL@'))) { Say "@EEP_NAME@ is not installed in $GameDir" Yellow; exit 4 }
    Stop-WhenBusy
    # the game's renderer: copies may share the setting, it stays while another copy needs it
    Clear-WrongKey
    $twin = Get-Sharing $key
    $lines = @(Read-Lines $regBackup)
    if (-not (Test-SavedFrom $lines $key)) { $lines = @() }       # the list is of the wrong key
    if ($twin.Count) {
        $theirs = Join-Path $twin[0] '@EEP_BACKUP_DIR@\aoc_registry.txt'
        if ($lines.Count -and (Read-Lines $theirs) -contains "Rasterizer Name`tString`t@EEP_RENDERER_NAME@") { Write-Lines $theirs $lines }
        Say "The game's renderer setting stays: $($twin[0]) uses it too"
    } elseif (Test-Path -LiteralPath $key) {
        Restore-Settings $key $lines
        Say 'The game''s renderer setting is back as it was.'
    }
    $layers = 'HKCU:\Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers'
    if (Test-Path -LiteralPath $layers) { Remove-ItemProperty -LiteralPath $layers -Name (Get-Literal (Join-Path $GameDir 'EE-AOC.exe')) -ErrorAction SilentlyContinue }
    $notBack = Remove-Menus
    $mark = @(Read-Lines (Join-Path $backup 'bigmemory.txt'))       # the launcher's 4 GB mark comes off again
    if ($mark.Count -and $mark[0].Trim() -eq 'set') {
        $bytes = [IO.File]::ReadAllBytes((Get-FullPath $exe))
        if (Set-BigMemory $bytes $false) { Write-Whole $exe $bytes }
    }
    foreach ($f in '@EEP_DLL@', '@EEP_INI@', '@EEP_INI@.new', '@EEP_LOG@', '@EEP_FILE_PREFIX@cursor.txt', '@EEP_LAUNCHER_EXE@') { Remove-One (Join-Path $GameDir $f) }
    if ($env:OS -eq 'Windows_NT') { Remove-Shortcuts $GameDir @(Get-OtherCopies $GameDir) }
    Remove-Copy $GameDir
    Remove-Tree (Join-Path $GameDir '@EEP_DIR@')
    if ($notBack) {
        Say "$notBack of your own files were not put back: the saved copies are not the ones the installer made. They stay in $backup." Yellow
        exit 3
    }
    Remove-Tree $backup
    $hk = Get-HashKey $GameDir
    if ((Test-Admin) -and (Test-Path -LiteralPath $hk)) { Remove-Item -LiteralPath $hk -Recurse -Force }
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
if (-not (Test-SavedFrom @(Read-Lines $regBackup) $key)) { Clear-WrongKey; Remove-One $regBackup }      # settings move to the right key, once
if (-not (Test-Path -LiteralPath $key)) { New-Item -Path $key -Force | Out-Null }
# the game modes' starting units (its two scripts of that name are the same as Empire Earth's)
$modes = Join-Path $pkg 'files\@EEP_DIR@\modes'
if (Test-Path -LiteralPath $modes) { Install-Menus $modes @() '@EEP_DIR@\modes\' }
# the first install keeps what was there (the screen size only where the menus change it)
$menus = Join-Path $pkg 'files-aoc'
$kept = @(Read-Lines $regBackup)
if (-not $kept.Count) { $kept = @("Key`t-`t$key") }
$keep = $names[0..2]
if (Test-Path -LiteralPath $menus) { $keep = $names }
$lines = foreach ($n in $keep) {
    if (@($kept | Where-Object { $_ -like "$n`t*" }).Count) { continue }
    $v = (Get-ItemProperty -LiteralPath $key -ErrorAction SilentlyContinue).$n
    if ($null -eq $v) { "$n`t-`t" } elseif ($v -is [string]) { "$n`tString`t$v" } else { "$n`tDWord`t$v" }
}
if (@($lines).Count) { Write-Lines $regBackup (@($kept) + @($lines)) }
if (Test-Path -LiteralPath $menus) {
    Install-Menus $menus
    # the sharper textures: its own, and Empire Earth's except where it has a texture of that name itself
    $own = Join-Path $pkg 'files-aoc-hd'
    if (-not $NoHD -and (Test-Path -LiteralPath $own)) {
        Install-Menus $own                                           # (own.txt is not one of the game's places)
        $ee = Join-Path $pkg 'files-hd'
        if (Test-Path -LiteralPath $ee) {
            Install-Menus $ee @(Read-Lines (Join-Path $own 'own.txt') | ForEach-Object { [IO.Path]::GetFileNameWithoutExtension($_) })
        }
    }
    Set-Screen
}
Set-ItemProperty -Path $key -Name 'Rasterizer Name' -Value '@EEP_RENDERER_NAME@' -Type String
Set-ItemProperty -Path $key -Name 'Game Bit Depth' -Value 32 -Type DWord
Set-ItemProperty -Path $key -Name 'Texture Bit Depth' -Value 32 -Type DWord
$layers = 'HKCU:\Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers'
if (-not (Test-Path -LiteralPath $layers)) { New-Item -Path $layers -Force | Out-Null }
New-ItemProperty -Path $layers -Name (Join-Path $GameDir 'EE-AOC.exe') -Value '~ HIGHDPIAWARE' -PropertyType String -Force | Out-Null
Say "The Art of Conquest now draws with the @EEP_RENDERER_NAME@ ($key)" Green
exit 0
