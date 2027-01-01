"""The made-up games and the made-up Windows of make install-test and make setup-check: folders that look like each
edition, the stand-ins for what only Windows has, and Pc, which runs the scripts there and compares."""
import hashlib
import os
import shutil
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, 'src'))
from product import NAMES  # noqa: E402

SLEEP = shutil.which('gnusleep') or '/bin/sleep'          # Ubuntu's newer sleep does not run under another name
PKG = os.environ.get('EEP_TEST_PKG') or os.path.join(ROOT, 'build', 'package-test', NAMES['EEP_TOOLS_DIR'])
WORK = os.path.join(ROOT, 'build', 'scratch', 'install')
BACKUP, DIR, INI, REG = NAMES['EEP_BACKUP_DIR'], NAMES['EEP_DIR'], NAMES['EEP_INI'], NAMES['EEP_REG_KEY']
RULES = 'Data/db/dbtechtree.dat'
LAUNCHER, RENDERER = NAMES['EEP_LAUNCHER_EXE'], NAMES['EEP_RENDERER_NAME']
GAME_KEY = r'HKCU\Software\SSSI\Empire Earth'
NEO_KEY = r'HKCU\Software\Neo\Empire Earth'
# The Art of Conquest: what each edition's program names, and the key its settings are under. Steam's also names
# Empire Earth's key, which it only reads to find Empire Earth.
AOC_STEAM = r'HKCU\Software\Mad Doc Software\EE-AOC'
AOC_GOG = r'HKCU\Software\SSSI\Art of Conquest'
AOC_NEO = r'HKCU\Software\Neo\Art of Conquest'
AOC_NAMES = {AOC_STEAM: (AOC_STEAM, GAME_KEY), AOC_GOG: (AOC_GOG,), AOC_NEO: (AOC_NEO,)}
MACHINE = 'HKLM\\' + REG.replace('Software\\', 'Software\\WOW6432Node\\')

# the installer's list, written out once more: a wrong line there must not agree with itself
PATCHES = {0x538B38: ('00030000', 'a0050000'), 0x538B3D: ('00040000', '000a0000'), 0x65F2F9: ('00030000', 'a0050000'),
           0x65F304: ('00040000', '000a0000'), 0x65FAC9: ('00030000', 'a0050000'), 0x65FACE: ('00040000', '000a0000'),
           0x661358: ('00030000', 'a0050000'), 0x66135D: ('00040000', '000a0000'), 0x82C700: ('0000a4c1', '000028c2'),
           0x82C704: ('00000c42', '00006842'), 0x833AFC: ('0000d841', 'b0f83242'), 0x833B00: ('00000c42', '00006842'),
           0x833B04: ('0000003e', '967b9a3d')}
SECTIONS = (0x538000, 0x65F000, 0x660000, 0x661000, 0x82C000, 0x833000)

