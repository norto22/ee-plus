# @EEP_TITLE@ - installer (Windows PowerShell 5.1+)
# Installs into the game folder that contains this @EEP_TOOLS_DIR@ folder (or pass -GameDir).
param(
    [string]$GameDir = '',
    [switch]$SkipDgVoodoo,
    [switch]$SkipRegistry,
    [switch]$NoHD,           # skip the AI-upscaled Ultra HD unit/building/terrain textures
    [string]$HudSize = '',   # 100, 115 or 130 (empty = ask; an upgrade keeps the size chosen before)
    [switch]$CheckOnly,      # only look for @EEP_FOREIGN_NAME@ in the folder: exit code 0 (none) or 2
    [string]$Screen = ''     # 1920x1080, 2560x1440, 3440x1440, 3840x2160 (empty = keep, or the monitor's own size)
)
# Exit codes: 0 done, 1 stopped (run it again), 2 @EEP_FOREIGN_NAME@ is there, 5 the game or the launcher is running,
#             6 not enough room, 7 done, but the exe is a build it does not know, 8 a program of @EEP_NAME@ is missing from
#             the package, 9 one is missing from the game folder after the copying (2, 5, 6, 8: nothing was changed)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$onWindows = ($env:OS -eq 'Windows_NT')

function Say($msg, $color = 'Gray') { Write-Host $msg -ForegroundColor $color }

