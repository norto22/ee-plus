"""make setup-check: Setup and the install scripts refuse a folder with Empire Earth Re-Vision, and change nothing;
Setup installs, updates and removes for real.

Setup runs in Wine, the PowerShell scripts in PowerShell 7, on made-up game folders. Wine has no PowerShell: a small
program of that name (POWERSHELL below) hands each script to PowerShell 7, with install_test.py's stand-ins for what
only Windows has. Screenshots of Setup's first two pages go to build/smoke/."""
import concurrent.futures
import hashlib
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [HERE, os.path.join(ROOT, 'src')]
import install_test  # noqa: E402
from product import NAMES  # noqa: E402
from winebox import Box  # noqa: E402

OUT = os.path.join(ROOT, 'build', 'smoke')
PKG = os.path.join(ROOT, 'build', 'package-test', NAMES['EEP_TOOLS_DIR'])
SETUP = os.path.join(ROOT, 'build', 'package-test', 'EE Plus Test Setup.exe')        # made from made-up data: never the one in build/
UNINSTALL = r'HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall'
APPS = r'Software\Microsoft\Windows\CurrentVersion\Uninstall' + '\\' + NAMES['EEP_UNINSTALL_ID']
TOOLS = NAMES['EEP_TOOLS_DIR']
UNINSTALLER = f'{TOOLS}/Uninstall {NAMES["EEP_FILE_NAME"]}.exe'
STEAM_GAME = 'steamapps/common/Empire Earth Gold Edition'
POWERSHELL = r'''
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
/* powershell.exe for Wine: writes its arguments to a file (paths as Linux has them), starts run.sh, which runs
   PowerShell 7, and passes its output and exit code on */
int main(void)
{
    char *(CDECL *linux_name)(LPCWSTR) = (void *)GetProcAddress(GetModuleHandleA("kernel32"), "wine_get_unix_file_name");
    WCHAR dir[MAX_PATH], file[MAX_PATH], cmd[2 * MAX_PATH];
    char text[4 * MAX_PATH];
    int n, code = 99;
    DWORD got;
    LPWSTR *a = CommandLineToArgvW(GetCommandLineW(), &n);
    GetEnvironmentVariableW(L"STANDIN_CALLS", dir, MAX_PATH);
    swprintf(file, MAX_PATH, L"%ls\\%lu-%lu", dir, GetTickCount(), GetCurrentProcessId());   /* Wine uses process numbers again */
    FILE *f = _wfopen(file, L"wb");
    if (!f || !linux_name) return 98;
    GetModuleFileNameW(NULL, cmd, MAX_PATH);
    WideCharToMultiByte(CP_UTF8, 0, cmd, -1, text, sizeof text, NULL, NULL);
    fprintf(f, "%s\n", text);
    for (int i = 1; i < n; i++) {
        char *p = a[i][0] && a[i][1] == ':' ? linux_name(a[i]) : NULL;
        if (!p) WideCharToMultiByte(CP_UTF8, 0, a[i], -1, text, sizeof text, NULL, NULL);
        fprintf(f, "%s\n", p ? p : text);
    }
    fclose(f);
    swprintf(cmd, 2 * MAX_PATH, L"\"Z:\\bin\\bash\" \"%hs/run.sh\" \"%hs\"", linux_name(dir), linux_name(file));
    STARTUPINFOW si = { sizeof si };
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return 97;
    wcscat(file, L".exit");
    while (GetFileAttributesW(file) == INVALID_FILE_ATTRIBUTES) Sleep(50);
    f = _wfopen(file, L"rb");
    if (!f || fscanf(f, "%d", &code) != 1) return 96;
    fclose(f);
    wcscpy(wcsrchr(file, '.'), L".out");
    f = _wfopen(file, L"rb");
    while (f && (got = fread(text, 1, sizeof text, f))) fwrite(text, 1, got, stdout);
    return code;
}
'''
RUN = r'''#!/bin/bash
# run.sh <file>: its lines are powershell.exe's own path, the switches, -File, the script and its arguments
mapfile -t a < "$1"
while [ "${a[0]}" != -File ]; do a=("${a[@]:1}"); done
env -u LD_PRELOAD -u TEMP -u TMP HOME=/root LOCALAPPDATA="$STANDIN_WINDOWS/AppData" STANDIN_ADMIN=1 STANDIN_REGISTRY="$STANDIN_WINDOWS/registry.txt" STANDIN_FOLDERS="$STANDIN_WINDOWS" \
    pwsh -NoProfile -NonInteractive -File "$STANDIN" "${a[@]:1}" < /dev/null > "$1.out" 2>&1
echo $? > "$1.new"
mv "$1.new" "$1.exit"
'''
GAMES = ('clean', 'eeplus', 'revision-backup', 'revision-dll', 'revision-tools')