REGISTRY = r'''
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.IO;
using System.Management.Automation;
using System.Management.Automation.Provider;

// a registry in a text file: key, value name, kind, value on each line
[CmdletProvider("StandInRegistry", ProviderCapabilities.None)]
public class StandInRegistry : NavigationCmdletProvider, IDynamicPropertyCmdletProvider {
    static string TheFile { get { return System.Environment.GetEnvironmentVariable("STANDIN_REGISTRY"); } }
    static SortedDictionary<string, SortedDictionary<string, string>> Load() {
        var all = new SortedDictionary<string, SortedDictionary<string, string>>(StringComparer.OrdinalIgnoreCase);
        if (File.Exists(TheFile)) foreach (var line in File.ReadAllLines(TheFile)) {
            var p = line.Split(new[] { '\t' }, 3);
            if (!all.ContainsKey(p[0])) all[p[0]] = new SortedDictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            if (p.Length == 3) all[p[0]][p[1]] = p[2];
        }
        return all;
    }
    static void Store(SortedDictionary<string, SortedDictionary<string, string>> all) {
        var lines = new List<string>();
        foreach (var k in all) { lines.Add(k.Key); foreach (var v in k.Value) lines.Add(k.Key + "\t" + v.Key + "\t" + v.Value); }
        File.WriteAllLines(TheFile, lines);
    }
    static string Key(string path) { return path.Replace('/', '\\').Trim('\\'); }
    static bool Has(string path) {
        string k = Key(path);
        if (k.IndexOf('\\') < 0) return true;
        foreach (var x in Load().Keys) if (x.Equals(k, StringComparison.OrdinalIgnoreCase) || x.StartsWith(k + "\\", StringComparison.OrdinalIgnoreCase)) return true;
        return false;
    }
    protected override bool IsValidPath(string path) { return true; }
    protected override bool ItemExists(string path) { return Has(path); }
    protected override bool IsItemContainer(string path) { return true; }
    protected override bool HasChildItems(string path) {
        foreach (var x in Load().Keys) if (x.StartsWith(Key(path) + "\\", StringComparison.OrdinalIgnoreCase)) return true;
        return false;
    }
    protected override void GetItem(string path) { WriteItemObject(new PSObject(Key(path)), path, true); }
    protected override void GetChildItems(string path, bool recurse) { }
    protected override void NewItem(string path, string type, object value) {
        var all = Load(); string k = Key(path);
        if (!all.ContainsKey(k)) all[k] = new SortedDictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        Store(all); WriteItemObject(new PSObject(k), path, true);
    }
    protected override void RemoveItem(string path, bool recurse) {
        var all = Load(); string k = Key(path);
        foreach (var x in new List<string>(all.Keys)) if (x.Equals(k, StringComparison.OrdinalIgnoreCase) || x.StartsWith(k + "\\", StringComparison.OrdinalIgnoreCase)) all.Remove(x);
        Store(all);
    }
    public void GetProperty(string path, Collection<string> names) {
        var all = Load(); var o = new PSObject(); string k = Key(path);
        if (all.ContainsKey(k)) foreach (var v in all[k]) {
            if (names != null && names.Count > 0 && !names.Contains(v.Key)) continue;
            object x = v.Value.StartsWith("DWord ") ? (object)int.Parse(v.Value.Substring(6)) : v.Value.Substring(7);
            o.Properties.Add(new PSNoteProperty(v.Key, x));
        }
        WritePropertyObject(o, path);
    }
    static void Put(string path, string name, string type, object value) {
        var all = Load(); string k = Key(path);
        if (!all.ContainsKey(k)) throw new ArgumentException("no such key: " + k);
        if (value is PSObject) value = ((PSObject)value).BaseObject;
        bool number = "DWord".Equals(type, StringComparison.OrdinalIgnoreCase) || (string.IsNullOrEmpty(type) && value is int);
        all[k][name] = (number ? "DWord " : "String ") + value;
        Store(all);
    }
    public void SetProperty(string path, PSObject values) {
        var d = DynamicParameters as RuntimeDefinedParameterDictionary;
        string type = d != null && d.ContainsKey("Type") && d["Type"].IsSet ? (string)d["Type"].Value : null;
        foreach (var p in values.Properties) Put(path, p.Name, type, p.Value);
    }
    public object SetPropertyDynamicParameters(string path, PSObject values) {
        var d = new RuntimeDefinedParameterDictionary();
        d.Add("Type", new RuntimeDefinedParameter("Type", typeof(string), new Collection<Attribute> { new ParameterAttribute() }));
        return d;
    }
    public void NewProperty(string path, string name, string type, object value) { Put(path, name, type, value); }
    public void RemoveProperty(string path, string name) {
        var all = Load(); string k = Key(path); int n = 0;
        var pattern = new WildcardPattern(name, WildcardOptions.IgnoreCase);        // as Windows does
        if (all.ContainsKey(k)) foreach (var x in new List<string>(all[k].Keys)) if (pattern.IsMatch(x)) { all[k].Remove(x); n++; }
        if (n == 0) WriteError(new ErrorRecord(new ArgumentException("no such value: " + name), "NoValue", ErrorCategory.InvalidArgument, name));
        Store(all);
    }
    public void ClearProperty(string path, Collection<string> names) { throw new NotSupportedException(); }
    public void CopyProperty(string a, string b, string c, string d) { throw new NotSupportedException(); }
    public void MoveProperty(string a, string b, string c, string d) { throw new NotSupportedException(); }
    public void RenameProperty(string a, string b, string c) { throw new NotSupportedException(); }
    public object GetPropertyDynamicParameters(string a, Collection<string> b) { return null; }
    public object ClearPropertyDynamicParameters(string a, Collection<string> b) { return null; }
    public object NewPropertyDynamicParameters(string a, string b, string c, object d) { return null; }
    public object RemovePropertyDynamicParameters(string a, string b) { return null; }
    public object CopyPropertyDynamicParameters(string a, string b, string c, string d) { return null; }
    public object MovePropertyDynamicParameters(string a, string b, string c, string d) { return null; }
    public object RenamePropertyDynamicParameters(string a, string b, string c) { return null; }
}
public class StandInIdentity { public static StandInIdentity GetCurrent() { return new StandInIdentity(); } }
public enum StandInRole { Administrator }
public class StandInPrincipal {
    public StandInPrincipal(StandInIdentity i) { }
    public bool IsInRole(StandInRole r) { return System.Environment.GetEnvironmentVariable("STANDIN_ADMIN") == "1"; }
}
public static class StandInEnvironment {
    public static bool Is64BitProcess { get { return true; } }
    public static string GetFolderPath(string name) { return Path.Combine(System.Environment.GetEnvironmentVariable("STANDIN_FOLDERS"), name); }
}
'''

