# @EEP_TITLE@ - HUD size and screen size (@EEP_NAME@ 3.1)
# HUD: 100% = normal, 115% = large, 130% = extra large. The in-game HUD (panels, icons, counters and its
# text) grows by this much; menu text grows half as much, because the menus' boxes and lists were
# laid out for the normal size.
# Screen: 1920x1080, 2560x1440, 3440x1440 (ultrawide) or 3840x2160. The game runs at that resolution
# and the menus and HUD use the interface data made for it (@EEP_DIR@\screen\<size>\<hud>). Empty = keep
# the current one, or on a first install the monitor's own size when it is one of the four.
# Only files in Data\db change, all of them part of the mod. The launcher does the same.
param(
    [string]$GameDir = '',
    [string]$Size = '',            # 100, 115 or 130; empty = ask (or keep, when not interactive)
    [string]$Screen = '',          # 1920x1080, 2560x1440, 3440x1440, 3840x2160; empty = keep / the monitor's
    [switch]$Quiet
)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
. (Join-Path $here '@EEP_FILE_PREFIX@uninstall.ps1') -Library -GameDir $GameDir        # the functions they share
$onWindows = ($env:OS -eq 'Windows_NT')
function Say($msg, $color = 'Gray') { if (-not $Quiet) { Write-Host $msg -ForegroundColor $color } }

if (-not $GameDir) {
    foreach ($c in @((Split-Path $here -Parent), $here)) {
        if (Test-Path -LiteralPath (Join-Path $c 'Empire Earth.exe')) { $GameDir = $c; break }
    }
}
if (-not $GameDir -or -not (Test-Path -LiteralPath (Join-Path $GameDir 'Empire Earth.exe'))) {
    Write-Host 'Could not find "Empire Earth.exe". Put the @EEP_TOOLS_DIR@ folder inside your Empire Earth folder.' -ForegroundColor Red
    exit 1
}
$backup = Join-Path $GameDir '@EEP_BACKUP_DIR@'
if (-not (Test-Path -LiteralPath (Join-Path $backup 'manifest.txt'))) {
    Write-Host '@EEP_TITLE@ is not installed yet: run "Install @EEP_FILE_NAME@.bat" first.' -ForegroundColor Red
    exit 1
}
$screens = @('1920x1080', '2560x1440', '3440x1440', '3840x2160')
$saved = Join-Path $backup 'hudsize.txt'
$current = '100'
$was = @(Read-Lines $saved)
if ($was.Count -and $was[0].Trim() -in '100', '115', '130') { $current = $was[0].Trim() }

# ---- screen size
$key = Get-GameKey (Join-Path $GameDir 'Empire Earth.exe')
$regScreen = ''
if ($onWindows -and (Test-Path -LiteralPath $key)) {
    $p = Get-ItemProperty -LiteralPath $key -ErrorAction SilentlyContinue
    if ($p.'Game Window Width' -and $p.'Game Window Height') { $regScreen = "$($p.'Game Window Width')x$($p.'Game Window Height')" }
}
if (-not $Screen) {
    # an update keeps the size: the game's own setting, or what was saved here when Setup runs as another user
    $was = @(Read-Lines (Join-Path $backup 'screen.txt'))
    if ($was.Count -and $regScreen -in $screens) { $Screen = $regScreen }
    elseif ($was.Count -and $was[0].Trim() -in $screens) { $Screen = $was[0].Trim() }
    else {
        $Screen = '2560x1440'
        if ($onWindows) {
            try {
                $vc = Get-CimInstance Win32_VideoController -ErrorAction Stop | Where-Object { $_.CurrentHorizontalResolution } | Select-Object -First 1
                $mon = "$($vc.CurrentHorizontalResolution)x$($vc.CurrentVerticalResolution)"
                if ($mon -in $screens) { $Screen = $mon }
            } catch { }
        }
    }
}
if ($Screen -notin $screens) { Write-Host "Unknown screen size '$Screen' (use $($screens -join ', '))." -ForegroundColor Red; exit 1 }

# ---- HUD size
if (-not $Size) {
    $interactive = $true
    try { if ([Console]::IsInputRedirected) { $interactive = $false } } catch { }
    if ($interactive -and -not $Quiet) {
        Write-Host ''
        Write-Host 'HUD and text size' -ForegroundColor Cyan
        Write-Host '  1 = 100%  normal'
        Write-Host '  2 = 115%  large'
        Write-Host '  3 = 130%  extra large'
        $a = Read-Host "Type 1, 2 or 3 and press Enter (just Enter keeps $current%)"
        switch ($a.Trim()) { '1' { $Size = '100' } '2' { $Size = '115' } '3' { $Size = '130' } default { $Size = $current } }
    } else { $Size = $current }
}
if ($Size -notin @('100', '115', '130')) { Write-Host "Unknown size '$Size' (use 100, 115 or 130)." -ForegroundColor Red; exit 1 }

$src = Join-Path $GameDir "@EEP_DIR@\screen\$Screen\$Size"
if (-not (Test-Path -LiteralPath (Join-Path $src 'dbuicontrols.dat'))) {
    Write-Host "Missing $src - run the installer again." -ForegroundColor Red; exit 1
}
foreach ($f in Get-ChildItem -LiteralPath $src -Filter 'dbui*.dat') {
    $to = Get-SafePath $GameDir "Data\db\$($f.Name)"
    if (-not $to) { Write-Host 'Data\db is a link to another place.' -ForegroundColor Red; exit 1 }
    Copy-One $f.FullName $to
}
# NeoEE's own rules for the diplomacy window go back on the new menu file (the launcher does it, also on Linux/Wine)
$launcherExe = Join-Path $GameDir '@EEP_LAUNCHER_EXE@'
if ($onWindows -and (Test-Path -LiteralPath $launcherExe) -and ((Get-GameKey (Join-Path $GameDir 'Empire Earth.exe')) -like '*\Neo\*')) {
    try { Start-Process -FilePath $launcherExe -ArgumentList '--age-text' -WorkingDirectory $GameDir -Wait | Out-Null } catch { }
}
foreach ($f in @($saved, $Size), @((Join-Path $backup 'screen.txt'), $Screen)) {
    if (Test-Link $f[0]) { Write-Host "$($f[0]) is a link to another place." -ForegroundColor Red; exit 1 }
    [IO.File]::WriteAllText((Get-FullPath $f[0]), "$($f[1])`r`n")          # in place: the launcher may write it too
}
if ($onWindows) {
    if (-not (Test-Path -LiteralPath $key)) { New-Item -Path $key -Force | Out-Null }
    $w, $h = $Screen -split 'x'
    Set-ItemProperty -Path $key -Name 'Game Window Width' -Value ([int]$w) -Type DWord
    Set-ItemProperty -Path $key -Name 'Game Window Height' -Value ([int]$h) -Type DWord
}
Say "Screen size: $Screen, HUD and text size: $Size%" Green
exit 0
