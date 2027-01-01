# @EEP_TITLE@ mod - uninstaller: puts back everything the installer changed.
#   -Library   only defines the functions below: the installer uses the same checks, patch list and names
# Exit codes: 0 done, 1 stopped (run it again), 3 done, but something could not be put back (it says what),
#             4 @EEP_NAME@ is not installed there, 5 the game or the launcher is running (nothing was changed)
param([string]$GameDir = '', [switch]$Library)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
function Say($msg, $color = 'Gray') { Write-Host $msg -ForegroundColor $color }

# ================================================================ shared with the installer
# Setup runs these scripts as administrator, but some of what they read can be changed by every user of the PC:
# Data (the launcher and the game write there) and, on an older install, @EEP_BACKUP_DIR@. So a listed name is used
# only when it is a file @EEP_NAME@ installs, inside the game folder and not behind a link, and a saved original is
# only put back with administrator rights when it is still the file that was saved (its SHA-256 is in HKLM).

function Get-FullPath([string]$p) { return $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($p) }
function Test-Admin {
    try { return ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator) }
    catch { return $false }
}
# Each edition's program keeps its settings under a key of its own (NeoEE's; Steam's The Art of Conquest has Mad Doc's):
# the program file names it, so it is read there and never guessed from the folder.
function Get-UsualKey([string]$exePath) {        # the name for a program that holds no known one
    if ((Split-Path $exePath -Leaf) -ine 'EE-AOC.exe') { return 'HKCU:\Software\SSSI\Empire Earth' }
    if (Test-Path -LiteralPath (Join-Path (Split-Path $exePath -Parent) 'neoee.dll')) { return 'HKCU:\Software\Neo\Art of Conquest' }
    return 'HKCU:\Software\SSSI\Art of Conquest'
}
function Get-GameKey([string]$exePath) {
    # Steam's The Art of Conquest also names Empire Earth's key, to find Empire Earth: its own comes first
    $known = if ((Split-Path $exePath -Leaf) -ieq 'EE-AOC.exe') {
        'HKCU:\Software\Neo\Art of Conquest', ('HKCU:' + '\Software\Mad Doc Software\EE-AOC'), 'HKCU:\Software\SSSI\Art of Conquest'
    } else { 'HKCU:\Software\Neo\Empire Earth', 'HKCU:\Software\SSSI\Empire Earth' }
    try {
        $t = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes((Get-FullPath $exePath)))
        foreach ($k in $known) { if ($t.Contains($k.Substring(6) + "`0")) { return $k } }
    } catch { }
    return Get-UsualKey $exePath
}
# which copy of the game this is: NeoEE's, Steam's (in a "steamapps" folder) or any other (EE: GOG, CD).
# Setup and the launcher tell them apart in the same way.
function Get-Edition([string]$dir) {
    if (Test-Path -LiteralPath (Join-Path $dir 'neoee.dll')) { return 'NeoEE' }
    if ($dir -match '[\\/]steamapps[\\/]') { return 'Steam' }
    return 'EE'
}