WINDOWS = r'''
# runs <script> <arguments> as if on Windows
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'registry.dll')
foreach ($d in 'HKLM', 'HKCU') { New-PSDrive -Name $d -PSProvider StandInRegistry -Root $d -Scope Global | Out-Null }
$types = [psobject].Assembly.GetType('System.Management.Automation.TypeAccelerators')
$types::Add('Security.Principal.WindowsIdentity', [StandInIdentity])
$types::Add('Security.Principal.WindowsPrincipal', [StandInPrincipal])
$types::Add('Security.Principal.WindowsBuiltInRole', [StandInRole])
$types::Add('Environment', [StandInEnvironment])
$env:OS = 'Windows_NT'
$global:standIn = $env:STANDIN_FOLDERS
function global:icacls.exe { [IO.File]::AppendAllText("$standIn/icacls.txt", ($args -join ' ') + "`n"); $global:LASTEXITCODE = 0 }
function global:New-Object {
    param([Parameter(Position = 0)][string]$TypeName, [Parameter(Position = 1)][object[]]$ArgumentList, [string]$ComObject)
    if (-not $ComObject) {
        $more = @{}
        if ($null -ne $ArgumentList) { $more.ArgumentList = $ArgumentList }
        Write-Output -NoEnumerate (Microsoft.PowerShell.Utility\New-Object -TypeName $TypeName @more)
        return
    }
    $shell = [pscustomobject]@{}
    $shell | Add-Member ScriptMethod CreateShortcut {
        param($path)
        $s = [pscustomobject]@{ FullName = $path; TargetPath = ''; WorkingDirectory = ''; IconLocation = ''; Description = '' }
        if (Test-Path -LiteralPath $path) { $s.TargetPath = [IO.File]::ReadAllText($path) }
        $s | Add-Member ScriptMethod Save { [IO.File]::WriteAllText($this.FullName, $this.TargetPath) }
        $s
    }
    $shell
}
# the launcher's --age-text, in short: the text files that say "Epoch" are kept in the backup folder, then changed
function global:Start-Process {
    param($FilePath, $ArgumentList, $WorkingDirectory, [switch]$Wait, [switch]$PassThru)
    $keep = "$WorkingDirectory/@BACKUP@"
    foreach ($f in @("$WorkingDirectory/Language.dll") + @([IO.Directory]::GetFiles("$WorkingDirectory/Data/WONLobby Resources", '*.cfg'))) {
        $t = [IO.File]::ReadAllText($f)
        if (-not $t.Contains('Epoch')) { continue }
        $to = if ($f -like '*.dll') { "$keep/Language.dll.original" } else { [void][IO.Directory]::CreateDirectory("$keep/lobby"); "$keep/lobby/" + (Split-Path $f -Leaf) }
        [IO.File]::Copy($f, $to, $true)
        [IO.File]::WriteAllText($f, $t.Replace('Epoch', 'Age'))
    }
    if ($PassThru) { [pscustomobject]@{ ExitCode = 0 } }
}
function global:Invoke-WebRequest {
    param([switch]$UseBasicParsing, $Uri, $OutFile)
    if (-not $env:STANDIN_ZIP) { throw 'no network' }
    [IO.File]::Copy($env:STANDIN_ZIP, $OutFile)
}
$script = $args[0]; $rest = @($args | Select-Object -Skip 1)
$named = @{}
for ($i = 0; $i -lt @($rest).Count; $i++) {
    $n = @($rest)[$i].Substring(1)
    if ($i + 1 -lt @($rest).Count -and @($rest)[$i + 1] -notlike '-*') { $i++; $named[$n] = @($rest)[$i] } else { $named[$n] = $true }
}
& $script @named
exit $LASTEXITCODE
'''


