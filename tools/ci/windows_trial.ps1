# windows_trial.ps1 <Setup.exe> - does Microsoft Defender leave this very Setup alone, and does it work on a real Windows?
# Only for a PC that is thrown away afterwards (GitHub's): it adds a user, changes Defender's settings and installs into
# made-up games: every edition and the one game, and Setup starts from a temporary folder, as the launcher starts an update.
# That is where Defender took 3.13.1 for a trojan in about half of the tries, and never with one or two games. Wine has
# neither Defender nor real permissions, so "make check" cannot do this.
# Defender judges an unknown file by its checksum, and its answer can come minutes after the first start: one scan says
# little. So Setup is scanned, run three times with a wait after each, and scanned again. Where nothing is scanned, or
# Defender does not even find the harmless test file made for that, the trial has failed.
# For the release (.github/workflows/release.yml) it hands on the checksum of the Setup it found clean.
param([Parameter(Mandatory)][string]$Setup)
$ErrorActionPreference = 'Continue'
$bad = 0
function Check([bool]$good, [string]$what) { if ($good) { "ok    $what" } else { "FAIL  $what"; $script:bad++ } }
# not through the shell: Windows would ask whether to open a file from the internet, and nobody is there to answer
function Run([string]$exe, [string]$arguments, [int]$seconds = 600) {
    $i = New-Object Diagnostics.ProcessStartInfo $exe, $arguments
    $i.UseShellExecute = $false
    $p = [Diagnostics.Process]::Start($i)
    if (-not $p.WaitForExit($seconds * 1000)) { $p.Kill(); return 'did not end' }
    return $p.ExitCode
}
function Get-Detections {
    # Defender's own list; 1117 is what it did about one
    Get-WinEvent -FilterHashtable @{ LogName = 'Microsoft-Windows-Windows Defender/Operational'; Id = 1006, 1015, 1116, 1117 } -ErrorAction SilentlyContinue |
        Where-Object { $_.Message -match 'EE.Plus|EEPlus|eeplus' } | ForEach-Object { $_.Message }
}

# ---------------------------------------------------------------- Defender as on a player's PC: everything on, nothing left out
for ($i = 0; $i -lt 24 -and -not (Get-MpPreference -ErrorAction SilentlyContinue); $i++) { Start-Service WinDefend -ErrorAction SilentlyContinue; Start-Sleep 5 }   # a new PC can still be starting it
foreach ($x in @((Get-MpPreference).ExclusionPath)) { if ($x) { Remove-MpPreference -ExclusionPath $x } }
Set-MpPreference -SubmitSamplesConsent NeverSend
Set-MpPreference -MAPSReporting Advanced
Set-MpPreference -CloudBlockLevel High
foreach ($off in 'DisableRealtimeMonitoring', 'DisableBehaviorMonitoring', 'DisableIOAVProtection', 'DisableScriptScanning', 'DisableBlockAtFirstSeen') {
    $one = @{ $off = $false }
    Set-MpPreference @one
}
for ($i = 0; $i -lt 20 -and -not (Get-MpComputerStatus).RealTimeProtectionEnabled; $i++) { Start-Sleep 1 }
$st = Get-MpComputerStatus
"Defender $($st.AMProductVersion), definitions $($st.AntivirusSignatureVersion) of $($st.AntivirusSignatureLastUpdated), behaviour $($st.BehaviorMonitorEnabled), downloads $($st.IoavProtectionEnabled)"

