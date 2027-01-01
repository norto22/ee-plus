# @EEP_TITLE@ 3.13.2 - runs the install scripts for every folder Setup installs into, one after the other.
# Until 3.13.1 Setup started a hidden PowerShell for each step in each folder. With several copies of the game Microsoft
# Defender took that for a trojan, so now there is one for all of them.
#   -Jobs <file>     what to do, a line each:  <name>|<script>|<parameter>=<value>|<switch>|...      (no path has a "|")
#   -Only <name>     only this one of them, once more: the codes of the others stay
# Next to that file it writes <file>.ini with the exit code of each one, as soon as it is known ([codes] <name>=<code>).
param([Parameter(Mandatory)][string]$Jobs, [string]$Only = '')
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$file = "$Jobs.ini"
$codes = [ordered]@{}
if ($Only -and [IO.File]::Exists($file)) {
    foreach ($l in [IO.File]::ReadAllLines($file)) { if ($l -match '^(\w+)=(\d+)$' -and $Matches[1] -ne $Only) { $codes[$Matches[1]] = $Matches[2] } }
}
foreach ($line in [IO.File]::ReadAllLines($Jobs)) {
    $name, $script, $rest = $line.Trim() -split '\|'
    if (-not $script -or ($Only -and $name -ne $Only)) { continue }
    $with = @{}
    foreach ($p in $rest) {
        $k, $v = $p -split '=', 2
        if ($k) { if ($null -eq $v) { $with[$k] = $true } else { $with[$k] = $v } }
    }
    Write-Host "$($with['GameDir'])"
    $global:LASTEXITCODE = 0
    try { & (Join-Path $here "@EEP_FILE_PREFIX@$script.ps1") @with; $code = $global:LASTEXITCODE }
    catch {
        Write-Host ($_ | Out-String)
        # 9 = an antivirus: Windows says so (error 225 or 226), or a program is gone from the package
        $code = 1
        for ($e = $_.Exception; $e; $e = $e.InnerException) { if (($e.HResult -band 0xFFFF) -in 225, 226) { $code = 9 } }
        . (Join-Path $here '@EEP_FILE_PREFIX@uninstall.ps1') -Library -GameDir $with['GameDir']
        $lost = @(Get-Lost $here (Join-Path $here 'files'))
        if ($lost.Count) { $code = 9; Say-Lost $lost }
    }
    $codes[$name] = $code
    [IO.File]::WriteAllLines($file, [string[]](@('[codes]') + @($codes.Keys | ForEach-Object { "$_=$($codes[$_])" })), [Text.Encoding]::ASCII)
}
exit 0
