# @EEP_TITLE@ 3.13.0 (#104) - the one game: a third game folder that runs all eight campaigns. It is The Art of Conquest
# with Empire Earth's four campaigns, and Empire Earth's data in a folder below it, which the launcher points the game at
# while it runs. Both are copied from the player's own games; those are only read.
#   -GameDir <new or own folder> -EmpireEarth <folder> -Conquest <folder>     makes it, or renews it
#   -CheckOnly      only says whether it could: nothing is written
#   -Prepare        checks, and records the folder as its own, so that Setup can put its uninstaller there first
#   -GameDir <folder> -Uninstall      removes what it made; saved games and other files of the player stay
# Exit codes: 0 done, 1 stopped (run it again), 2 the folder is refused, 4 not installed there, 5 the game or the
#             launcher is running, 6 not enough room (2, 4, 5, 6: nothing was changed)
#
# Setup runs this as administrator, so it writes only into a folder that is new, empty or its own: its own is the one
# the record in HKLM names. Every file it writes is in a list with its SHA-256, and the record holds the list's own, so
# that a list changed by somebody else is not believed.
param([string]$GameDir = '', [string]$EmpireEarth = '', [string]$Conquest = '', [switch]$CheckOnly, [switch]$Prepare,
    [switch]$Uninstall, [long]$Reserve = 100MB)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