def stand_in(folder):
    """the stand-ins for Windows, ready to use in this folder; returns the script to run the others with"""
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, 'registry.cs'), 'w', encoding='utf-8') as f:
        f.write(REGISTRY)
    out = os.path.join(folder, 'windows.ps1')
    with open(out, 'w', encoding='utf-8') as f:
        f.write(WINDOWS.replace('@BACKUP@', BACKUP))
    subprocess.run(['pwsh', '-NoProfile', '-NonInteractive', '-Command', '$ErrorActionPreference = "Stop"; Add-Type -Path registry.cs -OutputAssembly registry.dll'], cwd=folder, check=True)
    return out


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f:
        f.write(data)


def read(path):
    with open(path, 'rb') as f:
        return f.read()


def make_exe(text=b'the first version', patched=False, big=False):
    """a program file with the places the installer changes, at the game's own addresses"""
    head = bytearray(0x400)
    head[:2] = b'MZ'
    struct.pack_into('<I', head, 0x3C, 0x80)
    struct.pack_into('<4sHHIIIHH', head, 0x80, b'PE\0\0', 0x14C, len(SECTIONS), 0, 0, 0, 0xE0, 0x102 | (0x20 if big else 0))
    body = bytearray(text.ljust(0x1000 * len(SECTIONS), b'\xcc'))
    for i, va in enumerate(SECTIONS):
        struct.pack_into('<8sIIII', head, 0x80 + 24 + 0xE0 + 40 * i, b'.s%d' % i, 0x1000, va - 0x400000, 0x1000, 0x400 + 0x1000 * i)
    for va, (old, new) in PATCHES.items():
        i = max(n for n, s in enumerate(SECTIONS) if s <= va)
        at = 0x1000 * i + va - SECTIONS[i]
        body[at:at + 4] = bytes.fromhex(new if patched else old)
    return bytes(head + body)


NEO = b'Software\\Neo\\Empire Earth\0'


def make_aoc(folder, key):
    """a made-up The Art of Conquest whose program names the keys of this edition"""
    names = b''.join(k.removeprefix('HKCU\\').encode() + b'\0' for k in AOC_NAMES[key])
    write(f'{folder}/EE-AOC.exe', b'MZ made up\0' + names)
    if key == AOC_NEO:
        write(f'{folder}/neoee.dll', b'the game: neoee.dll')


def make_game(folder, neo=False):
    """a made-up copy of the game, with files of the player's own where the package has some too"""
    write(f'{folder}/Empire Earth.exe', make_exe(NEO) if neo else make_exe())
    for f in ('DX7HRTnLDisplay.dll', 'Data/data.ssa', 'Users/default/config.cfg', *(['neoee.dll'] if neo else [])):
        write(f'{folder}/{f}', b'the game: ' + f.encode())
    write(f'{folder}/Language.dll', b'Epoch 1, Epoch 2')
    write(f'{folder}/WONLobby.cfg', b"the game's own lobby servers")
    write(f'{folder}/Data/WONLobby Resources/_LobbySkin.cfg', b"the game's own skin")
    write(f'{folder}/Data/WONLobby Resources/Room.cfg', b'Start in Epoch')
    write(f'{folder}/Data/db/dbuifonts.dat', b"another mod's fonts")
    write(f'{folder}/Data/Textures/uicontrols.sst', b"another mod's picture")


def state(folder):
    out = {}
    for d, ds, fs in os.walk(folder):
        out.update({os.path.relpath(os.path.join(d, x), folder): 'folder' for x in ds})
        for x in fs:
            p = os.path.join(d, x)
            out[os.path.relpath(p, folder)] = os.readlink(p) if os.path.islink(p) else hashlib.sha256(read(p)).hexdigest()
    return out