# ---------------------------------------------------------------- locate the game
if (-not $GameDir) {
    foreach ($c in @((Split-Path $here -Parent), $here)) {
        if (Test-Path -LiteralPath (Join-Path $c 'Empire Earth.exe')) { $GameDir = $c; break }
    }
}
if (-not $GameDir -or -not (Test-Path -LiteralPath (Join-Path $GameDir 'Empire Earth.exe'))) {
    Say 'Could not find "Empire Earth.exe".' Red
    Say 'Put the @EEP_TOOLS_DIR@ folder inside your Empire Earth folder (next to Empire Earth.exe) and run it again.' Yellow
    exit 1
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
# paths, the player's own files, the exe's patches, shortcuts: the same code as the uninstaller's
. (Join-Path $here '@EEP_FILE_PREFIX@uninstall.ps1') -Library -GameDir $GameDir
$exe = Join-Path $GameDir 'Empire Earth.exe'
$gameKey = Get-GameKey $exe
$neo = $gameKey -like '*\Neo\*'
if ($neo) { Say 'This is NeoEE''s copy of Empire Earth (online lobby): @EEP_NAME@ installs on it' Cyan }
$backup = Join-Path $GameDir '@EEP_BACKUP_DIR@'
Say "Empire Earth folder: $GameDir" Cyan

# ---------------------------------------------------------------- 0. can it be done at all? Nothing is written before this.
$lost = @(Get-Lost $here (Join-Path $here 'files'))
if ($lost.Count) { Say 'A program of @EEP_NAME@ is missing from this package. Nothing was changed.' Red; Say-Lost $lost; exit 8 }
$on = Get-Running $GameDir
if ($on.Count) { Say "Close it first, then try again: $($on -join ', '). Nothing was changed." Red; exit 5 }
if (Test-Link $backup) { Say "$backup is a link to another place. Nothing was changed." Red; exit 1 }
$sources = @(Join-Path $here 'files')
if (-not $NoHD) { $sources += (Join-Path $here 'files-hd') }
$todo = @(foreach ($src in $sources) {
    if (-not (Test-Path -LiteralPath $src)) { continue }
    $root = (Get-FullPath $src).TrimEnd('\', '/')
    foreach ($f in Get-ChildItem -LiteralPath $root -Recurse -File) { [pscustomobject]@{ from = $f.FullName; size = $f.Length; rel = $f.FullName.Substring($root.Length + 1) -replace '/', '\' } }
})
$need = 50MB
foreach ($f in $todo) {
    $f | Add-Member to (Get-SafePath $GameDir $f.rel)
    if (-not $f.to) { Say "$($f.rel) goes through a link to another place. Nothing was changed." Red; exit 1 }
    $need += $f.size
    if ([IO.File]::Exists($f.to)) { $need -= (New-Object IO.FileInfo $f.to).Length }
}
$free = $null
try { $free = (New-Object IO.DriveInfo ([IO.Path]::GetPathRoot((Get-FullPath $GameDir)))).AvailableFreeSpace } catch { }     # a network folder
if ($null -ne $free -and $free -lt $need) { Say "Not enough room on the game's drive: $([Math]::Ceiling($need / 1MB)) MB needed, $([Math]::Floor($free / 1MB)) MB free. Nothing was changed." Red; exit 6 }

# ---------------------------------------------------------------- 1. back up what we touch
$wasDone = Test-Path -LiteralPath (Join-Path $backup 'installed.txt')           # an earlier install went all the way
[void][IO.Directory]::CreateDirectory((Get-FullPath $backup))
if ($onWindows) { & icacls.exe $backup /reset /T /C /Q 2>&1 | Out-Null }        # before 3.11.0 every user could change all of it
if ((Test-Admin) -and -not (Test-Path -LiteralPath (Get-HashKey $GameDir))) {   # files saved by an earlier version: as they are now
    foreach ($n in 'Empire Earth.exe', 'Language.dll.original') {
        $f = Join-Path $backup $n
        if (Test-Path -LiteralPath $f) { Save-Hash $GameDir ($n -replace '\.original$', '') (Get-Sha $f) }
    }
    $files = Join-Path $backup 'files'
    if ((Test-Path -LiteralPath $files) -and -not (Test-Link $files)) {
        $at = (Get-FullPath $files).Length + 1
        foreach ($f in Get-ChildItem -LiteralPath $files -Recurse -File) { Save-Hash $GameDir ($f.FullName.Substring($at) -replace '/', '\') (Get-Sha $f.FullName) }
    }
}
if (Save-Original $GameDir 'Empire Earth.exe' $exe (Join-Path $backup 'Empire Earth.exe')) { Say 'Backed up Empire Earth.exe' }
# ---------------------------------------------------------------- 2. copy the mod data (backing up anything it replaces)
# Each name goes into the list before its file is copied, and its original is saved before that: an install that is
# broken off at any point can be repeated or undone.
$manifestPath = Join-Path $backup 'manifest.txt'
$manifest = New-Object System.Collections.Generic.HashSet[string]([StringComparer]::OrdinalIgnoreCase)
foreach ($l in Read-Lines $manifestPath) { [void]$manifest.Add(($l -replace '/', '\')) }
function Add-Ours([string]$rel, [string]$to) {
    if ($manifest.Contains($rel)) { return }
    if (Test-Path -LiteralPath $to) { [void](Save-Original $GameDir $rel $to (Join-Path $backup "files\$rel")) }
    [void]$manifest.Add($rel)
    [IO.File]::AppendAllText((Get-FullPath $manifestPath), "$rel`r`n")
}
# upgrading: the new settings file (new keys and explanations) keeps the values the player chose before
function Merge-Ini([string]$newPath, [string]$oldPath) {
    $old = @{}; $sec = ''
    foreach ($l in Get-Content -LiteralPath $oldPath) {
        $t = $l.Trim()
        if ($t -match '^\[(.+)\]$') { $sec = $Matches[1].ToLower(); continue }
        if ($t -eq '' -or $t.StartsWith(';') -or $t.StartsWith('#')) { continue }
        $i = $t.IndexOf('='); if ($i -lt 1) { continue }
        $old["$sec|$($t.Substring(0, $i).Trim().ToLower())"] = $t.Substring($i + 1).Trim()
    }
    $out = New-Object System.Collections.Generic.List[string]; $sec = ''; $script:iniKept = 0
    foreach ($l in Get-Content -LiteralPath $newPath) {
        $t = $l.Trim()
        if ($t -match '^\[(.+)\]$') { $sec = $Matches[1].ToLower() }
        elseif ($t -ne '' -and -not $t.StartsWith(';') -and -not $t.StartsWith('#')) {
            $i = $l.IndexOf('=')
            if ($i -gt 0) {
                $k = "$sec|$($l.Substring(0, $i).Trim().ToLower())"
                if ($old.ContainsKey($k)) { $l = $l.Substring(0, $i + 1) + $old[$k]; $script:iniKept++ }
            }
        }
        $out.Add($l)
    }
    return ,$out.ToArray()
}
# 3.5: an earlier @EEP_NAME@ put its WONLobby.cfg over NeoEE's (the lobby then had no servers): NeoEE's comes back
if ($neo -and $manifest.Contains('WONLobby.cfg')) {
    $bk = Join-Path $backup 'files\WONLobby.cfg'
    if ((Test-Path -LiteralPath $bk) -and (Test-Original $GameDir 'WONLobby.cfg' $bk)) { Copy-One $bk (Join-Path $GameDir 'WONLobby.cfg'); Say 'Put back NeoEE''s WONLobby.cfg (its online lobby servers)' }
    [void]$manifest.Remove('WONLobby.cfg')
}
# before 3.11.0 dgVoodoo2 was not in the list but in a file of its own
$dgOld = Join-Path $backup 'dgvoodoo_installed.txt'
if (Test-Path -LiteralPath $dgOld) { foreach ($n in 'DDraw.dll', 'D3DImm.dll', 'dgVoodoo.conf') { [void]$manifest.Add($n) } }
Write-Lines $manifestPath ($manifest | Sort-Object)
Remove-One $dgOld
# 3.13.0: the Engineer is chosen for each match. The rules file its switch put in the game's data goes, and another mod's
# that was there before comes back
$rulesRel = 'Data\db\dbtechtree.dat'
$act = Join-Path $GameDir $rulesRel
if (Test-Path -LiteralPath $act) {
    $mine = @((Join-Path $GameDir '@EEP_DIR@\rules\dbtechtree.dat')) + @($todo | Where-Object { $_.rel -ieq '@EEP_DIR@\rules\dbtechtree.dat' } | ForEach-Object { $_.from }) |
        Where-Object { Test-Path -LiteralPath $_ } | ForEach-Object { Get-Sha $_ }
    if ((Get-Sha $act) -in $mine) {
        $bk = Join-Path $backup "files\$rulesRel"
        if ((Test-Path -LiteralPath $bk) -and (Test-Original $GameDir $rulesRel $bk)) { Copy-One $bk $act } else { Remove-One $act }
    }
}
$script:iniKept = -1
$copied = 0
foreach ($f in $todo) {
    $rel = $f.rel; $dst = $f.to; $there = Test-Path -LiteralPath $dst
    if ($neo -and $rel -ieq 'WONLobby.cfg') { continue }                                          # NeoEE: its own lobby servers (titan.neoee.net) stay
    if ($rel -ieq '@EEP_INI@' -and $there -and $manifest.Contains($rel)) {
        $merged = Merge-Ini $f.from $dst                                                          # our own settings file from before: keep its values
        Write-Lines $dst $merged
    } else {
        Add-Ours $rel $dst
        [void][IO.Directory]::CreateDirectory((Split-Path $dst -Parent))
        Copy-One $f.from $dst
    }
    $copied++
    if ($copied % 400 -eq 0) { Say "  copied $copied files..." }
}
# 3.12.0: the pictures, fonts and lobby skin of the navy look that this version no longer has: the game's own come back
# (3.13.0: also the five eegeneric pictures, the old blue frames and buttons, and the nine eep_ pictures of the old match screen)
$now = New-Object System.Collections.Generic.HashSet[string]([StringComparer]::OrdinalIgnoreCase)
foreach ($f in $todo) { [void]$now.Add($f.rel) }
foreach ($rel in @($manifest)) {
    if ($now.Contains($rel) -or $rel -notmatch '^(@EEP_DIR@\\(fonts|civ)\\.+|Data\\(db\\dbtechtree\.dat|WONLobby Resources\\(_LobbySkin\.cfg|Images\\[^\\]+)|Textures\\(uicontrols|ingamebackground_\w+|eegeneric(back|button)2?(_gold)?|eep_(topbar|hud|ring|civbuttons_0[12]|scenario_(map|history|movie|cancel))|@EEP_TEX_STEM@\w*)\.sst))$') { continue }
    $bk = Join-Path $backup "files\$rel"
    $dst = Join-Path $GameDir $rel
    if (Test-Path -LiteralPath $bk) { Copy-One $bk $dst; continue }
    Remove-One $dst; [void]$manifest.Remove($rel)
    for ($d = Split-Path $rel -Parent; $d; $d = Split-Path $d -Parent) {                          # and the folders that are empty now
        $full = Join-Path $GameDir $d
        if (-not (Test-Path -LiteralPath $full) -or @(Get-ChildItem -LiteralPath $full -Force).Count) { break }
        Remove-Item -LiteralPath $full -Force
    }
}
Write-Lines $manifestPath ($manifest | Sort-Object)
# @EEP_RENDERER_NAME@: private copy of the original TnL renderer that the new plugin wraps
$base = Join-Path $GameDir '@EEP_DIR@\@EEP_FILE_PREFIX@tnl_base.dll'
$tnl = Join-Path $GameDir 'DX7HRTnLDisplay.dll'
if ((Test-Path -LiteralPath $tnl) -and -not (Test-Path -LiteralPath $base)) {
    Add-Ours '@EEP_DIR@\@EEP_FILE_PREFIX@tnl_base.dll' $base
    Copy-One $tnl $base
}
$hdNote = ''
if ($NoHD) { $hdNote = ' (Ultra HD textures skipped)' }
Say "Copied $copied files: menus and HUD for your screen, fonts, HD icons and textures$hdNote"
if ($script:iniKept -ge 0) { Say "Kept your $($script:iniKept) settings in @EEP_INI@ (new settings added with their defaults)" }
# 3.13.2: the next steps start the launcher, so it has to be this version's, whole
$lost = @(Get-Lost $here $GameDir)
if ($lost.Count) { Say '@EEP_TITLE@ is not completely installed: a program was taken away while it was copied.' Red; Say-Lost $lost; exit 9 }
# ---------------------------------------------------------------- 2b. screen size and HUD size (3.1)
# the game's video settings as they were, for the uninstaller (before the screen size changes them)
if (-not $SkipRegistry -and $onWindows) {
    $key = $gameKey
    if (-not (Test-Path -LiteralPath $key)) { New-Item -Path $key -Force | Out-Null }
    $regBackup = Join-Path $backup 'registry.txt'
    if (-not (Test-Path -LiteralPath $regBackup)) {
        $props = Get-ItemProperty -LiteralPath $key -ErrorAction SilentlyContinue
        Write-Lines $regBackup $(foreach ($n in 'Game Window Width', 'Game Window Height', 'Game Bit Depth', 'Texture Bit Depth', 'Rasterizer Name') { "$n=$($props.$n)" })
    }
}
$text = Join-Path $GameDir 'Language.dll'                      # as it is before the launcher runs (on NeoEE's copy the next step starts it)
$was = if (Test-Path -LiteralPath $text) { Get-Sha $text } else { '' }
& (Join-Path $here '@EEP_FILE_PREFIX@hudsize.ps1') -GameDir $GameDir -Size $HudSize -Screen $Screen
if ($LASTEXITCODE -ne 0) { Say 'The menus and HUD for your screen could not be set up: @EEP_TITLE@ is not completely installed.' Red; exit 1 }

# ---------------------------------------------------------------- 3. patch the exe (menus at 2560x1440 + wider zoom)
# NeoEE's exe gets only the "large address aware" flag (NeoEE's dreXmod, its lobby theme and @EEP_NAME@'s renderer
# together need more than the 2 GB a 32-bit game gets without it). The menus' screen size is set in memory
# by the renderer; the camera is NeoEE's dreXmod's.
$bytes = [IO.File]::ReadAllBytes((Get-FullPath $exe))
$r = @{ changed = 0; already = 0; skipped = @() }
if (-not $neo) { $r = Edit-Exe $bytes }
# let the 32-bit game use up to 4 GB of memory on 64-bit Windows (2K textures + DirectX wrapper need room)
if (Set-BigMemory $bytes $true) { $r.changed++ }
if ($r.changed) { Write-Whole $exe $bytes }
foreach ($l in $r.skipped) { Say "  skipped ($l)" Yellow }
if ($neo) { Say 'Empire Earth.exe (NeoEE''s) may use up to 4 GB of memory' }
else { Say "Patched Empire Earth.exe ($($r.changed) changes, $($r.already) already applied, $($r.skipped.Count) skipped)" }

# ---------------------------------------------------------------- 4. dgVoodoo2 (only for the original renderers)
# The @EEP_RENDERER_NAME@ draws with Direct3D 11 itself (v2.4). dgVoodoo2 is kept as the fallback that lets the
# game's original "Direct3D" / "Direct3D Hardware TnL" renderers run on modern Windows.
if (-not $SkipDgVoodoo) {
    if (-not (Test-Path -LiteralPath (Join-Path $GameDir 'DDraw.dll'))) {
        $tmp = Join-Path $backup 'dgvoodoo_tmp'
        try {
            Say 'Downloading dgVoodoo2 (DirectX 7 wrapper)...'
            Remove-Tree $tmp
            [void][IO.Directory]::CreateDirectory((Get-FullPath $tmp))
            [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
            $zip = Get-FullPath (Join-Path $tmp 'dgVoodoo2_87_5.zip')
            Invoke-WebRequest -UseBasicParsing -Uri 'https://github.com/dege-diosg/dgVoodoo2/releases/download/v2.87.5/dgVoodoo2_87_5.zip' -OutFile $zip
            if ((Get-Sha $zip) -ne '5ffde6927f7355ca3fdd5d785b581256a8e6539fa13e395a891ade6ba1040850') { throw 'The downloaded file is not the dgVoodoo2 2.87.5 that was checked.' }
            Add-Type -AssemblyName System.IO.Compression.FileSystem
            [IO.Compression.ZipFile]::ExtractToDirectory($zip, (Get-FullPath (Join-Path $tmp 'out')))
            foreach ($n in 'DDraw.dll', 'D3DImm.dll') {
                Add-Ours $n (Join-Path $GameDir $n)
                Copy-One (Join-Path $tmp "out\MS\x86\$n") (Join-Path $GameDir $n)
            }
            $conf = Join-Path $GameDir 'dgVoodoo.conf'          # only next to our own dgVoodoo2, and only once
            if (-not $manifest.Contains('dgVoodoo.conf')) { Add-Ours 'dgVoodoo.conf' $conf; Copy-One (Join-Path $here 'dgVoodoo.@EEP_ID@.conf') $conf }
            Say 'dgVoodoo2 installed.'
        } catch {
            Say "Could not install dgVoodoo2: $($_.Exception.Message)" Yellow
            Say '  Get it from https://github.com/dege-diosg/dgVoodoo2/releases and copy MS\x86\DDraw.dll and MS\x86\D3DImm.dll next to Empire Earth.exe.' Yellow
        } finally { Remove-Tree $tmp }
    } else {
        Say 'DDraw.dll already present - keeping your DirectDraw wrapper and its settings.'
    }
}

# ---------------------------------------------------------------- 5. game settings: 2560x1440, 32-bit, hardware T&L
if (-not $SkipRegistry -and $onWindows) {
    $key = $gameKey
    if (-not (Test-Path -LiteralPath $key)) { New-Item -Path $key -Force | Out-Null }
    Set-ItemProperty -Path $key -Name 'Game Bit Depth' -Value 32 -Type DWord
    Set-ItemProperty -Path $key -Name 'Texture Bit Depth' -Value 32 -Type DWord
    $rast = '@EEP_RENDERER_NAME@'
    if (-not (Test-Path -LiteralPath (Join-Path $GameDir '@EEP_DLL@'))) { $rast = 'Direct3D Hardware TnL' }
    Set-ItemProperty -Path $key -Name 'Rasterizer Name' -Value $rast -Type String
    # stop Windows display scaling from blurring/cropping the game
    $layers = 'HKCU:\Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers'
    if (-not (Test-Path -LiteralPath $layers)) { New-Item -Path $layers -Force | Out-Null }
    New-ItemProperty -Path $layers -Name $exe -Value '~ HIGHDPIAWARE' -PropertyType String -Force | Out-Null
    if ($rast -eq '@EEP_RENDERER_NAME@') { $rast = '@EEP_RENDERER_NAME@ (Direct3D 11)' }
    Say "Game set to 32-bit colour, renderer: $rast"

}

# ---------------------------------------------------------------- 6. the launcher and its shortcuts (v2.8.1)
# 3.9.9: one launcher for every copy: each copy is listed for the launcher's game picker, and there is one
# shortcut ("@EEP_SHORTCUT@") - it opens the copy picked last in the launcher
$launcher = Join-Path $GameDir '@EEP_LAUNCHER_EXE@'
if ($onWindows) { Add-Copy (Get-Edition $GameDir) $GameDir }
if ($onWindows -and (Test-Path -LiteralPath $launcher)) {
    try {
        $made = @(Add-Shortcuts $GameDir)
        if ($made.Count) { Say 'Shortcut "@EEP_SHORTCUT@" added to the desktop and the Start menu: it opens the launcher.' }
    } catch { Say "Could not create the shortcuts: $($_.Exception.Message)" Yellow }
    Remove-One (Join-Path $backup 'shortcuts.txt')          # before 3.11.0: the uninstaller looks at the shortcuts themselves
}

# 3.4: "Age" instead of "Epoch" in the game's text (Language.dll and the multiplayer room's texts);
# the launcher does it and keeps the originals in @EEP_BACKUP_DIR@ ([Text] AgeNotEpoch=0 puts them back)
if ($onWindows -and (Test-Path -LiteralPath $launcher)) {
    try {
        $p = Start-Process -FilePath $launcher -ArgumentList '--age-text' -WorkingDirectory $GameDir -Wait -PassThru
        if ($p.ExitCode -eq 0) { Say 'The game now says "Age" where it said "Epoch".' } else { Say 'Could not change "Epoch" to "Age" (is the game running?). The launcher tries again at its next start.' Yellow }
    } catch { Say "Could not run the launcher: $($_.Exception.Message)" Yellow }
    $lang = Join-Path $backup 'Language.dll.original'
    # only when it was saved now, from the game's own file: users may add files to the backup folder
    if ($was -and (Test-Path -LiteralPath $lang) -and (Get-Sha $lang) -eq $was) { Save-Hash $GameDir 'Language.dll' $was }
}

# 3.5: the settings must be writable for the normal user. Setup runs as administrator, and a game in
# "Program Files" (NeoEE's copy) lets normal users change nothing there: the launcher could not save its
# settings ("Could not save @EEP_INI@"). Like NeoEE's own Setup (its Data and Users folders and its
# settings files), signed-in users may change @EEP_NAME@'s settings file, its log and Data - never the game's
# program files. In @EEP_BACKUP_DIR@ they may add files and change the ones the launcher and the game write there,
# not the saved originals and the lists Setup goes by. Copies Windows made in the VirtualStore while it was
# read-only go away.
if ($onWindows) {
    $users = '*S-1-5-11'                                      # Authenticated Users (any language of Windows)
    $log = Join-Path $GameDir '@EEP_LOG@'
    if (-not (Test-Path -LiteralPath $log)) { [IO.File]::WriteAllText((Get-FullPath $log), '') }
    $grants = @(
        @((Join-Path $GameDir '@EEP_INI@'), '(M)'), @($log, '(M)'), @((Join-Path $GameDir 'Data'), '(OI)(CI)(M)', '/T'),
        @($backup, '(WD)'), @((Join-Path $backup 'lobby'), '(OI)(CI)(M)', '/T')
    ) + @(foreach ($n in 'hudsize.txt', 'screen.txt', 'session.txt', 'session-reported.txt') { , @((Join-Path $backup $n), '(M)') })
    $bad = 0
    foreach ($g in $grants) {
        if (-not (Test-Path -LiteralPath $g[0])) { continue }
        $more = @($g | Select-Object -Skip 2)
        & icacls.exe $g[0] /grant "${users}:$($g[1])" @more /C /Q 2>&1 | Out-Null
        if ($LASTEXITCODE -ne 0) { $bad++ }
    }
    if ($env:LOCALAPPDATA) {
        $vs = Join-Path $env:LOCALAPPDATA ('VirtualStore\' + ($GameDir -replace '^[A-Za-z]:\\', ''))
        foreach ($f in '@EEP_INI@', '@EEP_LOG@') { $v = Join-Path $vs $f; if (Test-Path -LiteralPath $v) { Remove-Item -LiteralPath $v -Force -ErrorAction SilentlyContinue } }
    }
    if ($bad) { Say "$bad permissions could not be set: the launcher may ask for administrator rights to save its settings." Yellow }
    else { Say 'Settings, log and game data can be changed by the normal user' }
}

Write-Lines (Join-Path $backup 'installed.txt') (Get-Date).ToString('s')
if (-not $SkipDgVoodoo -and -not ((Test-Path -LiteralPath (Join-Path $GameDir 'DDraw.dll')) -and (Test-Path -LiteralPath (Join-Path $GameDir 'D3DImm.dll')))) {
    Say ''
    Say 'Note: dgVoodoo2 is not installed. The @EEP_RENDERER_NAME@ does not need it, but the original renderers' Yellow
    Say '("Direct3D", "Direct3D Hardware TnL") usually crash on modern Windows without it.' Yellow
}
Say ''
Say '@EEP_TITLE@ is installed.' Green
Say 'Start it with the "@EEP_SHORTCUT@" shortcut, "@EEP_LAUNCHER_EXE@" or the game as usual: the launcher' Green
Say 'lets you pick the HUD size, frame rate and graphics before the game starts.' Green
Say 'To undo everything, run "Uninstall @EEP_FILE_NAME@.bat".' Gray
if ($r.skipped.Count) {
    Say ''
    Say "WARNING: this Empire Earth.exe is not the one @EEP_NAME@ knows: $($r.skipped.Count) of its $($patches.Count) changes were left out. The menus may not fit the screen and the camera keeps its old limits." Yellow
    exit 7
}
exit 0
