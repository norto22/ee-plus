"""make install-test: the install scripts on made-up game folders: install, break off, repeat, uninstall.

The scripts of the made-up package (make package-test) run unchanged in PowerShell 7. What only Windows has - the
registry, shortcuts, icacls, the question "am I an administrator?", the launcher's --age-text and the download - is
answered by the stand-ins in WINDOWS below; setup_check.py uses the same ones under the real Setup in Wine.
EEP_TEST_PKG names another package folder (to see these tests fail on scripts without the fixes)."""
import concurrent.futures
import hashlib
import os
import shutil
import signal
import struct
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, 'src'))
from product import NAMES  # noqa: E402

SLEEP = shutil.which('gnusleep') or '/bin/sleep'          # Ubuntu's newer sleep does not run under another name
PKG = os.environ.get('EEP_TEST_PKG') or os.path.join(ROOT, 'build', 'package-test', NAMES['EEP_TOOLS_DIR'])
WORK = os.path.join(ROOT, 'build', 'scratch', 'install')
BACKUP, DIR, INI, REG = NAMES['EEP_BACKUP_DIR'], NAMES['EEP_DIR'], NAMES['EEP_INI'], NAMES['EEP_REG_KEY']
LAUNCHER, RENDERER = NAMES['EEP_LAUNCHER_EXE'], NAMES['EEP_RENDERER_NAME']
GAME_KEY = r'HKCU\Software\SSSI\Empire Earth'
NEO_KEY = r'HKCU\Software\Neo\Empire Earth'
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
$script, $rest = $args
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


def round_trip(pc):
    """A7: every byte as before, nothing of EE+ left; also in a folder with brackets and an apostrophe"""
    for name, neo in (("Games [old]/Mia's/Empire Earth", False), ('NeoEE/Empire Earth', True)):
        game = pc.folder(name, neo)
        before, values = state(game), pc.values()
        pc.install(game)
        exe = read(f'{game}/Empire Earth.exe')
        pc.check(exe == (make_exe(NEO, big=True) if neo else make_exe(patched=True, big=True)), f'{name}: the exe is not patched as it should be')
        pc.check(read(f'{game}/Data/db/dbuifonts.dat') == read(f'{game}/{DIR}/screen/1920x1080/115/dbuifonts.dat'), f'{name}: not the menus of 1920x1080, 115%')
        pc.check(neo == (read(f'{game}/WONLobby.cfg') == b"the game's own lobby servers"), f'{name}: the wrong WONLobby.cfg')
        pc.check(pc.values().get((NEO_KEY if neo else GAME_KEY, 'Rasterizer Name')) == f'String {RENDERER}', f'{name}: the renderer is not chosen')
        pc.check(any(v == f'{game}/{LAUNCHER}' for v in pc.shortcuts().values()), f'{name}: no shortcut')
        pc.install(game)                                    # an update over it
        written_in_use(game)
        pc.uninstall(game)
        pc.same(game, before, name)
        pc.clean(values)


def all_users(pc):
    """#59: Setup's shortcuts are for all users, and one user's old one goes"""
    game = pc.folder('Empire Earth')
    write(os.path.join(pc.work, 'windows', 'Desktop', NAMES['EEP_SHORTCUT'] + '.lnk'), f'{game}/{LAUNCHER}'.encode())
    pc.install(game)
    lnk = NAMES['EEP_SHORTCUT'] + '.lnk'
    pc.check(sorted(pc.shortcuts()) == [f'CommonDesktopDirectory/{lnk}', f'CommonPrograms/{lnk}'], f'shortcuts: {sorted(pc.shortcuts())}')


def broken_copy(pc):
    """A8: copying fails half-way; the second run and an uninstall give the player's files back"""
    game = pc.folder('Empire Earth')
    before, values = state(game), pc.values()
    os.makedirs(f'{game}/{DIR}/repair/{NAMES["EEP_DLL"]}/in the way')            # a file cannot be copied over a folder
    pc.install(game, want=1)
    pc.check(state(game) != before, 'the first run did not get anywhere: this test tests nothing')
    shutil.rmtree(f'{game}/{DIR}/repair')
    pc.install(game)
    pc.uninstall(game)
    pc.same(game, before, 'after a failed and a second install')
    pc.clean(values)