def make_game(folder, kind):
    os.makedirs(folder)
    for exe in ('Empire Earth.exe', 'EE-AOC.exe'):
        with open(os.path.join(folder, exe), 'wb') as f:
            f.write(b'MZ made up for a test')
    if kind == 'eeplus':
        os.makedirs(os.path.join(folder, NAMES['EEP_BACKUP_DIR']))
        with open(os.path.join(folder, NAMES['EEP_DLL']), 'wb') as f:
            f.write(b'x')
    if kind == 'revision-backup':
        os.makedirs(os.path.join(folder, NAMES['EEP_FOREIGN_BACKUP']))
        with open(os.path.join(folder, NAMES['EEP_FOREIGN_BACKUP'], 'Empire Earth.exe'), 'wb') as f:
            f.write(b'the original')
    if kind == 'revision-dll':
        with open(os.path.join(folder, NAMES['EEP_FOREIGN_DLL']), 'wb') as f:
            f.write(b'x')
    if kind == 'revision-tools':                        # may be all that is left of it: the message says to delete it then
        os.makedirs(os.path.join(folder, NAMES['EEP_FOREIGN_TOOLS']))


def state(folder):
    out = {}
    for d, ds, fs in os.walk(folder):
        out.update({os.path.relpath(os.path.join(d, x), folder): 'folder' for x in ds})
        for x in fs:
            with open(os.path.join(d, x), 'rb') as f:
                out[os.path.relpath(os.path.join(d, x), folder)] = hashlib.sha256(f.read()).hexdigest()
    return out


def script(name, folder, want, *switches):
    """run one install script on a made-up folder that it must leave alone: [what went wrong]"""
    before = state(folder)
    p = subprocess.run(['pwsh', '-NoProfile', '-NonInteractive', '-File', os.path.join(PKG, f'{NAMES["EEP_FILE_PREFIX"]}{name}.ps1'), '-GameDir', folder, *switches],
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, check=False)
    same = state(folder) == before
    what = ' '.join([f'{name}.ps1', *switches, 'on', os.path.basename(folder)])
    good = p.returncode == want and same
    print(f'{"ok  " if good else "FAIL"} {what}: exit code {p.returncode}')
    return [] if good else [f'{what}: exit code {p.returncode}, wanted {want}, changed: {not same}\n{p.stdout[-800:]}']


def scripts(work):
    bad = []
    for name in ('install', 'aoc'):
        for kind in GAMES:
            folder = os.path.join(work, 'ps', name, kind + " it's a test")
            make_game(folder, kind)
            foreign = kind.startswith('revision')
            bad += script(name, folder, 2 if foreign else 0, '-CheckOnly')
            if foreign:                                     # refused without -CheckOnly as well
                bad += script(name, folder, 2)
    folder = os.path.join(work, 'ps', 'both')
    make_game(folder, 'eeplus')
    return bad + script('aoc', folder, 1, '-Uninstall', '-CheckOnly')       # must not uninstall


