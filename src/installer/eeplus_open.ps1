# @EEP_TITLE@ 3.13.2 - opens the launcher for Setup, with the rights of the player instead of Setup's.
# First it looks whether the programs in the game's folder are all there and this package's own: an antivirus can take one
# away at any time, and an older launcher must not be started in its place.
#   -GameDir <folder>    the game's folder
# Exit codes: 0 opened, 1 could not be opened, 8 a program is missing or changed (it prints which; nothing is opened)
param([Parameter(Mandatory)][string]$GameDir)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
. (Join-Path $here '@EEP_FILE_PREFIX@uninstall.ps1') -Library -GameDir $GameDir

$lost = @(Get-Lost $here $GameDir)
if ($lost.Count) { $lost | ForEach-Object { Write-Output $_ }; exit 8 }

# Setup is administrator, the launcher should not be: the desktop is asked to open it, as a double-click does, so it gets
# the player's own rights, settings and registry. Without a desktop it is not started.
try {
    $windows = [Activator]::CreateInstance([Type]::GetTypeFromCLSID([Guid]'9BA05972-F6A8-11CF-A442-00A0C90A8F39'))
    $handle = 0
    $desktop = $windows.FindWindowSW(0, '', 8, [ref]$handle, 1)
    $desktop.Document.Application.ShellExecute((Join-Path $GameDir '@EEP_LAUNCHER_EXE@'), '--here', $GameDir, 'open', 1)
} catch { Write-Output $_.Exception.Message; exit 1 }
exit 0