def count(folder):
    return sum(len(fs) for _, _, fs in os.walk(folder))


def killed(pc, again=False):
    """A8: the power goes at different moments: an uninstall at once gives everything back"""
    for files in (1, 5, 25, 45, 80):
        game = pc.folder(f'{files}/Empire Earth')
        before, had = state(game), count(game)
        p = subprocess.Popen(pc.command('install', game, '-SkipDgVoodoo', '-HudSize', '115', '-Screen', '1920x1080'), env=pc.env,
                             stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        while p.poll() is None and count(game) < had + files:
            time.sleep(0.001)
        pc.check(p.poll() is None, f'killed at {files}: the install was done already')
        p.send_signal(signal.SIGKILL)
        p.wait()
        if again:
            pc.install(game)
        pc.uninstall(game)
        pc.same(game, before, f'killed at {files} files, {"installed again and " if again else ""}uninstalled')


def killed_and_repeated(pc):
    """A8: the same, with a second install in between"""
    killed(pc, again=True)


def killed_uninstall(pc):
    """A9: the power goes while uninstalling: the second uninstall never takes the player's files for EE+'s"""
    for name, gone in (('early', LAUNCHER), ('the mod folder', DIR), ('the saved files', f'{BACKUP}/files'), ('the list', f'{BACKUP}/manifest.txt')):
        game = pc.folder(f'{name}/Empire Earth')
        before = state(game)
        pc.install(game)
        p = subprocess.Popen(pc.command('uninstall', game), env=pc.env, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        while p.poll() is None and os.path.exists(f'{game}/{gone}'):
            time.sleep(0.0005)
        p.send_signal(signal.SIGKILL)
        p.wait()
        if os.path.exists(f'{game}/{BACKUP}'):
            pc.uninstall(game)
        pc.same(game, before, f'killed when {name} was gone')


def broken_uninstall(pc):
    """A9: an uninstall that cannot go on leaves what the next one needs"""
    game = pc.folder('Empire Earth')
    before, values = state(game), pc.values()
    pc.install(game)
    write(f'{game}/WONLobby.cfg.keep', b'')
    os.remove(f'{game}/WONLobby.cfg')
    os.makedirs(f'{game}/WONLobby.cfg/in the way')
    pc.uninstall(game, want=1)
    pc.check(os.path.exists(f'{game}/{BACKUP}/manifest.txt') and os.path.exists(f'{game}/{BACKUP}/files/WONLobby.cfg'), 'the list or the saved file is gone')
    shutil.rmtree(f'{game}/WONLobby.cfg')
    os.remove(f'{game}/WONLobby.cfg.keep')
    pc.uninstall(game)
    pc.same(game, before, 'after the second uninstall')
    pc.clean(values)


def running(pc):
    """#54, #55: with the game or the launcher open nothing is changed"""
    game = pc.folder('Empire Earth')
    for script in (pc.install, pc.uninstall):
        shutil.copy(SLEEP, f'{game}/{LAUNCHER}')
        os.chmod(f'{game}/{LAUNCHER}', 0o755)
        before = state(game)
        p = subprocess.Popen([f'{game}/{LAUNCHER}', '60'])
        said = script(game, want=5)
        p.kill()
        p.wait()
        pc.check(LAUNCHER in said, f'it does not say what to close: {said}')
        pc.same(game, before, 'with the launcher open')
        os.remove(f'{game}/{LAUNCHER}')
        if script == pc.install:
            pc.install(game)


def newer_exe(pc):
    """A10: NeoEE's updater brought a newer exe and the Engineer was turned on after the install"""
    for name, neo, own in (('neo', True, False), ('neo with a rules file', True, True), ('gog', False, False)):
        game = pc.folder(f'{name}/Empire Earth', neo)
        if own:
            write(f'{game}/Data/db/dbtechtree.dat', b"another mod's rules")
        text = (NEO if neo else b'') + b'the second version'
        pc.install(game)
        write(f'{game}/Empire Earth.exe', make_exe(text, patched=not neo, big=True))           # as the launcher patches it
        shutil.copy(f'{game}/{DIR}/rules/dbtechtree.dat', f'{game}/Data/db/dbtechtree.dat')
        pc.uninstall(game)
        pc.check(read(f'{game}/Empire Earth.exe') == make_exe(text), f'{name}: not the newer exe with the patches undone')
        left = f'{game}/Data/db/dbtechtree.dat'
        pc.check(read(left) == b"another mod's rules" if own else not os.path.exists(left), f'{name}: the Engineer rules are still there')


def bad_lists(pc):
    """A11: lists that name other files: nothing outside the game folder, and no file of the game, is touched"""
    game = pc.folder('games/Empire Earth')
    victim = os.path.join(pc.work, 'victim')
    for n in ('one.txt', 'two.dat', 'three.dat', 'four.cfg'):
        write(f'{victim}/{n}', b'not yours')
    outside, own = state(victim), state(game)
    pc.install(game)
    os.symlink(victim, f'{game}/Data/Textures/link')
    evil = ['..\\..\\victim\\one.txt', f'{victim}/one.txt', 'C:\\Windows\\win.ini', 'Data\\db\\..\\..\\..\\..\\victim\\two.dat', '. .\\. .\\victim\\one.txt',
            'Data\\Textures\\link\\three.dat', 'Empire Earth.exe', 'Data\\data.ssa', 'Users\\default\\config.cfg']
    with open(f'{game}/{BACKUP}/manifest.txt', 'a', encoding='utf-8') as f:
        f.write(''.join(e + '\r\n' for e in evil))
    write(f'{game}/{BACKUP}/shortcuts.txt', f'{victim}/one.txt\r\n{game}/Data/data.ssa\r\n'.encode())
    for e in ('victim/one.txt', '../victim/one.txt'):
        write(f'{game}/{BACKUP}/files/{e}', b'planted')
    write(f'{game}/{BACKUP}/files/Data/Textures/link/three.dat', b'planted')
    pc.install(game)
    pc.check(state(victim) == outside, f'a second install: {difference(outside, state(victim))}')
    pc.uninstall(game, want=3)
    pc.check(state(victim) == outside, f'uninstall: {difference(outside, state(victim))}')
    os.remove(f'{game}/Data/Textures/link')
    pc.same(game, own, 'the game')
    # the whole backup folder led somewhere else
    pc.install(game)
    shutil.move(f'{game}/{BACKUP}', f'{victim}/moved')
    os.symlink(f'{victim}/moved', f'{game}/{BACKUP}')
    was = state(victim)
    pc.install(game, want=1)
    pc.uninstall(game, want=1)
    pc.check(state(victim) == was, f'a linked backup folder: {difference(was, state(victim))}')


def changed_original(pc):
    """A32: a saved original changed after the install is not put back with administrator rights"""
    game = pc.folder('Empire Earth')
    before = state(game)
    pc.install(game)
    write(f'{game}/{BACKUP}/files/Data/db/dbuifonts.dat', b'planted')
    write(f'{game}/{BACKUP}/Language.dll.original', b'planted')
    os.remove(f'{game}/Empire Earth.exe')
    write(f'{game}/{BACKUP}/Empire Earth.exe', b'planted')
    said = pc.uninstall(game, want=3)
    pc.check('dbuifonts.dat' in said and 'Language.dll' in said, f'it does not say which files: {said[-600:]}')
    pc.check(not any(read(os.path.join(d, f)) == b'planted' for d, _, fs in os.walk(game) if BACKUP not in d for f in fs), 'a planted file was put into the game')
    pc.check(read(f'{game}/{BACKUP}/files/Data/db/dbuifonts.dat') == b'planted', 'the saved file is not there to look at')
    pc.check(not os.path.exists(f'{game}/Data/db/dbuifonts.dat'), "EE+'s own file stayed")
    changed = {k for k in before if state(game).get(k) != before[k]}
    pc.check(changed == {'Empire Earth.exe', 'Language.dll', 'Data/db', 'Data/db/dbuifonts.dat'}, f'also changed: {sorted(changed)}')


def planted_text_file(pc):
    """A32: a second install does not vouch for a Language.dll.original that somebody put there since the first"""
    game = pc.folder('Empire Earth')
    pc.install(game)
    write(f'{game}/{BACKUP}/Language.dll.original', b'planted')
    pc.install(game)
    said = pc.uninstall(game, want=3)
    pc.check('Language.dll' in said, f'it does not say which file: {said[-600:]}')
    pc.check(read(f'{game}/Language.dll') != b'planted', 'the planted file was put into the game')


def cut_off_backup(pc):
    """A32: a backup that was cut off while it was written is made again, from the untouched game file"""
    game = pc.folder('Empire Earth')
    before = state(game)
    new = NAMES['EEP_TMP_NEW']
    write(f'{game}/{BACKUP}/Empire Earth.exe{new}', b'MZ')
    write(f'{game}/{BACKUP}/files/Data/db/dbuifonts.dat{new}', b'ano')
    pc.install(game)
    pc.uninstall(game)
    pc.same(game, before, 'after a cut-off backup')


def from_3100(pc):
    """an install of 3.10.0 (no hashes, dgVoodoo2 in a file of its own): its choices and the player's files are kept"""
    game = pc.folder('Empire Earth')
    before = state(game)
    pc.install(game)
    listed = f'{game}/{BACKUP}/manifest.txt'
    write(listed, read(listed).replace(b'\r\n', b'\n').replace(b'\n', b'\r\n'))
    write(f'{game}/{BACKUP}/dgvoodoo_installed.txt', b'yes\r\n')
    for f in ('DDraw.dll', 'D3DImm.dll', 'dgVoodoo.conf'):
        write(f'{game}/{f}', b'dgVoodoo2')
    with open(pc.registry, encoding='utf-8') as f:
        lines = [x for x in f if not x.startswith('HKLM')]
    with open(pc.registry, 'w', encoding='utf-8') as f:
        f.writelines(lines)
    os.remove(f'{game}/Data/db/dbtechtree.dat')                                 # the Engineer switched off
    ini = read(f'{game}/{INI}')
    pc.check(b'AgeNotEpoch=1' in ini, 'the settings file has no AgeNotEpoch=1')
    write(f'{game}/{INI}', ini.replace(b'AgeNotEpoch=1', b'AgeNotEpoch=0'))
    pc.set(GAME_KEY, 'Game Window Width', 'DWord 3840')                         # chosen in the launcher, which did not save it
    pc.set(GAME_KEY, 'Game Window Height', 'DWord 2160')
    pc.run('install', game, '-SkipDgVoodoo', '-HudSize', '130')                 # as Setup does it: no screen size
    pc.check(not os.path.exists(f'{game}/Data/db/dbtechtree.dat'), 'the Engineer is on again')
    pc.check(b'AgeNotEpoch=0' in read(f'{game}/{INI}'), 'a setting was lost')
    pc.check(read(f'{game}/{BACKUP}/screen.txt').strip() == b'3840x2160', 'the screen size chosen in the launcher was lost (#64)')
    pc.uninstall(game)
    pc.same(game, before, 'uninstalled after an update from 3.10.0')


def from_3110(pc):
    """an update from 3.11.0: the files of its navy look go, and what the player had in their place comes back"""
    game = pc.folder('Empire Earth')
    before = state(game)
    had = ['Data/WONLobby Resources/_LobbySkin.cfg', 'Data/Textures/uicontrols.sst']
    came = ['Data/WONLobby Resources/Images/Main.jpg', f'Data/Textures/{NAMES["EEP_TEX_PREFIX"]}hud.sst', f'{DIR}/fonts/Title.ttf', f'{DIR}/civ/dark/1.sst']
    own = {f: read(f'{game}/{f}') for f in had}
    pc.pkg = os.path.join(pc.work, 'package of 3.11.0')
    shutil.copytree(PKG, pc.pkg)
    for f in had + came:
        pc.check(not os.path.exists(f'{PKG}/files/{f}'), f'the package still has {f}')
        write(f'{pc.pkg}/files/{f}', b'navy and cyan')
    pc.install(game)
    pc.check(all(read(f'{game}/{f}') == b'navy and cyan' for f in had + came), 'the old look was not installed')
    pc.pkg = PKG
    pc.install(game)
    for f in had:
        pc.check(read(f'{game}/{f}') == own[f], f"{f}: not the player's own")
    for f in came:
        pc.check(not os.path.exists(f'{game}/{f}'), f'{f} is still there')
    pc.uninstall(game)
    pc.same(game, before, 'uninstalled after an update from 3.11.0')


def dgvoodoo(pc):
    """A12, #66, #69: a changed download is refused; the player's own dgVoodoo.conf is never touched"""
    game = pc.folder('Empire Earth')
    write(f'{game}/dgVoodoo.conf', b"the player's settings")
    before = state(game)
    fake = os.path.join(pc.work, 'fake.zip')
    os.makedirs(os.path.join(pc.work, 'zip', 'MS', 'x86'))
    for f in ('DDraw.dll', 'D3DImm.dll'):
        write(os.path.join(pc.work, 'zip', 'MS', 'x86', f), b'changed')
    shutil.make_archive(fake[:-4], 'zip', os.path.join(pc.work, 'zip'))
    said = pc.install(game, '-WithDgVoodoo', STANDIN_ZIP=fake)
    pc.check('not the dgVoodoo2 2.87.5' in said, f'it does not say why: {said[-600:]}')
    pc.check(not os.path.exists(f'{game}/DDraw.dll') and not os.path.exists(f'{game}/D3DImm.dll'), 'a changed dgVoodoo2 was installed')
    pc.check(read(f'{game}/dgVoodoo.conf') == b"the player's settings", 'dgVoodoo.conf was overwritten')
    pc.uninstall(game)
    pc.same(game, before, 'after a refused download')
    write(f'{game}/DDraw.dll', b"the player's dgVoodoo2")
    pc.install(game, '-WithDgVoodoo')
    pc.check(read(f'{game}/dgVoodoo.conf') == b"the player's settings", 'dgVoodoo.conf was overwritten next to the player\'s DDraw.dll')


def honest(pc):
    """#72: a step that did not work is not called a success"""
    game = pc.folder('Empire Earth')
    before = state(game)
    said = pc.run('install', game, '-SkipDgVoodoo', '-HudSize', '100', '-Screen', '1x1', want=1)
    pc.check('is installed.' not in said, 'it says "installed" without the menus for the screen')
    pc.uninstall(game)
    pc.same(game, before, 'after a failed screen size')
    write(f'{game}/Empire Earth.exe', b'MZ another build')
    said = pc.install(game, want=7)
    pc.check('WARNING' in said, 'no warning for an exe it does not know')
    pc.uninstall(game)
    pc.check(read(f'{game}/Empire Earth.exe') == b'MZ another build', 'the unknown exe was changed')


def two_copies(pc):
    """A14, #68: Steam's and GOG's copies, side by side: each comes and goes without touching the other"""
    steam, gog = pc.folder('steamapps/common/Empire Earth Gold Edition/Empire Earth'), pc.folder('GOG Games/Empire Earth')
    clean, values = state(steam), pc.values()
    pc.set(rf'HKCU\{REG}\Copies', 'EE', f'String {steam}')                      # as before 3.11.0
    pc.install(steam)
    with_steam = state(steam)
    pc.install(gog)
    pc.same(steam, with_steam, "installing GOG's copy changed Steam's")
    now = pc.values()
    for hive in ('HKCU\\' + REG, MACHINE):
        pc.check((now.get((hive + r'\Copies', 'Steam')), now.get((hive + r'\Copies', 'EE'))) == (f'String {steam}', f'String {gog}'), f'{hive}: the two copies are not listed apart')
    pc.uninstall(steam)
    pc.same(steam, clean, "Steam's copy after its uninstall")
    pc.check(os.path.exists(f'{gog}/{NAMES["EEP_DLL"]}'), "GOG's copy lost its renderer")
    pc.check(pc.values().get((GAME_KEY, 'Rasterizer Name')) == f'String {RENDERER}', "GOG's copy lost its renderer setting")
    pc.check(set(pc.shortcuts().values()) == {f'{gog}/{LAUNCHER}'}, f'the shortcut does not open GOG\'s copy: {pc.shortcuts()}')
    pc.uninstall(gog)
    pc.same(gog, clean, "GOG's copy after its uninstall")
    pc.clean(values)


def art_of_conquest(pc):
    """#55, #76: The Art of Conquest: a shortcut, a round trip, and an error is an error"""
    game = os.path.join(pc.work, 'GOG', 'Empire Earth - The Art of Conquest')
    write(f'{game}/EE-AOC.exe', b'MZ made up')
    before, values = state(game), pc.values()
    pc.run('aoc', game)
    pc.check(set(pc.shortcuts().values()) == {f'{game}/{LAUNCHER}'}, 'no shortcut')
    os.remove(f'{game}/{INI}')
    os.makedirs(f'{game}/{INI}.d')
    os.symlink('/proc/1/nowhere', f'{game}/{BACKUP}/files')
    shutil.move(f'{game}/{BACKUP}', f'{game}/elsewhere')
    os.symlink(f'{game}/elsewhere', f'{game}/{BACKUP}')
    pc.run('aoc', game, '-Uninstall', want=1)
    pc.check(os.path.exists(f'{game}/{NAMES["EEP_DLL"]}'), 'a refused uninstall removed the renderer')
    os.remove(f'{game}/{BACKUP}')
    shutil.move(f'{game}/elsewhere', f'{game}/{BACKUP}')
    os.rmdir(f'{game}/{INI}.d')
    written_in_use(game)
    pc.run('aoc', game, '-Uninstall')
    pc.same(game, before, 'after the uninstall')
    now = pc.values()
    pc.check({k: v for k, v in now.items() if 'Art of Conquest' not in k[0]} == values and not pc.shortcuts(), 'something is left')


TESTS = [(round_trip, True), (round_trip, False), (all_users, True), (broken_copy, True), (killed, True), (killed_and_repeated, True), (killed_uninstall, True), (broken_uninstall, True), (running, True), (newer_exe, True),
         (bad_lists, True), (bad_lists, False), (changed_original, True), (planted_text_file, True), (cut_off_backup, True), (from_3100, True), (from_3110, True), (dgvoodoo, True), (honest, True), (two_copies, True),
         (art_of_conquest, True)]


def one(test, admin):
    pc = Pc(f'{test.__name__}{"" if admin else " as a normal user"}', admin)
    begin = time.time()
    try:
        test(pc)
    except (OSError, subprocess.SubprocessError) as e:
        pc.bad.append(f'{pc.name}: {type(e).__name__}: {e}')
    print(f'{"FAIL" if pc.bad else "ok  "} {pc.name} ({time.time() - begin:.0f} s)', flush=True)
    return pc.bad


def main():
    if not os.path.exists(PKG):
        sys.exit(f'install-test: {PKG} is missing')
    shutil.rmtree(WORK, ignore_errors=True)
    Pc.stand_in = stand_in(os.path.join(WORK, 'stand-in'))
    names = sys.argv[1:]
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        bad = [x for j in [pool.submit(one, t, a) for t, a in TESTS if not names or t.__name__ in names] for x in j.result()]
    if bad:
        print('\n'.join(bad))
        sys.exit(f'install-test: FAILED ({len(bad)})')
    print('install-test: ok')


if __name__ == '__main__':
    main()