def setup_log(box, name='Setup'):
    for d, _, fs in os.walk(os.path.join(box.env['WINEPREFIX'], 'drive_c')):
        for x in fs:
            if x == f'{NAMES["EEP_FILE_NAME"]} {name}.log':
                with open(os.path.join(d, x), encoding='utf-16') as f:
                    return os.path.join(d, x), f.read().strip()
    return None, ''


def silent(work, name, games, args, want):
    """games: {'steam' | 'library' | 'neoee': kind}, each registered the way that edition registers itself;
    'aoc' is The Art of Conquest next to the Steam copy, which Setup finds from there"""
    with Box(os.path.join(work, name)) as box:
        folders = {}
        for edition, kind in games.items():
            if edition == 'aoc':
                folders[edition] = os.path.join(box.work, STEAM_GAME, 'Empire Earth - The Art of Conquest')
                make_game(folders[edition], kind)
                continue
            top = os.path.join(box.work, STEAM_GAME if edition == 'steam' else edition + ' games')
            folders[edition] = os.path.join(top, 'Empire Earth')
            make_game(folders[edition], kind)
            win = 'Z:' + top.replace('/', '\\')
            if edition == 'steam':
                box.reg(UNINSTALL + r'\Steam App 254760', 'InstallLocation', win, view=64)
            elif edition == 'library':                  # a second Steam library folder, and no Uninstall entry
                steam = os.path.join(box.work, 'Steam', 'steamapps')
                os.makedirs(steam)
                shared = os.path.join(box.work, 'Bibliothèque Steam')         # Steam writes the file in UTF-8
                os.makedirs(os.path.join(shared, 'steamapps', 'common'))
                os.rename(top, os.path.join(shared, 'steamapps', 'common', 'Empire Earth Gold Edition'))
                folders[edition] = os.path.join(shared, 'steamapps', 'common', 'Empire Earth Gold Edition', 'Empire Earth')
                with open(os.path.join(steam, 'libraryfolders.vdf'), 'w', encoding='utf-8') as f:
                    f.write('"libraryfolders"\n{\n\t"1"\n\t{\n\t\t"path"\t\t"Z:' + shared.replace('/', '\\\\') + '"\n\t}\n}\n')
                box.reg(r'HKLM\SOFTWARE\Valve\Steam', 'InstallPath', 'Z:' + os.path.dirname(steam).replace('/', '\\'))
            else:
                open(os.path.join(folders[edition], 'neoee.dll'), 'wb').close()
                box.reg(UNINSTALL + r'\NeoEE_is1', 'DisplayName', 'NeoEE')
                box.reg(UNINSTALL + r'\NeoEE_is1', 'InstallLocation', win)
        before = {e: state(f) for e, f in folders.items()}
        code = box.run(SETUP, *args)
        box.settle()
        _, said = setup_log(box)
        same = before == {e: state(f) for e, f in folders.items()}
        foreign = [folders[e] for e, k in games.items() if k.startswith('revision')]
        named = (foreign[0] if foreign else next(iter(folders.values()), '')).replace('/', '\\')
        words = {2: 'Uninstall it first', 0: 'Ready to install', 3: 'was not found'}[want] in said and named in said
        good = code == want and same and words
        print(f'{"ok  " if good else "FAIL"} Setup {" ".join(args)}, {name}: exit code {code}, folders unchanged: {same}, log: {said}')
        return [] if good else [f'Setup, {name}: exit code {code} (wanted {want}), unchanged {same}, log "{said}"']