function Say($msg, $color = 'Gray') { Write-Host $msg -ForegroundColor $color }
function Stop-With([int]$code, [string]$why) { Say "$why Nothing was changed." Red; exit $code }
if (-not $GameDir) { $GameDir = Split-Path $here -Parent }
. (Join-Path $here '@EEP_FILE_PREFIX@uninstall.ps1') -Library -GameDir $GameDir
$one = (Get-FullPath $GameDir).TrimEnd('\', '/')
$record = "$(Get-MachineKey)\OneGame"
$listName = '@EEP_DIR@-onegame.txt'
$list = Join-Path $one $listName
# the game's program and ours come last: a folder without them does not look like a game
$last = 'EE-AOC.exe', '@EEP_LAUNCHER_EXE@'
$programs = @($last) + '@EEP_DLL@'

function Get-Record { if (Test-Path -LiteralPath $record) { return Get-ItemProperty -LiteralPath $record }; return $null }
function Test-Own { $r = Get-Record; return [bool]$r -and (Test-SameFolder $r.Folder $one) }

# ---------------------------------------------------------------- may this folder be used?
function Test-LinkedPath([string]$p) {
    for (; $p; $p = Split-Path $p -Parent) { if (Test-Link $p) { return $true } }
    return $false
}
# the folder, or one above it, that belongs to a game or to another install ('' when there is none)
function Get-GameAbove([string]$p) {
    $marks = 'Empire Earth.exe', 'EE-AOC.exe', '@EEP_BACKUP_DIR@', '@EEP_FOREIGN_BACKUP@'
    for (; $p; $p = Split-Path $p -Parent) {
        foreach ($m in $marks) { if (Test-Path -LiteralPath (Join-Path $p $m)) { return $p } }
    }
    return ''
}
function Test-ProgramFiles {
    foreach ($d in $env:ProgramFiles, ${env:ProgramFiles(x86)}) { if ($d -and "$one\".StartsWith("$d\", 'OrdinalIgnoreCase')) { return $true } }
    return $false
}
function Get-Refusal {
    if ($one -match '^(\\\\|//)' -or -not (Split-Path $one -Parent)) { return "$one is not a folder on a drive of this PC." }
    if (Test-ProgramFiles) { return "$one is under Program Files, where a game cannot write its saved games." }
    if (Test-LinkedPath $one) { return "$one goes through a link to another place." }
    if (Test-Own) { return '' }
    $r = Get-Record
    if ($r) { return "The one game is in $($r.Folder): remove it first in Windows Settings > Apps." }
    $game = Get-GameAbove $one
    if ($game) { return "$game is the folder of a game." }
    if ([IO.File]::Exists($one) -or ([IO.Directory]::Exists($one) -and [IO.Directory]::GetFileSystemEntries($one).Length)) { return "$one has other files in it. Choose a new or an empty folder." }
    return ''
}

# ---------------------------------------------------------------- what goes into it
function Add-Tree($into, [string]$root, [string]$sub, [string]$to, [string]$skip) {
    $from = if ($sub) { Join-Path $root $sub } else { $root }
    if (-not (Test-Path -LiteralPath $from) -or (Test-Link $from)) { return }
    $at = (Get-FullPath $from).TrimEnd('\', '/').Length + 1
    foreach ($f in Get-ChildItem -LiteralPath $from -Recurse -File) {
        $rel = $f.FullName.Substring($at) -replace '/', '\'
        if ($skip -and $rel -match $skip) { continue }
        $into["$to$rel"] = $f.FullName
    }
}
# the files that are listed: clean originals and EE+'s own programs. No Data\db and no textures: loose ones of those stop
# The Art of Conquest at its start.
function Get-Sources {
    $s = [ordered]@{}
    $ours = '^(@EEP_DIR@|@EEP_BACKUP_DIR@|@EEP_TOOLS_DIR@|Users|Data\\(db|Textures|Saved Games|Scenarios))\\|^(@EEP_LAUNCHER_EXE@|@EEP_DLL@|@EEP_INI@)$|\.log$|\.eep-(new|old)$'
    Add-Tree $s $Conquest '' '' $ours
    Add-Tree $s $EmpireEarth 'Data' 'Empire Earth\Data\' '^(db|Textures|Saved Games|Scenarios|WONLobby Resources)\\'
    foreach ($c in 'EETheBritish', 'EETheFuture', 'EETheGermans', 'EETheGreeks') {
        $f = Join-Path $EmpireEarth "Data\Campaigns\$c.ssa"
        if (-not (Test-Path -LiteralPath $f)) { Stop-With 1 "$f is missing." }
        $s["Data\Campaigns\$c.ssa"] = $f
    }
    foreach ($n in '@EEP_DLL@', '@EEP_LAUNCHER_EXE@') { $s[$n] = Join-Path $here "files\$n" }
    foreach ($n in '@EEP_FILE_PREFIX@onegame.ps1', '@EEP_FILE_PREFIX@uninstall.ps1', 'README.txt') { $s["@EEP_TOOLS_DIR@\$n"] = Join-Path $here $n }
    return $s
}
# the player's: copied when they are not there yet, never listed, so never replaced or removed
function Get-PlayerFiles {
    $s = [ordered]@{}
    Add-Tree $s $Conquest 'Users' 'Users\' ''
    Add-Tree $s $Conquest 'Data\Scenarios' 'Data\Scenarios\' ''
    Add-Tree $s $EmpireEarth 'Data\Scenarios' 'Data\Scenarios\' ''
    $ini = Join-Path $here 'files\@EEP_INI@'
    if (Test-Path -LiteralPath $ini) { $s['@EEP_INI@'] = $ini }
    return $s
}

# ---------------------------------------------------------------- the list
# rel -> the SHA-256s it may have (two while an update runs: the old one and the new one)
function Read-List {
    $known = @{}
    foreach ($l in Read-Lines $list) {
        $h, $rel = $l -split "`t", 2
        if ($rel) { $known[$rel] = @($known[$rel]) + $h | Where-Object { $_ } }
    }
    return $known
}
function Write-List($known) {
    Write-Lines $list @(foreach ($rel in ($known.Keys | Sort-Object)) { foreach ($h in $known[$rel]) { "$h`t$rel" } })
    Set-ItemProperty -LiteralPath $record -Name 'ListSha' -Value (Get-Sha $list) -Type String
}
function Test-ListTrusted {
    $r = Get-Record
    if (-not (Test-Path -LiteralPath $list)) { return -not $r.ListSha }
    return $r.ListSha -eq (Get-Sha $list)
}
function Get-Target([string]$rel) {
    $p = Get-SafePath $one $rel
    if (-not $p) { throw "$rel goes through a link to another place." }
    return $p
}
# 'copy', 'same' (nothing to do) or 'theirs' (a file the player changed or put there: it stays)
function Get-State([string]$rel, [string]$to, [string]$hash, $known) {
    if (-not [IO.File]::Exists($to)) { return 'copy' }
    $now = Get-Sha $to
    if ($now -eq $hash) { return 'same' }
    if ($programs -contains $rel -or @($known[$rel]) -contains $now) { return 'copy' }
    return 'theirs'
}
function Test-Room($todo) {
    $need = $Reserve
    foreach ($t in $todo) { if ($t.state -eq 'copy') { $need += (New-Object IO.FileInfo $t.from).Length } }
    $free = $null
    try { $free = (New-Object IO.DriveInfo ([IO.Path]::GetPathRoot($one))).AvailableFreeSpace } catch { }
    if ($null -ne $free -and $free -lt $need) { Stop-With 6 "Not enough room on the drive: $([Math]::Ceiling($need / 1MB)) MB needed, $([Math]::Floor($free / 1MB)) MB free." }
}

# ---------------------------------------------------------------- make it, or renew it
function Set-Record([string]$state) {
    if (-not (Test-Path -LiteralPath $record)) { New-Item -Path $record -Force | Out-Null }
    Set-ItemProperty -LiteralPath $record -Name 'Folder' -Value $one -Type String
    Set-ItemProperty -LiteralPath $record -Name 'State' -Value $state -Type String
}
# files of an earlier version that no longer belong to it go, when nobody changed them
function Remove-Stale($known, $sources) {
    foreach ($rel in @($known.Keys)) {
        if ($sources.Contains($rel)) { continue }
        $to = Get-Target $rel
        if ([IO.File]::Exists($to) -and @($known[$rel]) -contains (Get-Sha $to)) { Remove-One $to }
        $known.Remove($rel)
    }
}
function Copy-Into([string]$from, [string]$to) {
    [void][IO.Directory]::CreateDirectory((Split-Path $to -Parent))
    Copy-One $from $to
}
# half renewed, there is nothing to start: the game's program and ours go first and are copied last, changed or not
function Remove-Programs($todo) {
    foreach ($t in $todo) {
        if ($last -notcontains $t.rel -or $t.state -eq 'theirs') { continue }
        Remove-One (Get-Target $t.rel)
        $t.state = 'copy'
    }
}
function Copy-Listed($todo) {
    foreach ($t in @($todo | Where-Object { $last -notcontains $_.rel }) + @($todo | Where-Object { $last -contains $_.rel })) {
        if ($t.state -eq 'copy') { Copy-Into $t.from (Get-Target $t.rel) }
        elseif ($t.state -eq 'theirs') { Say "  kept, it was changed here: $($t.rel)" }
    }
}
# the game's own settings for this user (the launcher writes them again): the renderer, 32-bit colour, no scaling
function Set-GameSettings {
    $key = Get-GameKey (Join-Path $one 'EE-AOC.exe')
    if (-not (Test-Path -LiteralPath $key)) { New-Item -Path $key -Force | Out-Null }
    Set-ItemProperty -LiteralPath $key -Name 'Rasterizer Name' -Value '@EEP_RENDERER_NAME@' -Type String
    foreach ($n in 'Game Bit Depth', 'Texture Bit Depth') { Set-ItemProperty -LiteralPath $key -Name $n -Value 32 -Type DWord }
    $layers = 'HKCU:\Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers'
    if (-not (Test-Path -LiteralPath $layers)) { New-Item -Path $layers -Force | Out-Null }
    New-ItemProperty -Path $layers -Name (Join-Path $one 'EE-AOC.exe') -Value '~ HIGHDPIAWARE' -PropertyType String -Force | Out-Null
}
function Get-Plan($sources, $known) {
    foreach ($rel in $sources.Keys) {
        $hash = Get-Sha $sources[$rel]
        [pscustomobject]@{ rel = $rel; from = $sources[$rel]; hash = $hash; state = Get-State $rel (Get-Target $rel) $hash $known }
    }
}
function Install-One {
    foreach ($d in $EmpireEarth, $Conquest) { if (-not $d -or -not (Test-Path -LiteralPath $d)) { Stop-With 1 "The game in '$d' was not found." } }
    if (-not (Test-Path -LiteralPath (Join-Path $Conquest 'EE-AOC.exe'))) { Stop-With 1 "No EE-AOC.exe in $Conquest." }
    $why = Get-Refusal
    if ($why) { Stop-With 2 $why }
    $on = Get-Running $one
    if ($on.Count) { Stop-With 5 "Close it first: $($on -join ', ')." }
    if ((Test-Own) -and -not (Test-ListTrusted)) { Stop-With 1 "$list was changed by somebody else." }
    if ($CheckOnly) { Say "The one game can be made in $one" Green; return }
    $sources = Get-Sources
    $known = Read-List
    $todo = @(Get-Plan $sources $known)
    Test-Room $todo
    [void][IO.Directory]::CreateDirectory($one)
    Set-Record 'copying'
    if ($Prepare) { return }
    Say "Copying both games into $one (this takes a few minutes)..."
    Remove-Programs $todo
    foreach ($t in $todo) {
        if ($t.state -eq 'theirs') { continue }
        $known[$t.rel] = @(@($known[$t.rel]) + $t.hash | Where-Object { $_ } | Select-Object -Unique)
    }
    Write-List $known                                                   # before the first file: a half copy can be removed
    Copy-Listed $todo
    $player = Get-PlayerFiles
    foreach ($rel in $player.Keys) { $to = Get-Target $rel; if (-not [IO.File]::Exists($to)) { Copy-Into $player[$rel] $to } }
    Remove-Stale $known $sources
    foreach ($t in $todo) { if ($t.state -ne 'theirs') { $known[$t.rel] = @($t.hash) } }
    Write-List $known
    Set-Record 'done'
    Set-GameSettings
    Add-Copy 'OneGame' $one
    if ($env:OS -eq 'Windows_NT') { try { [void](Add-Shortcuts $one -OnlyNew) } catch { Say "Could not create the shortcuts: $($_.Exception.Message)" Yellow } }
    Say 'The one game is ready. In the game: Play Campaign > Custom Campaign.' Green
}

# ---------------------------------------------------------------- remove it
# the renderer goes with the last copy that has it: the game's own again for a copy that stays
function Reset-Renderer {
    $exe = Join-Path $one 'EE-AOC.exe'
    $key = Get-GameKey $exe
    $sharing = @(Get-OtherCopies $one | Where-Object { $p = Join-Path $_ 'EE-AOC.exe'; (Test-Path -LiteralPath $p) -and (Get-GameKey $p) -eq $key })
    if ($sharing.Count -or -not (Test-Path -LiteralPath $key)) { return }
    if ((Get-ItemProperty -LiteralPath $key).'Rasterizer Name' -eq '@EEP_RENDERER_NAME@') { Set-ItemProperty -LiteralPath $key -Name 'Rasterizer Name' -Value 'Direct3D Hardware TnL' -Type String }
}
# the listed files that are as they were written go; the folders that are empty then
function Remove-Listed($known) {
    $folders = @{}
    foreach ($rel in $known.Keys) {
        $p = Get-SafePath $one $rel
        if (-not $p) { Say "  not touched, a link: $rel" Yellow; continue }
        if ([IO.File]::Exists($p) -and @($known[$rel]) -contains (Get-Sha $p)) { Remove-One $p }
        for ($d = Split-Path $rel -Parent; $d; $d = Split-Path $d -Parent) { $folders[$d] = 1 }
    }
    foreach ($d in $folders.Keys | Sort-Object { $_.Length } -Descending) {
        $sub = Get-SafePath $one $d
        if ($sub -and [IO.Directory]::Exists($sub) -and -not [IO.Directory]::GetFileSystemEntries($sub).Length) { [IO.Directory]::Delete($sub) }
    }
}
function Uninstall-One {
    if (-not (Test-Own)) { Stop-With 4 "The one game is not installed in $one." }
    if (Test-LinkedPath $one) { Stop-With 1 "$one goes through a link to another place." }
    $on = Get-Running $one
    if ($on.Count) { Stop-With 5 "Close it first: $($on -join ', ')." }
    if (-not (Test-ListTrusted)) { Stop-With 1 "$list was changed by somebody else." }
    Reset-Renderer
    if ($env:OS -eq 'Windows_NT') { Remove-Shortcuts $one @(Get-OtherCopies $one) }
    $known = Read-List
    # the renderer makes this copy of the game's own renderer at a start, so no list has it
    $base = '@EEP_DIR@\@EEP_FILE_PREFIX@tnl_base.dll'
    $made = Get-SafePath $one $base
    if ($made -and [IO.File]::Exists($made)) { $known[$base] = @(Get-Sha $made) }
    Remove-Listed $known
    foreach ($n in '@EEP_LOG@', '@EEP_FILE_PREFIX@cursor.txt', $listName) { Remove-One (Join-Path $one $n) }
    Remove-Copy $one
    Remove-Item -LiteralPath $record -Recurse -Force
    if ([IO.Directory]::Exists($one) -and -not [IO.Directory]::GetFileSystemEntries($one).Length) { [IO.Directory]::Delete($one); Say "Removed $one" Green }
    else { Say "Removed the one game. Your saved games and other files stay in $one" Green }
}

if ($Uninstall) { Uninstall-One } else { Install-One }
exit 0