$mp = Get-ChildItem "$env:ProgramData\Microsoft\Windows Defender\Platform\*\MpCmdRun.exe" -ErrorAction SilentlyContinue | Sort-Object FullName | Select-Object -Last 1 -ExpandProperty FullName
if (-not $mp) { $mp = "$env:ProgramFiles\Windows Defender\MpCmdRun.exe" }
# 0 = nothing found, 2 = found something or could not scan
function Scan([string]$file) {
    $said = & $mp -Scan -ScanType 3 -File $file -DisableRemediation 2>&1 | Out-String
    $code = $LASTEXITCODE
    $name = [regex]::Match($said, '(?m)^Threat\s*:\s*(.+?)\s*$').Groups[1].Value
    return [pscustomobject]@{ Clean = ($code -eq 0 -and $said -match 'found no threats'); Said = "$code $name".Trim() }
}
& $mp -SignatureUpdate | Select-Object -Last 1
$made = (Get-MpComputerStatus).AntivirusSignatureLastUpdated            # there are new ones several times a day
Check ($made -and $made -gt (Get-Date).AddHours(-36)) "the definitions are of these days: $((Get-MpComputerStatus).AntivirusSignatureVersion) of $made"
$from = $Setup
$Setup = Join-Path $env:TEMP 'EE Plus Update 1-2\EE Plus Setup.exe'
[void](New-Item -ItemType Directory -Force (Split-Path $Setup))
Copy-Item -LiteralPath $from $Setup
$first = (Get-FileHash -LiteralPath $Setup -Algorithm SHA256).Hash.ToLower()
"Setup $first"
$control = Join-Path $env:RUNNER_TEMP 'control.txt'
Set-MpPreference -DisableRealtimeMonitoring $true                       # or the test file is gone before it is scanned
Start-Sleep 3
[IO.File]::WriteAllText($control, 'X5O!P%@AP[4\PZX54(P^)7CC)7}$' + 'EICAR-STANDARD-ANTIVIRUS-TEST-FILE!$H+H*')
$said = Scan $control
Check ($said.Said -match 'EICAR') "Defender finds the test file: $($said.Said)"
Remove-Item -LiteralPath $control -ErrorAction SilentlyContinue
for ($i = 0; $i -lt 24; $i++) {                                         # it can take a minute to come back
    Set-MpPreference -DisableRealtimeMonitoring $false
    Start-Sleep 5
    if ((Get-MpComputerStatus).RealTimeProtectionEnabled) { break }
}
$said = Scan $Setup
Check $said.Clean "Setup, before it ran: $($said.Said)"

# ---------------------------------------------------------------- install
$steam = 'C:\Steam Library\steamapps\common\Empire Earth Gold Edition\Empire Earth'
$neo = "${env:ProgramFiles(x86)}\Neo Empire Earth\Empire Earth"
python -c "import sys; sys.path[:0] = ['tools/ci', 'src']; import install_pc; install_pc.make_game(sys.argv[1]); install_pc.make_game(sys.argv[2], True)" $steam $neo
$aoc = "$(Split-Path $steam)\Empire Earth - The Art of Conquest"
$gog = "${env:ProgramFiles(x86)}\GOG.com\Empire Earth"
$one = 'C:\Games\One'
python -c "import sys; sys.path[:0] = ['tools/ci', 'src']; import install_pc as i; i.make_game(sys.argv[1]); i.make_aoc(sys.argv[2], i.AOC_STEAM); i.write(sys.argv[2] + '/Data/data.ssa', b'the add-on'); [i.write(sys.argv[3] + '/Data/Campaigns/' + c + '.ssa', c.encode()) for c in ('EETheGreeks', 'EETheBritish', 'EETheGermans', 'EETheFuture')]" $gog $aoc $steam
[void](New-Item -ItemType Directory -Force (Split-Path $one))
$app = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Steam App 254760'
New-Item -Force $app | Out-Null
Set-ItemProperty $app InstallLocation (Split-Path $steam)
Set-Content -LiteralPath $Setup -Stream Zone.Identifier -Value "[ZoneTransfer]`r`nZoneId=3`r`nHostUrl=https://github.com/"
$launcher = 'EE Plus Launcher.exe'
$log = "$env:TEMP\EE Plus Setup.log"
Check (Get-MpComputerStatus).RealTimeProtectionEnabled 'Defender watches while Setup runs'
foreach ($turn in 'the first install', 'an install over one without its launcher', 'the third install') {
    if ($turn -match 'without') {
        Remove-Item -LiteralPath "$steam\$launcher", "$env:ProgramData\Microsoft\Windows\Start Menu\Programs\EE Plus.lnk"
    }
    $code = Run $Setup "/S /ONEGAME=$one"
    Check ($code -eq 0) "${turn}: exit code $code, $(Get-Content -LiteralPath $log -ErrorAction SilentlyContinue)"
    foreach ($f in "$steam\$launcher", "$neo\$launcher", "$gog\$launcher", "$aoc\$launcher", "$one\$launcher", "$steam\EEPlusDisplay.dll", "$steam\EEPlus-backup\installed.txt", "$env:ProgramData\Microsoft\Windows\Start Menu\Programs\EE Plus.lnk") {
        Check (Test-Path -LiteralPath $f) "${turn}: $f is there"
    }
    Start-Sleep 20
}
$said = Scan $Setup
Check $said.Clean "Setup, after it ran: $($said.Said)"
Check ((Get-FileHash -LiteralPath $Setup -Algorithm SHA256 -ErrorAction SilentlyContinue).Hash -eq $first) 'it was the same Setup all the time'