def setup_source():
    """what Wine does not show: Windows looks for a bare program name next to Setup first, and Wine has no
    administrator rights to hand on to the launcher"""
    with open(os.path.join(ROOT, 'src', 'setup', 'setup.nsi'), encoding='utf-8') as f:
        code = [line for line in f if not line.lstrip().startswith(';')]
    bad = [f'setup.nsi starts PowerShell without its full path: {line.strip()[:90]}' for line in code
           if re.search(r'powershell\.exe', re.sub(r'"\$SYSDIR\\WindowsPowerShell\\v1\.0\\powershell\.exe"', '', line), re.I)]
    starts = [line for line in code if 'ExecShell' in line or re.search(r'\bExec(Wait)?\b', line)]
    bad += [f'setup.nsi starts a program with administrator rights: {line.strip()[:90]}' for line in starts if '--as-user' not in line]
    if not starts or not any('powershell.exe' in line for line in code):
        bad.append('setup.nsi: nothing was checked, the patterns in setup_check.py no longer match')
    print(f'{"FAIL" if bad else "ok  "} Setup starts PowerShell by its full path, and the launcher as the player')
    return bad


def broken_lists(work):
    """A13: Steam library lists that are damaged or absurdly long: the game is found, and soon"""
    bad = []
    with Box(os.path.join(work, 'library lists')) as box:
        steam, shared = os.path.join(box.work, 'Steam'), os.path.join(box.work, 'Library')
        game = os.path.join(shared, STEAM_GAME, 'Empire Earth')
        make_game(game, 'clean')
        box.reg(r'HKLM\SOFTWARE\Valve\Steam', 'InstallPath', win(steam))
        path = b'\t\t"path"\t\t"' + win(shared).replace('\\', '\\\\').encode() + b'"'
        other = b'\t\t"path"\t\t"Q:\\\\Games %d"\n'
        lists = [('the last line has no end', b'"libraryfolders"\n{\n' + path, True),
                 ('bytes that are not UTF-8', b'"libraryfolders"\n{\n\t\t"label"\t\t"\xff\xfe\x80"\n\t\t"path"\t\t"D:\\\\\xe9\xff"\n' + path + b'\n}\n', True),
                 ('4,000 lines, the game last', b'"libraryfolders"\n{\n' + b'\t\t\t"254760"\t\t"123456"\n' * 4000 + path + b'\n}\n', True),
                 ('4,000 libraries, the game among the first', b''.join(other % i for i in range(20)) + path + b'\n' + b''.join(other % i for i in range(4000)), True),
                 ('4,000 libraries without the game', b''.join(other % i for i in range(4000)), False),
                 ('an empty file', b'', False)]

        def search():
            """(exit code, seconds) of the fastest of three starts: the server has other work too"""
            best = None, 300
            for _ in range(3):
                begin = time.time()
                try:
                    code = box.run(SETUP, '/S', '/CHECK', timeout=120)
                except subprocess.TimeoutExpired:
                    box.kill()
                    return None, 120
                best = min(best, (code, time.time() - begin), key=lambda x: x[1])
                box.settle()
                if best[1] < 5:
                    break
            return best
        search()                                            # the first start of Wine takes longer
        start = search()[1]                                 # Setup's own start, without a list
        for what, data, there in lists:
            install_test.write(os.path.join(steam, 'steamapps', 'libraryfolders.vdf'), data)
            code, took = search()
            took -= start
            said = setup_log(box)[1]
            good = code == (0 if there else 3) and (win(game) in said) == there and took < 10
            print(f'{"ok  " if good else "FAIL"} Steam library list, {what}: exit code {code}, searched {took:.1f} s')
            bad += [] if good else [f'Steam library list, {what}: exit code {code}, searched {took:.1f} s, log "{said}"']
    return bad


def win(path):
    return 'Z:' + path.replace('/', '\\')


