# Choose which renderer Empire Earth uses.
#   (no switch)  -> "Direct3D"               plain renderer, the safest if a map start crashes
#   -Hardware    -> "Direct3D Hardware TnL"  the original fast renderer
#   -EEPlus      -> "@EEP_RENDERER_NAME@"     the @EEP_NAME@ renderer (default after install)
#   -Classic     -> "@EEP_RENDERER_NAME@" on the old DirectDraw path (dgVoodoo2) instead of Direct3D 11
param([switch]$Hardware, [switch]$EEPlus, [switch]$Classic)
function Say($msg, $color = 'Gray') { Write-Host $msg -ForegroundColor $color }
$game = Split-Path $PSScriptRoot -Parent
foreach ($f in 'DDraw.dll', 'D3DImm.dll') {
    if (Test-Path (Join-Path $game $f)) { Say "$f found (dgVoodoo2)" Green } else { Say "$f MISSING - run Install @EEP_FILE_NAME@.bat again or copy it from dgVoodoo2 (MS\x86)" Red }
}
# 3.5: NeoEE is its own copy of the game; its Empire Earth.exe keeps its settings under Software\Neo\Empire Earth
function Get-GameKey([string]$exePath) {
    try {
        $t = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($exePath))
        if ($t.Contains("Software\Neo\Empire Earth`0")) { return 'HKCU:\Software\Neo\Empire Earth' }
    } catch { }
    return 'HKCU:\Software\SSSI\Empire Earth'
}
$key = Get-GameKey (Join-Path $game 'Empire Earth.exe')
if (-not (Test-Path $key)) { New-Item -Path $key -Force | Out-Null }
$name = 'Direct3D'
if ($Hardware) { $name = 'Direct3D Hardware TnL' }
if ($EEPlus -or $Classic) {
    $name = '@EEP_RENDERER_NAME@'
    $ini = Join-Path $game '@EEP_INI@'
    if (Test-Path $ini) {
        $mode = 'd3d11'
        if ($Classic) { $mode = 'classic' }
        $t = (Get-Content $ini) -replace '^Backend=.*$', "Backend=$mode"
        Set-Content -Path $ini -Value $t
        Say "@EEP_RENDERER_NAME@ backend: $mode" Cyan
    }
}
Set-ItemProperty -Path $key -Name 'Rasterizer Name' -Value $name -Type String
Say "Renderer set to: $name" Cyan
# v2.7.2: the Civilization Builder's bonus lists are dark for the @EEP_RENDERER_NAME@, which draws the
# game's black list text light; every other renderer gets the light lists so that text stays readable
$dark = $EEPlus -and -not $Classic
$light = Join-Path $PSScriptRoot 'classic\Data\Textures'
$src = if ($dark) { Join-Path $PSScriptRoot 'files\Data\Textures' } else { $light }
$dst = Join-Path $game 'Data\Textures'
if ((Test-Path $light) -and (Test-Path $dst)) {
    foreach ($f in Get-ChildItem -Path $light -Filter '@EEP_TEX_PREFIX@civbuilder_back_*.sst') {
        $from = Join-Path $src $f.Name
        if (Test-Path $from) { Copy-Item $from (Join-Path $dst $f.Name) -Force }
    }
    if ($dark) { Say 'Civilization Builder lists: dark (@EEP_RENDERER_NAME@)' Cyan } else { Say 'Civilization Builder lists: light' Cyan }
}