# ---------------------------------------------------------------- the launcher
# GitHub's desktop has the very rights Setup has, so the two could not be told apart. This one starts without the privileges
# of an administrator (Windows' desktop does not take requests here with fewer rights than that): what it opens has none either
Add-Type @'
using System; using System.ComponentModel; using System.Runtime.InteropServices;
public static class Rights {
    [StructLayout(LayoutKind.Sequential)] struct Info { public int size; public IntPtr a, b, c; public int x, y, w, h, i, j, k, l; public short m, n; public IntPtr d, e, f, g; }
    [StructLayout(LayoutKind.Sequential)] struct Started { public IntPtr process, thread; public int id, tid; }
    [DllImport("kernel32.dll", SetLastError = true)] static extern IntPtr OpenProcess(uint a, bool i, int id);
    [DllImport("advapi32.dll", SetLastError = true)] static extern bool OpenProcessToken(IntPtr p, uint a, out IntPtr t);
    [DllImport("advapi32.dll", SetLastError = true)] static extern bool GetTokenInformation(IntPtr t, int c, IntPtr b, int n, out int got);
    [DllImport("advapi32.dll", SetLastError = true)] static extern bool CreateRestrictedToken(IntPtr t, uint f, int a, IntPtr b, int c, IntPtr d, int e, IntPtr g, out IntPtr n);
    [DllImport("advapi32.dll", SetLastError = true, CharSet = CharSet.Unicode)] static extern bool CreateProcessWithTokenW(IntPtr t, int f, string app, string cmd, int cf, IntPtr env, string dir, ref Info s, out Started p);
    static IntPtr Token(int id, uint access) {
        IntPtr t;
        if (!OpenProcessToken(OpenProcess(0x1000, false, id), access, out t)) throw new Win32Exception();
        return t;
    }
    /* how many privileges a program has; -1 not known */
    public static int Of(int id) {
        try {
            IntPtr b = Marshal.AllocHGlobal(4096); int n;
            return GetTokenInformation(Token(id, 8), 3, b, 4096, out n) ? Marshal.ReadInt32(b) : -1;
        } catch (Win32Exception) { return -1; }
    }
    public static void StartWithout(string exe) {
        IntPtr n; Info s = new Info(); Started p;
        s.size = Marshal.SizeOf(s);
        if (!CreateRestrictedToken(Token(System.Diagnostics.Process.GetCurrentProcess().Id, 0xF01FF), 1, 0, IntPtr.Zero, 0, IntPtr.Zero, 0, IntPtr.Zero, out n) ||
            !CreateProcessWithTokenW(n, 1, exe, null, 0, IntPtr.Zero, null, ref s, out p)) throw new Win32Exception();
    }
}
'@
function Get-Owner($process) { (Invoke-CimMethod -InputObject $process -MethodName GetOwner).User }
Set-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon' AutoRestartShell 0
Get-Process explorer -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep 3
[Rights]::StartWithout("$env:windir\explorer.exe")
Start-Sleep 15
$desktop = Get-CimInstance Win32_Process -Filter "Name='explorer.exe'" | Select-Object -First 1
$few = if ($desktop) { [Rights]::Of($desktop.ProcessId) } else { -1 }
$many = [Rights]::Of($PID)
Check ($few -ge 0 -and $few -lt $many) "the desktop has fewer privileges ($few) than this, which starts Setup ($many)"
function Get-Launchers { Get-CimInstance Win32_Process -Filter "Name='$launcher'" }
$x = Join-Path $env:TEMP 'unpacked'
& 7z x -y "-o$x" $Setup -r | Out-Null
$pkg = Split-Path (Get-ChildItem $x -Recurse -Filter eeplus_open.ps1 | Select-Object -First 1).FullName
$ask = "-NoProfile -NonInteractive -ExecutionPolicy Bypass -File `"$pkg\eeplus_open.ps1`""
Check ((Run powershell.exe "$ask -GameDir `"$steam`"") -eq 0) 'Setup opens the launcher'
Start-Sleep 6
$on = @(Get-Launchers)
Check ($on.Count -eq 1) "one launcher runs: $($on.CommandLine -join ' and ')"
if ($on.Count) {
    $parent = (Get-Process -Id $on[0].ParentProcessId -ErrorAction SilentlyContinue).ProcessName
    Check ($parent -eq 'explorer') "the desktop opened it: its parent is $parent"
    $who = Get-Owner $on[0]
    $its = [Rights]::Of($on[0].ProcessId)
    Check ($who -and $who -eq (Get-Owner $desktop) -and $its -eq $few) "it has the desktop's user and rights and not Setup's: $who, $its privileges"
}
Copy-Item -LiteralPath "$env:windir\System32\where.exe" "$steam\older.exe"
Get-Process 'EE Plus Launcher' -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep 1
Move-Item -LiteralPath "$steam\$launcher" "$steam\new.exe"; Move-Item -LiteralPath "$steam\older.exe" "$steam\$launcher"
Check ((Run powershell.exe "$ask -GameDir `"$steam`"") -eq 8) 'another program in the place of the launcher is not started'
Check (-not @(Get-Launchers).Count) '... and does not run'
Move-Item -Force -LiteralPath "$steam\new.exe" "$steam\$launcher"
Get-Process 'EE Plus Launcher' -ErrorAction SilentlyContinue | Stop-Process -Force

# ---------------------------------------------------------------- a player who is no administrator, the game in Program Files
$pw = 'Tr1al-' + [Guid]::NewGuid().ToString('N').Substring(0, 8)         # at most 14 letters, or net.exe asks
& net.exe user player $pw /add | Out-Null
$player = New-Object Management.Automation.PSCredential "$env:COMPUTERNAME\player", (ConvertTo-SecureString $pw -AsPlainText -Force)
$share = 'C:\trial'; [void](New-Item -ItemType Directory -Force $share); & icacls.exe $share /grant '*S-1-5-32-545:(OI)(CI)(M)' /Q | Out-Null
# what the player can do there: each line is a name and "yes" or "no"
Set-Content "$share\try.ps1" @"
`$g = '$neo'
function May([string]`$what, [scriptblock]`$do) { try { & `$do; "`$what=yes" } catch { "`$what=no" } }
function Write-To([string]`$p) { `$f = [IO.File]::Open(`$p, 'Open', 'Write'); `$f.Close() }
@(
    May 'settings' { Write-To "`$g\eeplus_renderer.ini" }
    May 'data' { [IO.File]::WriteAllText("`$g\Data\db\player.txt", 'x') }
    May 'hotkeys' { [IO.File]::WriteAllText("`$g\EEPlus\hotkeys\player.txt", 'x') }
    May 'add to backup' { [IO.File]::WriteAllText("`$g\EEPlus-backup\player-`$(Get-Random).txt", 'x') }
    May 'hud size' { Write-To "`$g\EEPlus-backup\hudsize.txt" }
    May 'game' { Write-To "`$g\Empire Earth.exe" }
    May 'launcher' { Write-To "`$g\$launcher" }
    May 'renderer' { Write-To "`$g\EEPlusDisplay.dll" }
    May 'saved original' { Write-To "`$g\EEPlus-backup\Empire Earth.exe" }
    May 'list' { Write-To "`$g\EEPlus-backup\manifest.txt" }
    May 'delete list' { [IO.File]::Delete("`$g\EEPlus-backup\manifest.txt") }
    "admin=`$(([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole('Administrators'))"
) | Set-Content '$share\said.txt'
"@
function Get-May {
    Remove-Item "$share\said.txt" -ErrorAction SilentlyContinue
    Start-Process powershell.exe -Credential $player -WorkingDirectory $share -Wait -WindowStyle Hidden -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File $share\try.ps1"
    $o = @{}
    foreach ($l in Get-Content "$share\said.txt") { $k, $v = $l -split '=', 2; $o[$k] = $v }
    return $o
}
$yes = 'settings', 'data', 'hotkeys', 'add to backup', 'hud size'
$no = 'game', 'launcher', 'renderer', 'saved original', 'list', 'delete list'
# as a game installed before 3.5: nobody but an administrator may write there
foreach ($p in $neo, "$neo\EEPlus-backup") { & icacls.exe $p /reset /T /C /Q | Out-Null }
$was = Get-May
Check ($was['admin'] -eq 'False') 'the player is no administrator'
Check (-not @(($yes + $no) | Where-Object { $was[$_] -ne 'no' }).Count) "before: the player may change nothing there ($(($was.Keys | Sort-Object | ForEach-Object { "$_ $($was[$_])" }) -join ', '))"
$code = Run "$neo\$launcher" '--grant-admin' 60
Check ($code -eq 0) "the launcher gives the rights: exit code $code"
$now = Get-May
Check (-not @($yes | Where-Object { $now[$_] -ne 'yes' }).Count) "after: settings can be saved ($(($yes | ForEach-Object { "$_ $($now[$_])" }) -join ', '))"
Check (-not @($no | Where-Object { $now[$_] -ne 'no' }).Count) "after: programs, saved originals and lists stay protected ($(($no | ForEach-Object { "$_ $($now[$_])" }) -join ', '))"

# ---------------------------------------------------------------- what Defender says to all that
Start-Sleep 20
$took = @(Get-Detections)
$names = @(Get-MpThreat | Where-Object { $_.ThreatName -notmatch 'EICAR' } | ForEach-Object { $_.ThreatName })
Check (-not $took.Count -and -not $names.Count) "Defender found $($took.Count) threats in EE+: $($names -join ', ')"
$took
# the launcher has tidied away the one in the temporary folder by now, as after an update
foreach ($f in $from, $pkg, "$steam\$launcher", "$neo\$launcher", "$gog\$launcher", "$aoc\$launcher", "$one\$launcher", "$steam\EEPlusDisplay.dll", "$steam\EE-Plus\Uninstall EE Plus.exe") {
    if (-not $f) { Check $false 'Setup could not be unpacked'; continue }
    if (Test-Path -LiteralPath $f) { $said = Scan $f; Check $said.Clean "afterwards, $f`: $($said.Said)" } else { Check $false "$f is gone" }
}
Check ((Get-FileHash -LiteralPath $from -Algorithm SHA256 -ErrorAction SilentlyContinue).Hash -eq $first) 'and it is the one that was downloaded'
if ($bad) { "windows-trial: FAILED ($bad)"; exit 1 }
if ($env:GITHUB_OUTPUT) { "clean=$first" | Out-File -Append -Encoding ascii $env:GITHUB_OUTPUT }
'windows-trial: ok'
exit 0