class RealPc:
    """a Windows with PowerShell and made-up copies of the game, for the real Setup"""
    def __init__(self, box):
        self.box, self.bad = box, []
        self.calls, self.windows = os.path.join(box.work, 'calls'), os.path.join(box.work, 'windows')
        for d in (self.calls, *(os.path.join(self.windows, x) for x in ('Desktop', 'Programs', 'CommonDesktopDirectory', 'CommonPrograms'))):
            os.makedirs(d)
        with open(os.path.join(self.windows, 'registry.txt'), 'w', encoding='utf-8') as f:
            f.write(f'{install_test.GAME_KEY}\tRasterizer Name\tString Direct3D\n')
        with open(os.path.join(self.calls, 'run.sh'), 'w', encoding='utf-8') as f:
            f.write(RUN)
        box.env.update(STANDIN_CALLS=win(self.calls), STANDIN=install_test.Pc.stand_in, STANDIN_WINDOWS=self.windows)
        there = os.path.join(box.env['WINEPREFIX'], 'drive_c', 'windows', 'system32', 'WindowsPowerShell', 'v1.0')
        os.makedirs(there, exist_ok=True)
        if os.path.lexists(os.path.join(there, 'powershell.exe')):
            os.remove(os.path.join(there, 'powershell.exe'))
        shutil.copy(os.path.join(os.path.dirname(install_test.Pc.stand_in), 'powershell.exe'), there)

    def check(self, good, what):
        if not good:
            self.bad.append(what)

    def run(self, exe, *args, want=0):
        code = self.box.run(exe, *args)
        self.box.settle()                                   # an uninstaller goes on in a copy of itself
        self.check(want is None or code == want, f'{os.path.basename(exe)}: exit code {code}, wanted {want}: {setup_log(self.box)[1]}\n{self.said()}')

    def said(self):
        """what the last two scripts printed, with their exit codes"""
        out = sorted((os.path.join(self.calls, f) for f in os.listdir(self.calls) if f.endswith('.out')), key=os.path.getmtime)
        return '\n'.join(f'[exit code {install_test.read(f[:-4] + ".exit").decode().strip()}] ' + install_test.read(f).decode(errors='replace')[-900:] for f in out[-2:]) or '(no script ran)'

    def apps(self):
        """{suffix: install folder} of EE+'s entries in Windows Settings > Apps"""
        out = {}
        for suffix in ('', 'Steam', 'NeoEE', 'AoC', 'AoCSteam', 'AoCNeoEE'):
            p = subprocess.run(['wine', 'reg', 'query', 'HKLM\\' + APPS + suffix, '/v', 'InstallLocation'], env=self.box.env,
                               stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, check=False, timeout=60)
            m = re.search(r'REG_SZ\s+(.+?)\r?\n', p.stdout.decode(errors='replace'))
            if p.returncode == 0 and m:
                out[suffix] = m[1]
        return out


