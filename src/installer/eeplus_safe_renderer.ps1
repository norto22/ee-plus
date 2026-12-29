# Choose which renderer Empire Earth uses.
#   (no switch)  -> "Direct3D"               plain renderer, the safest if a map start crashes
#   -Hardware    -> "Direct3D Hardware TnL"  the original fast renderer
#   -EEPlus      -> "@EEP_RENDERER_NAME@"     the @EEP_NAME@ renderer (default after install)
#   -Classic     -> "@EEP_RENDERER_NAME@" on the old DirectDraw path (dgVoodoo2) instead of Direct3D 11
param([switch]$Hardware, [switch]$EEPlus, [switch]$Classic)
$game = Split-Path $PSScriptRoot -Parent
. (Join-Path $PSScriptRoot '@EEP_FILE_PREFIX@uninstall.ps1') -Library -GameDir $game        # the functions they share
$ErrorActionPreference = 'Continue'
foreach ($f in 'DDraw.dll', 'D3DImm.dll') {
    if (Test-Path -LiteralPath (Join-Path $game $f)) { Say "$f found (dgVoodoo2)" Green } else { Say "$f MISSING - run Install @EEP_FILE_NAME@.bat again or copy it from dgVoodoo2 (MS\x86)" Red }
}
$key = Get-GameKey (Join-Path $game 'Empire Earth.exe')
if (-not (Test-Path -LiteralPath $key)) { New-Item -Path $key -Force | Out-Null }
$name = 'Direct3D'
if ($Hardware) { $name = 'Direct3D Hardware TnL' }
if ($EEPlus -or $Classic) {
    $name = '@EEP_RENDERER_NAME@'
    $ini = Join-Path $game '@EEP_INI@'
    if (Test-Path -LiteralPath $ini) {
        $mode = 'd3d11'
        if ($Classic) { $mode = 'classic' }
        $t = (Get-Content -LiteralPath $ini) -replace '^Backend=.*$', "Backend=$mode"
        Set-Content -LiteralPath $ini -Value $t
        Say "@EEP_RENDERER_NAME@ backend: $mode" Cyan
    }
}
Set-ItemProperty -Path $key -Name 'Rasterizer Name' -Value $name -Type String
Say "Renderer set to: $name" Cyan