def difference(before, after):
    return ', '.join([f'{k} is {"new" if k not in before else "gone" if k not in after else "changed"}'
                      for k in sorted(before.keys() | after.keys()) if before.get(k) != after.get(k)][:8])


class Pc:
    """one made-up PC: game folders, a registry, desktops"""
    stand_in = None

    def __init__(self, name, admin=True):
        self.name, self.bad, self.pkg = name, [], PKG
        self.work = os.path.join(WORK, name.replace(' ', '-'))
        self.registry = os.path.join(self.work, 'windows', 'registry.txt')
        for d in ('Desktop', 'Programs', 'CommonDesktopDirectory', 'CommonPrograms'):
            os.makedirs(os.path.join(self.work, 'windows', d))
        self.env = {**os.environ, 'STANDIN_REGISTRY': self.registry, 'STANDIN_FOLDERS': os.path.join(self.work, 'windows'),
                    'LOCALAPPDATA': os.path.join(self.work, 'windows', 'AppData'),
                    'STANDIN_ADMIN': '1' if admin else '0'}
        for k in (GAME_KEY, NEO_KEY):
            self.set(k, 'Game Window Width', 'DWord 1024')
            self.set(k, 'Rasterizer Name', 'String Direct3D')
        self.set(r'HKCU\Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers', r'C:\other.exe', 'String ~ RUNASADMIN')

    def folder(self, name, neo=False):
        p = os.path.join(self.work, name)
        make_game(p, neo)
        return p

    def set(self, key, name, value):
        with open(self.registry, 'a', encoding='utf-8') as f:
            f.write(f'{key}\t{name}\t{value}\n')

    def values(self):
        with open(self.registry, encoding='utf-8') as f:
            return {tuple(x[:2]): x[2] for x in (line.rstrip('\n').split('\t', 2) for line in f) if len(x) == 3}

    def shortcuts(self):
        out = {}
        for d in ('Desktop', 'Programs', 'CommonDesktopDirectory', 'CommonPrograms'):
            for f in os.listdir(os.path.join(self.work, 'windows', d)):
                out[f'{d}/{f}'] = read(os.path.join(self.work, 'windows', d, f)).decode()
        return out

    def command(self, script, game, *args):
        return ['pwsh', '-NoProfile', '-NonInteractive', '-File', Pc.stand_in, os.path.join(self.pkg, f'{NAMES["EEP_FILE_PREFIX"]}{script}.ps1'), '-GameDir', game, *args]

    def run(self, script, game, *args, want=0, **env):
        p = subprocess.run(self.command(script, game, *args), env={**self.env, **env}, stdin=subprocess.DEVNULL,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, check=False, timeout=300)
        self.check(p.returncode == want, f'{script} {" ".join(args)}: exit code {p.returncode}, wanted {want}:\n{p.stdout[-1500:]}')
        return p.stdout

    def install(self, game, *args, **kw):
        return self.run('install', game, *(['-SkipDgVoodoo'] if '-WithDgVoodoo' not in args else []), '-HudSize', '115', '-Screen', '1920x1080',
                        *(a for a in args if a != '-WithDgVoodoo'), **kw)

    def uninstall(self, game, **kw):
        return self.run('uninstall', game, **kw)

    def check(self, good, what):
        if not good:
            self.bad.append(f'{self.name}: {what}')

    def same(self, game, before, what):
        self.check(state(game) == before, f'{what}: {difference(before, state(game))}')

    def clean(self, before):
        """nothing of EE+ left outside the game folder"""
        now = self.values()
        self.check(now == before, f'registry: {[(k, before.get(k), now.get(k)) for k in sorted(before.keys() | now.keys()) if before.get(k) != now.get(k)][:6]}')
        self.check(not self.shortcuts(), f'shortcuts left: {self.shortcuts()}')


def written_in_use(game):
    """what the renderer and the launcher write next to the game, whole and half-written: an uninstall removes it too"""
    for f in (NAMES['EEP_LOG'], f'{INI}.new', f'{NAMES["EEP_FILE_PREFIX"]}cursor.txt', f'{DIR}/open_ports.txt', f'{DIR}/open_ports.txt.new'):
        write(f'{game}/{f}', b'written while playing')