def steam_and_gog(box, pc):
    """A14, A33: Steam's and GOG's copies and The Art of Conquest, from the first install to the last uninstall"""
    steam, gog = os.path.join(box.work, STEAM_GAME, 'Empire Earth'), os.path.join(box.work, 'GOG Games', 'Empire Earth')
    aoc = os.path.join(box.work, STEAM_GAME, 'Empire Earth - The Art of Conquest')
    folders = steam, gog, aoc
    install_test.make_game(steam)
    install_test.make_game(gog)
    install_test.write(os.path.join(aoc, 'EE-AOC.exe'), b'MZ made up')
    before = {f: state(f) for f in folders}
    box.reg(UNINSTALL + r'\Steam App 254760', 'InstallLocation', win(os.path.dirname(steam)), view=64)
    box.reg(r'HKLM\SOFTWARE\GOG.com\Games\1', 'gameName', 'Empire Earth Gold')
    box.reg(r'HKLM\SOFTWARE\GOG.com\Games\1', 'path', win(gog))
    box.reg('HKLM\\' + APPS, 'InstallLocation', win(steam))               # before 3.11.0 Steam's copy had the entry without a suffix
    # a program of that name next to Setup must not run (it would have administrator rights)
    downloads = os.path.join(box.work, 'Downloads')
    os.makedirs(downloads)
    shutil.copy(SETUP, os.path.join(downloads, 'Setup.exe'))
    shutil.copy(os.path.join(os.path.dirname(install_test.Pc.stand_in), 'powershell.exe'), downloads)

    pc.run(os.path.join(downloads, 'Setup.exe'), '/S')
    want = {'': win(gog), 'Steam': win(steam), 'AoCSteam': win(aoc)}
    pc.check(pc.apps() == want, f'the entries in Apps are {pc.apps()}, wanted {want}')
    ran = {install_test.read(os.path.join(pc.calls, f)).decode().split('\n')[0].lower() for f in os.listdir(pc.calls) if '.' not in f}
    pc.check(ran == {'c:\\windows\\system32\\windowspowershell\\v1.0\\powershell.exe'}, f'the PowerShell that ran: {ran}')
    listed = {k: v for k, v in state(os.path.join(PKG, 'files')).items() if v != 'folder' and not k.startswith(('Data/db/', NAMES['EEP_INI']))}
    for game in (steam, gog):
        have = state(game)
        pc.check(not [k for k, v in listed.items() if have.get(k) != v], f'{game}: not all files of the package are there')
        pc.check(install_test.read(f'{game}/Empire Earth.exe') == install_test.make_exe(patched=True, big=True), f'{game}: the exe is not patched')
        pc.check(os.path.exists(os.path.join(game, UNINSTALLER)), f'{game}: no uninstaller')
    now = values(pc)
    pc.check(now.get((install_test.GAME_KEY, 'Rasterizer Name')) == f'String {NAMES["EEP_RENDERER_NAME"]}', 'the renderer is not chosen')
    pc.check({k[1]: v for k, v in now.items() if k[0] == install_test.MACHINE + r'\Copies'} ==
             {'EE': f'String {gog}', 'Steam': f'String {steam}', 'SteamAoC': f'String {aoc}'}, 'the copies are not listed for the launcher')

    # an update of both keeps each one's own sizes; then one goes, and the other must not change
    for game, hud in ((steam, b'115'), (gog, b'130')):
        install_test.write(f'{game}/{NAMES["EEP_BACKUP_DIR"]}/hudsize.txt', hud + b'\r\n')
    pc.run(SETUP, '/S')
    pc.check(pc.apps() == want, f'after an update the entries in Apps are {pc.apps()}')
    for game, hud in ((steam, b'115'), (gog, b'130')):
        pc.check(install_test.read(f'{game}/{NAMES["EEP_BACKUP_DIR"]}/hudsize.txt').strip() == hud, f'{game}: the update changed its HUD size')
    other = state(steam)
    pc.run(os.path.join(gog, UNINSTALLER), '/S', want=None)
    pc.check(state(gog) == before[gog], f'GOG\'s copy after its uninstall: {install_test.difference(before[gog], state(gog))}\n{pc.said()}')
    pc.check(state(steam) == other, f'removing GOG\'s copy changed Steam\'s: {install_test.difference(other, state(steam))}')
    pc.check(pc.apps() == {'Steam': win(steam), 'AoCSteam': win(aoc)}, f'the entries in Apps are {pc.apps()} without GOG\'s copy')
    for game in (steam, aoc):
        pc.run(os.path.join(game, UNINSTALLER), '/S', want=None)
        pc.check(state(game) == before[game], f'{game} after its uninstall: {install_test.difference(before[game], state(game))}\n{pc.said()}')
    pc.check(not pc.apps(), f'still in Apps: {pc.apps()}')


def values(pc):
    with open(os.path.join(pc.windows, 'registry.txt'), encoding='utf-8') as f:
        return {tuple(x[:2]): x[2] for x in (line.rstrip('\n').split('\t', 2) for line in f) if len(x) == 3}