# ---- files
# the full path of a name from a list, or $null when it leaves the game folder or goes through a link
function Get-SafePath([string]$dir, [string]$rel) {
    if (-not $rel -or $rel -match '^[\\/]|[:*?"<>|]') { return $null }
    $at = (Get-FullPath $dir).TrimEnd('\', '/')
    foreach ($part in $rel -split '[\\/]') {
        if ($part.Trim(' ', '.') -eq '') { return $null }        # "..", "." and names Windows reads as those
        $at = Join-Path $at $part
        if (Test-Link $at) { return $null }
    }
    return Get-FullPath $at
}
function Test-Link([string]$p) {
    try { return ([IO.File]::GetAttributes((Get-FullPath $p)) -band [IO.FileAttributes]::ReparsePoint) -ne 0 } catch { return $false }
}
# is it a file the installer puts there? The game's own programs and archives never are.
function Test-Ours([string]$rel) {
    foreach ($p in '@EEP_DIR@\*', '@EEP_LAUNCHER_EXE@', '@EEP_DLL@', '@EEP_INI@', 'WONLobby.cfg', 'Data\db\*.dat', 'Data\Textures\*',
                   'Data\WONLobby Resources\*', 'DDraw.dll', 'D3DImm.dll', 'dgVoodoo.conf') {
        if (($rel -replace '/', '\') -like $p) { return $true }
    }
    return $false
}
# a new file in the place of the old one (never written through a link to somewhere else)
function Copy-One([string]$from, [string]$to) {
    $from = Get-FullPath $from; $to = Get-FullPath $to
    Remove-One $to
    [IO.File]::Copy($from, $to, $true)
}
function Remove-One([string]$p) {
    $p = Get-FullPath $p
    if ([IO.File]::Exists($p)) { [IO.File]::SetAttributes($p, [IO.FileAttributes]::Normal); [IO.File]::Delete($p) }
}
# write next to it, then rename: the file is the old one or the new one, never half of it
function Write-Whole([string]$p, [byte[]]$bytes) {
    $p = Get-FullPath $p; $tmp = $p + '@EEP_TMP_NEW@'
    Remove-One $tmp
    [IO.File]::WriteAllBytes($tmp, $bytes)
    if ([IO.File]::Exists($p)) {
        [IO.File]::SetAttributes($p, [IO.FileAttributes]::Normal)
        try { [IO.File]::Replace($tmp, $p, [NullString]::Value); return } catch { [IO.File]::Delete($p) }      # not on every kind of drive
    }
    [IO.File]::Move($tmp, $p)
}
# a folder with all in it; a link in it goes, what it points to stays
function Remove-Tree([string]$p) {
    $p = Get-FullPath $p
    if (Test-Link $p) { if ([IO.Directory]::Exists($p)) { [IO.Directory]::Delete($p) } else { [IO.File]::Delete($p) }; return }
    if ([IO.File]::Exists($p)) { Remove-One $p; return }
    if (-not [IO.Directory]::Exists($p)) { return }
    foreach ($e in [IO.Directory]::GetFileSystemEntries($p)) { Remove-Tree $e }
    [IO.Directory]::Delete($p)
}
function Write-Lines([string]$p, $lines) { Write-Whole $p ([Text.Encoding]::UTF8.GetBytes((@($lines) + '') -join "`r`n")) }
function Read-Lines([string]$p) {
    if (-not (Test-Path -LiteralPath $p)) { return @() }
    $b = [IO.File]::ReadAllBytes((Get-FullPath $p))
    try { $t = (New-Object Text.UTF8Encoding($false, $true)).GetString($b) } catch { $t = [Text.Encoding]::Default.GetString($b) }   # before 3.11.0
    return @($t.TrimStart([char]0xFEFF) -split '\r?\n' | Where-Object { $_ })
}
function Get-Sha([string]$p) { return (Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash }

# ---- @EEP_NAME@'s own programs (3.13.2)
# The ones in a folder that are missing, cannot be read (an antivirus holds them) or are not those of the package: full
# paths. The package has their SHA-256 in programs.txt; The Art of Conquest gets no spare copy of the renderer.
function Get-Lost([string]$pkg, [string]$dir) {
    $all = @(Read-Lines (Join-Path $pkg 'programs.txt'))
    if (-not $all.Count) { return Join-Path $pkg 'programs.txt' }
    foreach ($l in $all) {
        $h, $rel = $l -split "`t", 2
        if ((Split-Path $rel -Parent) -and (Test-Path -LiteralPath (Join-Path $dir 'EE-AOC.exe'))) { continue }
        $p = Join-Path $dir $rel
        $is = ''
        try { $is = Get-Sha $p } catch { }
        if ($is -ne $h) { $p }
    }
}
function Say-Lost($lost) {
    foreach ($p in $lost) { Say "  missing or changed: $p" Red }
    Say 'An antivirus has probably taken it. Look in its list (Windows Security > Virus & threat protection > Protection history).' Yellow
}

# ---- the player's own files
# HKLM\@EEP_REG_KEY@ (always the 32-bit part of the registry, where Setup and the launcher look too)
function Get-MachineKey {
    if ([Environment]::Is64BitProcess) { return 'HKLM:\@EEP_REG_KEY@'.Replace('Software\', 'Software\WOW6432Node\') }
    return 'HKLM:\@EEP_REG_KEY@'
}
function Get-HashKey([string]$dir) {                      # one key for each game folder
    $b = [Text.Encoding]::UTF8.GetBytes((Get-FullPath $dir).TrimEnd('\', '/').ToLowerInvariant())
    $h = [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash($b)) -replace '-', ''
    return "$(Get-MachineKey)\Originals\$($h.Substring(0, 16))"
}
function Save-Hash([string]$dir, [string]$name, [string]$hash) {
    if (-not (Test-Admin)) { return }
    $k = Get-HashKey $dir
    if (-not (Test-Path -LiteralPath $k)) { New-Item -Path $k -Force | Out-Null }
    Set-ItemProperty -LiteralPath $k -Name $name -Value $hash -Type String
}
# may this saved file be put back? Without administrator rights nothing is gained by a changed one.
function Test-Original([string]$dir, [string]$name, [string]$file) {
    if (-not (Test-Admin)) { return $true }
    $k = Get-HashKey $dir
    if (-not (Test-Path -LiteralPath $k)) { return $false }
    $saved = (Get-ItemProperty -LiteralPath $k).$name
    return [bool]$saved -and $saved -eq (Get-Sha $file)
}
# keep the player's file for the uninstaller: once, complete, and never written over
function Save-Original([string]$dir, [string]$name, [string]$from, [string]$to) {
    if (Test-Path -LiteralPath $to) { return $false }
    [void][IO.Directory]::CreateDirectory((Split-Path (Get-FullPath $to) -Parent))
    $tmp = $to + '@EEP_TMP_NEW@'
    Copy-One $from $tmp
    $hash = Get-Sha $from
    if ((Get-Sha $tmp) -ne $hash) { throw "The copy of $from is not complete." }
    Save-Hash $dir $name $hash
    [IO.File]::Move((Get-FullPath $tmp), (Get-FullPath $to))
    return $true
}

# ---- Empire Earth.exe
# address, original bytes, new bytes   (GOG / Gold "Empire Earth.exe" and NeoEE's: the same code at the same
# addresses, the files are laid out differently - the address is turned into a place in the file below)
$patches = @(
    @(0x538B38, '00030000', 'a0050000', 'menu height 768 -> 1440'),
    @(0x538B3D, '00040000', '000a0000', 'menu width 1024 -> 2560'),
    @(0x65F2F9, '00030000', 'a0050000', 'leaving a game: height 768 -> 1440'),
    @(0x65F304, '00040000', '000a0000', 'leaving a game: width 1024 -> 2560'),
    @(0x65FAC9, '00030000', 'a0050000', 'game teardown: height 768 -> 1440'),
    @(0x65FACE, '00040000', '000a0000', 'game teardown: width 1024 -> 2560'),
    @(0x661358, '00030000', 'a0050000', 'post-game summary: height 768 -> 1440'),
    @(0x66135D, '00040000', '000a0000', 'post-game summary: width 1024 -> 2560'),
    @(0x82C700, '0000a4c1', '000028c2', 'camera zoom -20.5 -> -42'),
    @(0x82C704, '00000c42', '00006842', 'view distance 35 -> 58'),
    @(0x833AFC, '0000d841', 'b0f83242', 'sound fade start 27 -> 44.7'),
    @(0x833B00, '00000c42', '00006842', 'sound fade end 35 -> 58'),
    @(0x833B04, '0000003e', '967b9a3d', 'sound fade slope')
)
function Get-PeStart([byte[]]$b) {
    if ($b.Length -lt 0x40) { return -1 }
    $pe = [BitConverter]::ToInt32($b, 0x3C)
    if ($pe -lt 0 -or $pe + 24 -gt $b.Length) { return -1 }
    return $pe
}
function Get-FileOffset([byte[]]$b, [int]$va) {
    $pe = Get-PeStart $b
    if ($pe -lt 0) { return -1 }
    $n = [BitConverter]::ToUInt16($b, $pe + 6)
    $sec = $pe + 24 + [BitConverter]::ToUInt16($b, $pe + 20); $rva = $va - 0x400000
    if ($sec + 40 * $n -gt $b.Length) { return -1 }
    for ($i = 0; $i -lt $n; $i++) {
        $o = $sec + 40 * $i
        $sva = [BitConverter]::ToInt32($b, $o + 12); $raw = [BitConverter]::ToInt32($b, $o + 16); $ptr = [BitConverter]::ToInt32($b, $o + 20)
        if ($rva -ge $sva -and $rva + 4 -le $sva + $raw -and $ptr + $rva - $sva + 4 -le $b.Length) { return $ptr + $rva - $sva }
    }
    return -1
}
# put the patches into the exe's bytes, or take them out again (-Undo); a place that holds anything else stays as it is
function Edit-Exe([byte[]]$b, [switch]$Undo) {
    $r = @{ changed = 0; already = 0; skipped = @() }
    foreach ($p in $patches) {
        $from = $p[1]; $to = $p[2]
        if ($Undo) { $from = $p[2]; $to = $p[1] }
        $off = Get-FileOffset $b $p[0]
        if ($off -lt 0) { $r.skipped += "$($p[3]): not in this exe build"; continue }
        $cur = ([BitConverter]::ToString($b, $off, 4) -replace '-', '').ToLowerInvariant()
        if ($cur -eq $to) { $r.already++; continue }
        if ($cur -ne $from) { $r.skipped += "$($p[3]): unexpected bytes in this exe build"; continue }
        for ($i = 0; $i -lt 4; $i++) { $b[$off + $i] = [Convert]::ToByte($to.Substring($i * 2, 2), 16) }
        $r.changed++
    }
    return $r
}
# the exe's "may use up to 4 GB of memory" mark
function Get-BigMemory([byte[]]$b) { $pe = Get-PeStart $b; return $pe -ge 0 -and ($b[$pe + 0x16] -band 0x20) -ne 0 }
function Set-BigMemory([byte[]]$b, [bool]$on) {
    $pe = Get-PeStart $b
    if ($pe -lt 0 -or (Get-BigMemory $b) -eq $on) { return $false }
    $b[$pe + 0x16] = $b[$pe + 0x16] -bxor 0x20
    return $true
}

# ---- what runs, the other copies, the shortcuts
# the programs of the game folder that are running (the launcher may just be closing: up to 5 seconds)
function Get-Running([string]$dir) {
    $root = (Get-FullPath $dir).TrimEnd('\', '/') + [IO.Path]::DirectorySeparatorChar
    $tools = $root + '@EEP_TOOLS_DIR@' + [IO.Path]::DirectorySeparatorChar          # Setup's uninstaller is here
    for ($i = 0; ; $i++) {
        $on = @()
        foreach ($p in Get-Process) {
            $f = $null
            try { $f = $p.Path } catch { }
            if ($f -and $f.StartsWith($root, 'OrdinalIgnoreCase') -and -not $f.StartsWith($tools, 'OrdinalIgnoreCase')) { $on += Split-Path $f -Leaf }
        }
        if (-not $on.Count -or $i -ge 10) { return ,@($on | Sort-Object -Unique) }
        Start-Sleep -Milliseconds 500
    }
}
# 3.9.9: every copy with @EEP_NAME@ is listed for the launcher's game picker (this user) and for these scripts (HKLM)
function Get-CopyKeys {
    $k = @("$(Get-MachineKey)\Copies")
    if (-not (Test-Admin)) { $k += 'HKCU:\@EEP_REG_KEY@\Copies' }       # an administrator does not go by a user's own list
    return $k
}
$copyNames = 'EE', 'Steam', 'NeoEE', 'AoC', 'SteamAoC', 'NeoAoC', 'OneGame'
function Test-SameFolder([string]$a, [string]$b) { return $a.TrimEnd('\', '/') -ieq $b.TrimEnd('\', '/') }
function Add-Copy([string]$name, [string]$dir) {
    foreach ($k in "$(Get-MachineKey)\Copies", 'HKCU:\@EEP_REG_KEY@\Copies') {
        try {
            if (-not (Test-Path -LiteralPath $k)) { New-Item -Path $k -Force | Out-Null }
            $have = Get-ItemProperty -LiteralPath $k                    # before 3.11.0 Steam's copy was listed as EE
            foreach ($n in $copyNames) { if ($n -ne $name -and $have.$n -and (Test-SameFolder $have.$n $dir)) { Remove-ItemProperty -LiteralPath $k -Name $n } }
            Set-ItemProperty -LiteralPath $k -Name $name -Value $dir -Type String
        } catch { }                                                     # HKLM without administrator rights
    }
}
function Remove-Copy([string]$dir) {
    foreach ($k in "$(Get-MachineKey)\Copies", 'HKCU:\@EEP_REG_KEY@\Copies') {
        if (-not (Test-Path -LiteralPath $k)) { continue }
        $have = Get-ItemProperty -LiteralPath $k
        $left = 0
        foreach ($n in $copyNames) {
            if (-not $have.$n) { continue }
            if (Test-SameFolder $have.$n $dir) { Remove-ItemProperty -LiteralPath $k -Name $n -ErrorAction SilentlyContinue } else { $left++ }
        }
        if (-not $left) { Remove-Item -LiteralPath $k -Recurse -Force -ErrorAction SilentlyContinue }          # that was the last one
    }
}
# a name that may hold [ and ], for the parameters that take patterns
function Get-Literal([string]$name) { return [WildcardPattern]::Escape($name) }
function Get-OtherCopies([string]$dir) {
    $out = @()
    foreach ($k in Get-CopyKeys) {
        if (-not (Test-Path -LiteralPath $k)) { continue }
        $have = Get-ItemProperty -LiteralPath $k
        foreach ($n in $copyNames) {
            $d = $have.$n
            if ($d -and -not (Test-SameFolder $d $dir) -and $out -notcontains $d -and (Test-Path -LiteralPath (Join-Path $d '@EEP_LAUNCHER_EXE@'))) { $out += $d }
        }
    }
    return $out
}
# The one shortcut, on the desktop and in the Start menu. Setup runs as administrator, which may be another account
# than the player's: it makes them for all users.
function Get-Shortcuts([bool]$all) {
    $names = if ($all) { 'CommonDesktopDirectory', 'CommonPrograms' } else { 'Desktop', 'Programs' }
    foreach ($n in $names) {
        $d = [Environment]::GetFolderPath($n)
        if ($d -and (Test-Path -LiteralPath $d)) { Join-Path $d '@EEP_SHORTCUT@.lnk' }
    }
}
# the game folder a shortcut of @EEP_NAME@ opens ('' when it opens anything else)
function Get-ShortcutTarget([string]$lnk) {
    if (-not (Test-Path -LiteralPath $lnk)) { return '' }
    try { $t = (New-Object -ComObject WScript.Shell).CreateShortcut($lnk).TargetPath } catch { return '' }
    if (-not $t -or (Split-Path $t -Leaf) -ine '@EEP_LAUNCHER_EXE@') { return '' }
    return Split-Path $t -Parent
}
function Set-Shortcut([string]$lnk, [string]$dir) {
    $s = (New-Object -ComObject WScript.Shell).CreateShortcut($lnk)
    $s.TargetPath = Join-Path $dir '@EEP_LAUNCHER_EXE@'
    $s.WorkingDirectory = $dir
    $s.IconLocation = "$($s.TargetPath),0"
    $s.Description = '@EEP_TITLE@ - pick the game (Steam, GOG, NeoEE, The Art of Conquest), the HUD size and graphics, then play'
    $s.Save()
}
function Add-Shortcuts([string]$dir, [switch]$OnlyNew) {
    $all = Test-Admin
    if ($all) { foreach ($l in Get-Shortcuts $false) { if (Get-ShortcutTarget $l) { Remove-One $l } } }      # before 3.11.0: one user's own
    foreach ($l in Get-Shortcuts $all) {
        $now = Get-ShortcutTarget $l
        if ($OnlyNew -and $now -and (Test-Path -LiteralPath (Join-Path $now '@EEP_LAUNCHER_EXE@'))) { continue }
        Set-Shortcut $l $dir
        $l
    }
}
# all copies share the shortcut: when another copy with @EEP_NAME@ stays, it opens that one's launcher
function Remove-Shortcuts([string]$dir, $others) {
    foreach ($l in @(Get-Shortcuts $true) + @(Get-Shortcuts $false)) {
        $now = if ($l) { Get-ShortcutTarget $l } else { '' }
        if (-not $now -or -not (Test-SameFolder $now $dir)) { continue }
        if (@($others).Count) { Set-Shortcut $l @($others)[0] } else { Remove-One $l }
    }
}
# ---- The Art of Conquest's settings: copies whose programs keep them under one key share them. Each copy has a list of
# what was there before it; the copy that goes hands what it knows on, and the last one puts the settings back.
$settingNames = 'Rasterizer Name', 'Game Bit Depth', 'Texture Bit Depth', 'Game Window Width', 'Game Window Height'
$oursLine = "Rasterizer Name`tString`t@EEP_RENDERER_NAME@"
# where a copy has its list: the one game has no backup folder
function Get-SettingsList([string]$dir) {
    $in = if (Test-Path -LiteralPath (Join-Path $dir '@EEP_DIR@-onegame.txt')) { '@EEP_TOOLS_DIR@' } else { '@EEP_BACKUP_DIR@' }
    return Join-Path $dir "$in\aoc_registry.txt"
}
# the other copies whose program keeps its settings under this key
function Get-Sharing([string]$dir, [string]$k) {
    return @(Get-OtherCopies $dir | Where-Object { $p = Join-Path $_ 'EE-AOC.exe'; (Test-Path -LiteralPath $p) -and (Get-GameKey $p) -eq $k })
}
# was the saved list made from this key? (lists before 3.13.0 do not say: they were made from the usual one)
function Test-SavedFrom($lines, [string]$k, [string]$usual) {
    $said = @($lines | Where-Object { $_ -like "Key`t*" })
    if ($said.Count) { return ($said[0] -split "`t", 3)[2] -eq $k }
    return $k -eq $usual
}
# what these settings are now, as lines for the list; those that $kept has already are left out
function Get-SettingLines([string]$k, $keep, $kept) {
    foreach ($n in $keep) {
        if (@($kept | Where-Object { $_ -like "$n`t*" }).Count) { continue }
        $v = (Get-ItemProperty -LiteralPath $k -ErrorAction SilentlyContinue).$n
        if ($null -eq $v) { "$n`t-`t" } elseif ($v -is [string]) { "$n`tString`t$v" } else { "$n`tDWord`t$v" }
    }
}
# the settings back as the saved list has them; without one, only what EE+ itself chose goes
function Restore-Settings([string]$k, $lines) {
    if (-not (Test-Path -LiteralPath $k)) { return }
    if (-not @($lines).Count) {
        if ((Get-ItemProperty -LiteralPath $k).'Rasterizer Name' -ne '@EEP_RENDERER_NAME@') { return }
        $lines = @("Rasterizer Name`tString`tDirect3D Hardware TnL")
    }
    foreach ($l in $lines) {
        $p = $l -split "`t", 3
        if ($p.Count -lt 3 -or $p[0] -notin $settingNames) { continue }
        if ($p[2] -eq '@EEP_RENDERER_NAME@') { $p[2] = 'Direct3D Hardware TnL' }
        if ($p[1] -eq '-') { Remove-ItemProperty -LiteralPath $k -Name $p[0] -ErrorAction SilentlyContinue }
        elseif ($p[1] -eq 'String') { Set-ItemProperty -LiteralPath $k -Name $p[0] -Value $p[2] -Type String }
        elseif ($p[2] -match '^\d{1,9}$') { Set-ItemProperty -LiteralPath $k -Name $p[0] -Value ([int]$p[2]) -Type DWord }
    }
}
# a copy goes and $to stays: a list made when EE+ was there already gets the settings from before it, and any list the
# lines it does not have
function Send-Settings([string]$to, [string]$k, $lines) {
    if (-not @($lines).Count) { return }
    $list = Get-SettingsList $to
    if (-not (Get-SafePath $to $list.Substring($to.TrimEnd('\', '/').Length + 1))) { return }
    $theirs = @(Read-Lines $list)
    if ($theirs.Count -and -not (Test-SavedFrom $theirs $k (Get-UsualKey (Join-Path $to 'EE-AOC.exe')))) { $theirs = @() }
    $first = @($theirs); $more = @($lines)
    if (-not $theirs.Count -or $theirs -contains $oursLine) { $first = @($lines); $more = @($theirs) }
    $have = @($first | ForEach-Object { ($_ -split "`t", 2)[0] })
    [void][IO.Directory]::CreateDirectory((Split-Path $list -Parent))
    Write-Lines $list ($first + @($more | Where-Object { $have -notcontains ($_ -split "`t", 2)[0] }))
}
if ($Library) { return }

# ================================================================ uninstall
if (-not $GameDir) {
    foreach ($c in @((Split-Path $here -Parent), $here)) {
        if (Test-Path -LiteralPath (Join-Path $c 'Empire Earth.exe')) { $GameDir = $c; break }
    }
}
$onWindows = ($env:OS -eq 'Windows_NT')
$backup = if ($GameDir) { Join-Path $GameDir '@EEP_BACKUP_DIR@' } else { '' }
if (-not $GameDir -or -not (Test-Path -LiteralPath $backup)) { Say 'No @EEP_TITLE@ installation found.' Yellow; exit 4 }
if (Test-Link $backup) { Say "$backup is a link to another place: nothing was changed." Red; exit 1 }
$on = Get-Running $GameDir
if ($on.Count) { Say "Close it first, then try again: $($on -join ', '). Nothing was changed." Red; exit 5 }

$notBack = @()                                              # saved files that were not put back, and why it says so
# a saved original back in its place; $false when it is not the file that was saved
function Restore-Original([string]$name, [string]$saved, [string]$to) {
    if ((Test-Link $saved) -or -not (Test-Original $GameDir $name $saved)) { $script:notBack += $name; return $false }
    [void][IO.Directory]::CreateDirectory((Split-Path $to -Parent))
    Copy-One $saved $to
    return $true
}

# the exe: @EEP_NAME@'s changes come out of the one that is there. NeoEE's updater may have put a newer one there since
# the install: the saved one is only for an exe that is gone.
$exe = Join-Path $GameDir 'Empire Earth.exe'
$orig = Join-Path $backup 'Empire Earth.exe'
if (Test-Path -LiteralPath $exe) {
    $bytes = [IO.File]::ReadAllBytes((Get-FullPath $exe))
    $n = 0
    if ((Get-GameKey $exe) -notlike '*\Neo\*') { $n = (Edit-Exe $bytes -Undo).changed }
    if ((Test-Path -LiteralPath $orig) -and (Set-BigMemory $bytes (Get-BigMemory ([IO.File]::ReadAllBytes((Get-FullPath $orig)))))) { $n++ }
    if ($n) { Write-Whole $exe $bytes; Say "Empire Earth.exe is as it was ($n changes taken out)" }
} elseif ((Test-Path -LiteralPath $orig) -and (Restore-Original 'Empire Earth.exe' $orig (Get-FullPath $exe))) { Say 'Restored Empire Earth.exe' }

# the Engineer's rules, which the launcher copies (on NeoEE they are not in the list): before their original goes
$rules = Join-Path $GameDir '@EEP_DIR@\rules\dbtechtree.dat'
$act = Get-SafePath $GameDir 'Data\db\dbtechtree.dat'
$saved = Join-Path $backup 'files\Data\db\dbtechtree.dat'
if ($act -and (Test-Path -LiteralPath $act) -and (Test-Path -LiteralPath $rules) -and (Get-Sha $act) -eq (Get-Sha $rules)) {
    if (-not (Test-Path -LiteralPath $saved)) { Remove-One $act; Say 'Removed the Engineer rules' }
    elseif (Restore-Original 'Data\db\dbtechtree.dat' $saved $act) { Say 'Put back the rules file from before' }
    else { Remove-One $act }
}

# 3.9.3: the launcher's hotkeys file (Data\db\dbButtons.dat): another mod's file back, or none
$hkAct = Get-SafePath $GameDir '@EEP_DIR@\hotkeys\active.txt'
$hkCur = Get-SafePath $GameDir 'Data\db\dbButtons.dat'
$hkBase = Get-SafePath $GameDir '@EEP_DIR@\hotkeys\dbbuttons.base.dat'
if ($hkAct -and $hkCur -and $hkBase -and (Test-Path -LiteralPath $hkAct)) {
    if (Test-Path -LiteralPath $hkBase) { Copy-One $hkBase $hkCur } else { Remove-One $hkCur }
    Remove-One $hkAct
    Say 'Removed the hotkeys file'
}

$manifestPath = Join-Path $backup 'manifest.txt'
$folders = @{}
$refused = 0
foreach ($rel in Read-Lines $manifestPath) {
    $rel = $rel -replace '/', '\'
    $p = if (Test-Ours $rel) { Get-SafePath $GameDir $rel } else { $null }
    if (-not $p) { $refused++; Say "  not touched, @EEP_NAME@ did not install it: $rel" Yellow; continue }
    $b = Join-Path $backup "files\$rel"
    if (-not (Test-Path -LiteralPath $b) -or -not (Restore-Original $rel $b $p)) { Remove-One $p }
    for ($d = Split-Path $rel -Parent; $d; $d = Split-Path $d -Parent) { $folders[$d] = 1 }
}
# 3.4: the original "Epoch" texts (Language.dll and the multiplayer room's texts)
$lang = Join-Path $backup 'Language.dll.original'
if ((Test-Path -LiteralPath $lang) -and (Restore-Original 'Language.dll' $lang (Get-FullPath (Join-Path $GameDir 'Language.dll')))) { Say 'Restored Language.dll' }
$lobbyBackup = Join-Path $backup 'lobby'                    # in Data, which every user may change: nothing to protect but the way there
if ((Test-Path -LiteralPath $lobbyBackup) -and -not (Test-Link $lobbyBackup)) {
    foreach ($f in Get-ChildItem -LiteralPath $lobbyBackup -Filter '*.cfg' -File) {
        $to = Get-SafePath $GameDir "Data\WONLobby Resources\$($f.Name)"
        if ($to -and -not (Test-Link $f.FullName) -and (Test-Path -LiteralPath (Split-Path $to -Parent))) { Copy-One $f.FullName $to }
    }
    Say 'Restored the multiplayer room texts'
}
foreach ($f in 'Language.dll@EEP_TMP_OLD@', 'Language.dll@EEP_TMP_NEW@', 'Empire Earth.exe@EEP_TMP_NEW@', '@EEP_INI@.new', '@EEP_FILE_PREFIX@cursor.txt', '@EEP_LOG@') { Remove-One (Join-Path $GameDir $f) }

$others = @(Get-OtherCopies $GameDir)
if ($onWindows) { Remove-Shortcuts $GameDir $others }

# @EEP_NAME@'s own folder (with what the launcher and the renderer wrote there: hotkeys, open_ports.txt), and folders it made that are empty now
$modDir = Get-SafePath $GameDir '@EEP_DIR@'
if ($modDir) { Remove-Tree $modDir }
foreach ($d in $folders.Keys | Sort-Object { $_.Length } -Descending) {
    $sub = Get-SafePath $GameDir $d
    if ($sub -and [IO.Directory]::Exists($sub) -and -not [IO.Directory]::GetFileSystemEntries($sub).Length) { [IO.Directory]::Delete($sub) }
}
Say 'Removed the @EEP_NAME@ menus, HUD layout, launcher and renderer'

# the game's video settings. Steam's and GOG's copies share them: they stay while another copy needs them, and
# that copy then keeps the settings from before for its own uninstaller.
$regBackup = Join-Path $backup 'registry.txt'
$key = Get-GameKey $exe
$ours = 'Rasterizer Name=@EEP_RENDERER_NAME@'
if ($onWindows -and (Test-Path -LiteralPath $regBackup)) {
    $lines = Read-Lines $regBackup
    $shares = @($others | Where-Object { (Test-Path -LiteralPath (Join-Path $_ 'Empire Earth.exe')) -and (Get-GameKey (Join-Path $_ 'Empire Earth.exe')) -eq $key })
    if ($shares.Count) {
        $theirs = Join-Path $shares[0] '@EEP_BACKUP_DIR@\registry.txt'
        if ((Read-Lines $theirs) -contains $ours -and $lines -notcontains $ours) { Write-Lines $theirs $lines }
        Say "The game's video settings stay: $($shares[0]) uses them too"
    } elseif (Test-Path -LiteralPath $key) {
        foreach ($line in $lines) {
            $n, $v = $line -split '=', 2
            if ($n -notin 'Game Window Width', 'Game Window Height', 'Game Bit Depth', 'Texture Bit Depth', 'Rasterizer Name') { continue }
            if ($line -eq $ours) { $v = 'Direct3D Hardware TnL' }        # the renderer goes: the game's own
            if ($v -eq '') { Remove-ItemProperty -LiteralPath $key -Name $n -ErrorAction SilentlyContinue }
            elseif ($n -eq 'Rasterizer Name') { Set-ItemProperty -LiteralPath $key -Name $n -Value $v -Type String }
            elseif ($v -match '^\d{1,9}$') { Set-ItemProperty -LiteralPath $key -Name $n -Value ([int]$v) -Type DWord }
        }
        Say 'Restored your previous video settings'
    }
}
if ($onWindows) {
    $layers = 'HKCU:\Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers'
    if (Test-Path -LiteralPath $layers) { Remove-ItemProperty -LiteralPath $layers -Name (Get-Literal $exe) -ErrorAction SilentlyContinue }
    Remove-Copy $GameDir
}

# everything is back: the list goes first (broken off after this, a listed file without its saved original would be
# taken for one of @EEP_NAME@'s), then the saved files. The ones not put back stay for the player to look at.
Remove-One $manifestPath
if ($notBack.Count) {
    foreach ($f in Get-ChildItem -LiteralPath $backup -Force) { if ($f.Name -notin 'files', 'Empire Earth.exe', 'Language.dll.original') { Remove-Tree $f.FullName } }
} else { Remove-Tree $backup }
$hk = Get-HashKey $GameDir
if ((Test-Admin) -and (Test-Path -LiteralPath $hk)) { Remove-Item -LiteralPath $hk -Recurse -Force }
if ($notBack.Count) {
    Say "@EEP_TITLE@ has been removed, but $($notBack.Count) of your own files were not put back: the saved copies are not the ones the installer made." Yellow
    Say "Look at them yourself in $backup ($(($notBack | Select-Object -Unique) -join ', '))." Yellow
    exit 3
}
if ($refused) { Say "@EEP_TITLE@ has been removed. $refused entries of its lists were not its own and were left alone." Yellow; exit 3 }
Say '@EEP_TITLE@ has been removed.' Green
exit 0