def failures(box, pc):
    """A9, A33: a script that fails: the uninstaller and the Apps entry stay, and the second try works. A12: the
    uninstaller does nothing in a folder that is not its own"""
    game = os.path.join(box.work, STEAM_GAME, 'Empire Earth')
    aoc = os.path.join(box.work, STEAM_GAME, 'Empire Earth - The Art of Conquest')
    install_test.make_game(game)
    install_test.write(os.path.join(aoc, 'EE-AOC.exe'), b'MZ made up')
    before = {f: state(f) for f in (game, aoc)}
    box.reg(UNINSTALL + r'\Steam App 254760', 'InstallLocation', win(os.path.dirname(game)), view=64)
    blocks = f'{game}/{NAMES["EEP_DIR"]}/repair'
    os.makedirs(f'{blocks}/{NAMES["EEP_DLL"]}/in the way')
    pc.run(SETUP, '/S', want=4)
    pc.check('Steam' in pc.apps() and os.path.exists(os.path.join(game, UNINSTALLER)), 'an install that stopped half-way cannot be removed: no uninstaller or Apps entry')
    shutil.rmtree(blocks)
    pc.run(SETUP, '/S')

    moved = os.path.join(box.work, 'Desktop')                               # #77: moved to another folder
    install_test.write(os.path.join(moved, 'letter.txt'), b'mine')
    shutil.copy(os.path.join(game, UNINSTALLER), moved)
    shutil.copy(os.path.join(game, TOOLS, f'{NAMES["EEP_FILE_PREFIX"]}uninstall.ps1'), moved)
    was = state(moved)
    pc.run(os.path.join(moved, os.path.basename(UNINSTALLER)), '/S', want=None)
    pc.check(state(moved) == was, f'the uninstaller in another folder: {install_test.difference(was, state(moved))}')
    pc.check('only works in the' in setup_log(box, 'Uninstall')[1], 'the uninstaller does not say why it stopped')

    listed = {'Steam': win(game), 'AoCSteam': win(aoc)}
    os.remove(f'{game}/WONLobby.cfg')
    os.makedirs(f'{game}/WONLobby.cfg/in the way')
    shutil.copy(install_test.SLEEP, f'{aoc}/{NAMES["EEP_LAUNCHER_EXE"]}')
    os.chmod(f'{aoc}/{NAMES["EEP_LAUNCHER_EXE"]}', 0o755)
    with subprocess.Popen([f'{aoc}/{NAMES["EEP_LAUNCHER_EXE"]}', '300']) as p:
        for folder in (game, aoc):
            pc.run(os.path.join(folder, UNINSTALLER), '/S', want=None)
            pc.check(os.path.exists(os.path.join(folder, UNINSTALLER)), f'{folder}: a failed uninstall deleted the uninstaller')
            pc.check('was not removed' in setup_log(box, 'Uninstall')[1], f'{folder}: the log does not say it failed')
        pc.check(pc.apps() == listed, f'a failed uninstall: the entries in Apps are {pc.apps()}')
        p.kill()
    shutil.rmtree(f'{game}/WONLobby.cfg')
    for folder in (game, aoc):
        pc.run(os.path.join(folder, UNINSTALLER), '/S', want=None)
        pc.check(state(folder) == before[folder], f'{folder} after the second try: {install_test.difference(before[folder], state(folder))}\n{pc.said()}')
    pc.check(not pc.apps(), f'still in Apps: {pc.apps()}')


def real(work, test):
    with Box(os.path.join(work, test.__name__)) as box:
        pc = RealPc(box)
        test(box, pc)
    what = test.__doc__.split('. ')[0].replace('\n    ', ' ')
    print(f'{"FAIL" if pc.bad else "ok  "} Setup for real: {what}')
    return [f'Setup for real, {test.__name__}: {x}' for x in pc.bad]


def pages(work):
    bad = []
    with Box(os.path.join(work, 'pages'), '1024x768') as box:
        box.start(SETUP)
        first = box.settled(os.path.join(OUT, 'setup-1.png'))
        titles = box.windows()
        box.key('alt+n')
        second = box.settled(os.path.join(OUT, 'setup-2.png'), unlike=first)
        want = f'{NAMES["EEP_TITLE"]} {NAMES["EEP_VERSION"]}'
        if want not in titles:
            bad.append(f'Setup\'s title bar does not say "{want}": {[x.strip() for x in titles.splitlines() if "Setup" in x]}')
        for n, pixels in enumerate((first, second), 1):
            if len({pixels[i:i + 3] for i in range(0, len(pixels), 3)}) < 50:
                bad.append(f'page {n} of Setup is blank')
        if first == second:
            bad.append('Setup did not go to its second page')
    print(f'{"FAIL" if bad else "ok  "} Setup\'s first two pages')
    return bad


def refusal(work):
    """Setup's own window: Install on a folder with Re-Vision shows why not, goes back to the page and changes nothing"""
    with Box(os.path.join(work, 'refusal'), '1024x768') as box:
        top = os.path.join(box.work, STEAM_GAME)
        folder = os.path.join(top, 'Empire Earth')
        make_game(folder, 'revision-backup')
        box.reg(UNINSTALL + r'\Steam App 254760', 'InstallLocation', 'Z:' + top.replace('/', '\\'), view=64)
        before = state(folder)
        box.start(SETUP)
        seen = [box.settled(os.path.join(box.work, 'first.png'))]
        for key, shot in (('alt+n', 'page'), ('alt+i', 'message'), ('Return', 'after')):
            box.key(key)
            seen.append(box.settled(os.path.join(box.work, shot + '.png'), unlike=seen[-1]))
        shutil.copy(os.path.join(box.work, 'message.png'), os.path.join(OUT, 'setup-refusal.png'))
        _, page, message, after = seen
        good = state(folder) == before and message != page and after == page
    print(f'{"ok  " if good else "FAIL"} Setup\'s window refuses a folder with Re-Vision')
    return [] if good else ['Setup\'s window on a folder with Re-Vision: no message, or it went on: see build/smoke/setup-refusal.png']


def main():
    for p in (SETUP, PKG):
        if not os.path.exists(p):
            sys.exit(f'setup-check: {p} is missing')
    with open(SETUP, 'rb') as f:
        version = 'FileVersion\0'.encode('utf-16-le') + b'\0*' + re.escape(NAMES['EEP_VERSION'].encode('utf-16-le'))
        if not re.search(version, f.read()):
            sys.exit(f'setup-check: the version of Setup is not {NAMES["EEP_VERSION"]}')
    work = os.path.join(ROOT, 'build', 'scratch', 'setup')
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(OUT, exist_ok=True)
    install_test.Pc.stand_in = install_test.stand_in(os.path.join(work, 'stand-in'))
    source = os.path.join(work, 'stand-in', 'powershell.c')
    with open(source, 'w', encoding='utf-8') as f:
        f.write(POWERSHELL)
    subprocess.run(['i686-w64-mingw32-gcc', '-O1', '-o', source[:-2] + '.exe', source, '-lshell32'], check=True)
    cases = [('Re-Vision in the Steam copy', {'steam': 'revision-backup'}, ['/S'], 2),
             ('one clean copy and one with Re-Vision', {'steam': 'clean', 'neoee': 'revision-dll'}, ['/S'], 2),
             ('the tools folder in one of two copies', {'steam': 'clean', 'neoee': 'revision-tools'}, ['/S'], 2),
             ('Re-Vision in The Art of Conquest only', {'steam': 'clean', 'aoc': 'revision-dll'}, ['/S'], 2),
             ('a clean Steam copy', {'steam': 'clean'}, ['/S', '/CHECK'], 0),
             ('a clean copy in a second Steam library', {'library': 'clean'}, ['/S', '/CHECK'], 0),
             ('no game at all', {}, ['/S'], 3)]
    bad = setup_source() + broken_lists(work)               # it measures time: before the others start
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        jobs = [pool.submit(pages, work), pool.submit(refusal, work), pool.submit(scripts, work),
                pool.submit(real, work, steam_and_gog), pool.submit(real, work, failures)] + [pool.submit(silent, work, *c) for c in cases]
        bad += [line for j in jobs for line in j.result()]
    if bad:
        print('\n'.join(bad))
        sys.exit(f'setup-check: FAILED ({len(bad)})')
    print('setup-check: ok')


if __name__ == '__main__':
    main()
