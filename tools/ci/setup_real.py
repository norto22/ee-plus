"""The real Setup on a made-up Windows, for setup_check.py: it installs, updates and removes for real.

Wine has no PowerShell: a small program of that name (POWERSHELL below) hands each script to PowerShell 7, with
install_pc.py's stand-ins for what only Windows has."""
import hashlib
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [HERE, os.path.join(ROOT, 'src')]
import install_pc  # noqa: E402
from product import NAMES  # noqa: E402
from winebox import Box  # noqa: E402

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
    if (fclose(f)) return 95;                                         /* the disk is full */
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
while [ ${#a[@]} -gt 0 ] && [ "${a[0]}" != -File ]; do a=("${a[@]:1}"); done
# an antivirus: $STANDIN_TAKE goes before or after the script whose name ends like this
name=$(basename "${a[1]}" .ps1)
[ "$STANDIN_WHEN" != "before ${name#*_}" ] || rm -f "$(dirname "${a[1]}")/$STANDIN_TAKE"
# the list of folders has paths too
if [[ ${a[1]} == *_all.ps1 ]] && iconv -f UTF-16 -t UTF-8 "${a[3]}" > "$1.jobs" 2>/dev/null; then
    sed -i "s#C:#$WINEPREFIX/drive_c#g; s#Z:##g; s#\\\\#/#g" "$1.jobs" && cat "$1.jobs" > "${a[3]}"
fi
env -u LD_PRELOAD -u TEMP -u TMP HOME=/root LOCALAPPDATA="$STANDIN_WINDOWS/AppData" STANDIN_ADMIN=1 STANDIN_REGISTRY="$STANDIN_WINDOWS/registry.txt" STANDIN_FOLDERS="$STANDIN_WINDOWS" \
    pwsh -NoProfile -NonInteractive -File "$STANDIN" "${a[@]:1}" < /dev/null > "$1.out" 2>&1
code=$?
[ "$STANDIN_WHEN" != "after ${name#*_}" ] || rm -f "$STANDIN_TAKE"
echo $code > "$1.new"
mv "$1.new" "$1.exit"
'''


def state(folder):
    out = {}
    for d, ds, fs in os.walk(folder):
        out.update({os.path.relpath(os.path.join(d, x), folder): 'folder' for x in ds})
        for x in fs:
            with open(os.path.join(d, x), 'rb') as f:
                out[os.path.relpath(os.path.join(d, x), folder)] = hashlib.sha256(f.read()).hexdigest()
    return out


def setup_log(box, name='Setup'):
    for d, _, fs in os.walk(os.path.join(box.env['WINEPREFIX'], 'drive_c')):
        for x in fs:
            if x == f'{NAMES["EEP_FILE_NAME"]} {name}.log':
                with open(os.path.join(d, x), encoding='utf-16') as f:
                    return os.path.join(d, x), f.read().strip()
    return None, ''


def make_powershell(folder):
    """compile the stand-ins into the folder; RealPc puts them into its Windows"""
    install_pc.Pc.stand_in = install_pc.stand_in(folder)
    source = os.path.join(folder, 'powershell.c')
    with open(source, 'w', encoding='utf-8') as f:
        f.write(POWERSHELL)
    subprocess.run(['i686-w64-mingw32-gcc', '-O1', '-o', source[:-2] + '.exe', source, '-lshell32'], check=True)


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
            f.write(f'{install_pc.GAME_KEY}\tRasterizer Name\tString Direct3D\n')
        with open(os.path.join(self.calls, 'run.sh'), 'w', encoding='utf-8') as f:
            f.write(RUN)
        box.env.update(STANDIN_CALLS=win(self.calls), STANDIN=install_pc.Pc.stand_in, STANDIN_WINDOWS=self.windows)
        there = os.path.join(box.env['WINEPREFIX'], 'drive_c', 'windows', 'system32', 'WindowsPowerShell', 'v1.0')
        os.makedirs(there, exist_ok=True)
        if os.path.lexists(os.path.join(there, 'powershell.exe')):
            os.remove(os.path.join(there, 'powershell.exe'))
        shutil.copy(os.path.join(os.path.dirname(install_pc.Pc.stand_in), 'powershell.exe'), there)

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
        return '\n'.join(f'[exit code {install_pc.read(f[:-4] + ".exit").decode().strip()}] ' + install_pc.read(f).decode(errors='replace')[-900:] for f in out[-2:]) or '(no script ran)'

    def apps(self):
        """{suffix: install folder} of EE+'s entries in Windows Settings > Apps"""
        out = {}
        for suffix in ('', 'Steam', 'NeoEE', 'AoC', 'AoCSteam', 'AoCNeoEE', 'OneGame'):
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
    install_pc.make_game(steam)
    install_pc.make_game(gog)
    install_pc.make_aoc(aoc, install_pc.AOC_STEAM)
    before = {f: state(f) for f in folders}
    box.reg(UNINSTALL + r'\Steam App 254760', 'InstallLocation', win(os.path.dirname(steam)), view=64)
    box.reg(r'HKLM\SOFTWARE\GOG.com\Games\1', 'gameName', 'Empire Earth Gold')
    box.reg(r'HKLM\SOFTWARE\GOG.com\Games\1', 'path', win(gog))
    box.reg('HKLM\\' + APPS, 'InstallLocation', win(steam))               # before 3.11.0 Steam's copy had the entry without a suffix
    # a program of that name next to Setup must not run (it would have administrator rights)
    downloads = os.path.join(box.work, 'Downloads')
    os.makedirs(downloads)
    shutil.copy(SETUP, os.path.join(downloads, 'Setup.exe'))
    shutil.copy(os.path.join(os.path.dirname(install_pc.Pc.stand_in), 'powershell.exe'), downloads)

    pc.run(os.path.join(downloads, 'Setup.exe'), '/S')
    want = {'': win(gog), 'Steam': win(steam), 'AoCSteam': win(aoc)}
    pc.check(pc.apps() == want, f'the entries in Apps are {pc.apps()}, wanted {want}')
    ran = {install_pc.read(os.path.join(pc.calls, f)).decode().split('\n')[0].lower() for f in os.listdir(pc.calls) if '.' not in f}
    pc.check(ran == {'c:\\windows\\system32\\windowspowershell\\v1.0\\powershell.exe'}, f'the PowerShell that ran: {ran}')
    listed = {k: v for k, v in state(os.path.join(PKG, 'files')).items() if v != 'folder' and not k.startswith(('Data/db/', NAMES['EEP_INI']))}
    for game in (steam, gog):
        have = state(game)
        pc.check(not [k for k, v in listed.items() if have.get(k) != v], f'{game}: not all files of the package are there')
        pc.check(install_pc.read(f'{game}/Empire Earth.exe') == install_pc.make_exe(patched=True, big=True), f'{game}: the exe is not patched')
        pc.check(os.path.exists(os.path.join(game, UNINSTALLER)), f'{game}: no uninstaller')
    now = values(pc)
    pc.check(now.get((install_pc.GAME_KEY, 'Rasterizer Name')) == f'String {NAMES["EEP_RENDERER_NAME"]}', 'the renderer is not chosen')
    pc.check(now.get((install_pc.AOC_STEAM, 'Rasterizer Name')) == f'String {NAMES["EEP_RENDERER_NAME"]}' and not [k for k in now if k[0] == install_pc.AOC_GOG],
             "Steam's The Art of Conquest: the renderer is not chosen under the key its program names, and only there")
    pc.check({k[1]: v for k, v in now.items() if k[0] == install_pc.MACHINE + r'\Copies'} ==
             {'EE': f'String {gog}', 'Steam': f'String {steam}', 'SteamAoC': f'String {aoc}'}, 'the copies are not listed for the launcher')

    # an update of both keeps each one's own sizes; then one goes, and the other must not change
    for game, hud in ((steam, b'115'), (gog, b'130')):
        install_pc.write(f'{game}/{NAMES["EEP_BACKUP_DIR"]}/hudsize.txt', hud + b'\r\n')
    pc.run(SETUP, '/S')
    pc.check(pc.apps() == want, f'after an update the entries in Apps are {pc.apps()}')
    for game, hud in ((steam, b'115'), (gog, b'130')):
        pc.check(install_pc.read(f'{game}/{NAMES["EEP_BACKUP_DIR"]}/hudsize.txt').strip() == hud, f'{game}: the update changed its HUD size')
    other = state(steam)
    pc.run(os.path.join(gog, UNINSTALLER), '/S', want=None)
    pc.check(state(gog) == before[gog], f'GOG\'s copy after its uninstall: {install_pc.difference(before[gog], state(gog))}\n{pc.said()}')
    pc.check(state(steam) == other, f'removing GOG\'s copy changed Steam\'s: {install_pc.difference(other, state(steam))}')
    pc.check(pc.apps() == {'Steam': win(steam), 'AoCSteam': win(aoc)}, f'the entries in Apps are {pc.apps()} without GOG\'s copy')
    for game in (steam, aoc):
        pc.run(os.path.join(game, UNINSTALLER), '/S', want=None)
        pc.check(state(game) == before[game], f'{game} after its uninstall: {install_pc.difference(before[game], state(game))}\n{pc.said()}')
    pc.check(not pc.apps(), f'still in Apps: {pc.apps()}')


def values(pc):
    with open(os.path.join(pc.windows, 'registry.txt'), encoding='utf-8') as f:
        return {tuple(x[:2]): x[2] for x in (line.rstrip('\n').split('\t', 2) for line in f) if len(x) == 3}


def failures(box, pc):
    """A9, A33: a script that fails: the uninstaller and the Apps entry stay, and the second try works. A12: the
    uninstaller does nothing in a folder that is not its own"""
    game = os.path.join(box.work, STEAM_GAME, 'Empire Earth')
    aoc = os.path.join(box.work, STEAM_GAME, 'Empire Earth - The Art of Conquest')
    install_pc.make_game(game)
    install_pc.write(os.path.join(aoc, 'EE-AOC.exe'), b'MZ made up')
    before = {f: state(f) for f in (game, aoc)}
    box.reg(UNINSTALL + r'\Steam App 254760', 'InstallLocation', win(os.path.dirname(game)), view=64)
    blocks = f'{game}/{NAMES["EEP_DIR"]}/repair'
    os.makedirs(f'{blocks}/{NAMES["EEP_DLL"]}/in the way')
    pc.run(SETUP, '/S', want=4)
    pc.check('Steam' in pc.apps() and os.path.exists(os.path.join(game, UNINSTALLER)), 'an install that stopped half-way cannot be removed: no uninstaller or Apps entry')
    shutil.rmtree(blocks)
    pc.run(SETUP, '/S')

    moved = os.path.join(box.work, 'Desktop')                               # #77: moved to another folder
    install_pc.write(os.path.join(moved, 'letter.txt'), b'mine')
    shutil.copy(os.path.join(game, UNINSTALLER), moved)
    shutil.copy(os.path.join(game, TOOLS, f'{NAMES["EEP_FILE_PREFIX"]}uninstall.ps1'), moved)
    was = state(moved)
    pc.run(os.path.join(moved, os.path.basename(UNINSTALLER)), '/S', want=None)
    pc.check(state(moved) == was, f'the uninstaller in another folder: {install_pc.difference(was, state(moved))}')
    pc.check('only works in the' in setup_log(box, 'Uninstall')[1], 'the uninstaller does not say why it stopped')

    listed = {'Steam': win(game), 'AoCSteam': win(aoc)}
    os.remove(f'{game}/WONLobby.cfg')
    os.makedirs(f'{game}/WONLobby.cfg/in the way')
    shutil.copy(install_pc.SLEEP, f'{aoc}/{NAMES["EEP_LAUNCHER_EXE"]}')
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
        pc.check(state(folder) == before[folder], f'{folder} after the second try: {install_pc.difference(before[folder], state(folder))}\n{pc.said()}')
    pc.check(not pc.apps(), f'still in Apps: {pc.apps()}')


def taken(box, pc):
    """3.13.2: an antivirus takes a program away while Setup runs: it says which one and not that EE+ is installed, and
    running it again makes everything whole"""
    steam, aoc = (os.path.join(box.work, STEAM_GAME, x) for x in ('Empire Earth', 'Empire Earth - The Art of Conquest'))
    install_pc.make_game(steam)
    install_pc.make_aoc(aoc, install_pc.AOC_STEAM)
    box.reg(UNINSTALL + r'\Steam App 254760', 'InstallLocation', win(os.path.dirname(steam)), view=64)
    launcher, dll = NAMES['EEP_LAUNCHER_EXE'], NAMES['EEP_DLL']

    def install(when, what, want, *words, setup=SETUP):
        box.env.update(STANDIN_WHEN=when, STANDIN_TAKE=what)
        pc.run(setup, '/S', want=want)
        said = setup_log(box)[1]
        pc.check(all(w in said for w in words), f'{what} taken {when}: the log says "{said}"')
        if want:
            pc.check('Installed (' not in said, f'{what} taken {when}: the log says it is installed')

    before = {f: state(f) for f in (steam, aoc)}
    for n, program in enumerate((launcher, dll)):                       # nothing is changed then
        # taken while Setup unpacks it: a Setup that does not have it
        pkg, setup = os.path.join(box.work, f'pkg{n}'), os.path.join(box.work, f'without{n}.exe')
        shutil.copytree(PKG, pkg)
        os.remove(os.path.join(pkg, 'files', program))
        made = subprocess.run(['make', '-s', 'setup', f'PKG={pkg}', f'SETUP={os.path.relpath(setup, install_pc.ROOT)}'], cwd=install_pc.ROOT, check=False, capture_output=True, text=True)
        pc.check(made.returncode == 0, f'no Setup without {program}: {made.stdout[-400:]}{made.stderr[-400:]}')
        install('', '', 5, program, 'Nothing was changed', 'antivirus', setup=setup)
        for f in (steam, aoc):
            pc.check(state(f) == before[f], f'{program} was taken while unpacking, and yet: {install_pc.difference(before[f], state(f))}')
    pc.check(not pc.apps(), f'... and there is an entry in Apps: {pc.apps()}')

    # taken between Setup's look and the scripts: nothing is changed either
    install('before all', f'files/{launcher}', 5, launcher, 'not completely installed', 'antivirus', 'Do not turn the antivirus off')
    for f in (steam, aoc):
        pc.check(state(f) == before[f], f'the launcher was taken before the scripts ran, and yet: {install_pc.difference(before[f], state(f))}')
    pc.check(not pc.apps(), f'... and there is an entry in Apps: {pc.apps()}')

    install('', '', 0, 'Installed (')
    saved = {f'{steam}/Data/Saved Games/war.ees': b'saved', f'{steam}/{NAMES["EEP_BACKUP_DIR"]}/hudsize.txt': b'130\r\n'}
    for path, data in saved.items():
        install_pc.write(path, data)
    ini = f'{steam}/{NAMES["EEP_INI"]}'
    install_pc.write(ini, install_pc.read(ini).replace(b'OpenWithGame=1', b'OpenWithGame=0'))
    pc.check(b'OpenWithGame=0' in install_pc.read(ini), 'the settings file has no OpenWithGame=1 to change')
    kept = {k: v for k, v in state(f'{steam}/{NAMES["EEP_BACKUP_DIR"]}').items() if k.startswith(('files', 'Empire Earth.exe', 'Language'))}

    install('after all', f'{steam}/{UNINSTALLER}', 5, 'Uninstall', 'not completely installed')
    for game, when in ((steam, 'after all'), (aoc, 'after all')):     # an update: the program is gone right after it was copied
        install(when, f'{game}/{launcher}', 5, launcher, 'not completely installed', 'antivirus')
        pc.check(not os.path.exists(f'{game}/{launcher}'), f'{game}: there is a launcher')
    links = [os.path.join(pc.windows, d, f'{NAMES["EEP_SHORTCUT"]}.lnk') for d in ('CommonDesktopDirectory', 'CommonPrograms')]
    for p in [x for x in links if os.path.exists(x)] + [f'{steam}/{launcher}']:    # and as Defender left it on 1 January 2027
        if os.path.exists(p):
            os.remove(p)
    install('', '', 0, 'Installed (')
    new = install_pc.read(os.path.join(PKG, 'files', launcher))
    for game in (steam, aoc):
        pc.check(os.path.exists(f'{game}/{launcher}') and install_pc.read(f'{game}/{launcher}') == new, f'{game}: the launcher is not back')
    pc.check(all(os.path.exists(x) for x in links), 'the shortcuts are not back')
    for path, data in saved.items():
        pc.check(install_pc.read(path).strip() == data.strip(), f'{path} was changed')
    pc.check(b'OpenWithGame=0' in install_pc.read(ini), 'the settings were not kept')
    now = state(f'{steam}/{NAMES["EEP_BACKUP_DIR"]}')
    pc.check(all(now.get(k) == v for k, v in kept.items()) and 'Empire Earth.exe' in kept, 'the saved original files were changed')


def one_game(box, pc):
    """A31: Setup makes the one game from both copies, renews it and removes it; a folder with other files is refused"""
    steam = os.path.join(box.work, STEAM_GAME, 'Empire Earth')
    aoc = os.path.join(box.work, STEAM_GAME, 'Empire Earth - The Art of Conquest')
    install_pc.make_game(steam)
    install_pc.make_aoc(aoc, install_pc.AOC_STEAM)
    for c in ('EETheGreeks', 'EETheBritish', 'EETheGermans', 'EETheFuture'):
        install_pc.write(f'{steam}/Data/Campaigns/{c}.ssa', c.encode())
    install_pc.write(f'{aoc}/Data/data.ssa', b'the add-on')
    box.reg(UNINSTALL + r'\Steam App 254760', 'InstallLocation', win(os.path.dirname(steam)), view=64)
    other = os.path.join(box.work, 'other')
    install_pc.write(os.path.join(other, 'letter.txt'), b'mine')
    pc.run(SETUP, '/S')
    before = {f: state(f) for f in (steam, aoc, other)}

    pc.run(SETUP, '/S', '/ONEGAME=' + win(other), want=4)
    pc.check(state(other) == before[other], f'a folder with other files: {install_pc.difference(before[other], state(other))}')
    pc.check('OneGame' not in pc.apps(), 'a refused folder has an entry in Apps')
    apps = pc.apps()
    game = os.path.join(box.work, 'game')                               # a game with EE+ has an uninstaller of its own
    install_pc.make_game(game)
    install_pc.write(os.path.join(game, UNINSTALLER), b"the game's own")
    was = state(game)
    pc.run(SETUP, '/S', '/ONEGAME=' + win(game), want=4)
    pc.check(state(game) == was, f'the folder of a game: {install_pc.difference(was, state(game))}')
    pc.check(pc.apps() == apps, f"the folder of a game was refused, and yet the entries in Apps are {pc.apps()}, before {apps}")
    pc.run(SETUP, '/S')                                                 # and the next one does not stumble over it

    one = os.path.join(box.work, 'Games', 'One')
    os.makedirs(os.path.dirname(one))                                   # the stand-in PowerShell needs it to read the path
    pc.run(SETUP, '/S', '/ONEGAME=' + win(one))
    made = 'EE-AOC.exe', 'Data/Campaigns/EETheGreeks.ssa', 'Data/data.ssa', NAMES['EEP_LAUNCHER_EXE'], UNINSTALLER
    missing = [x for x in made if not os.path.exists(os.path.join(one, x))]
    pc.check(not missing, f'the one game was made without {missing}\n{pc.said()}')
    pc.check(pc.apps().get('OneGame') == win(one), f'the entries in Apps are {pc.apps()}')
    install_pc.write(f'{one}/Data/Saved Games/war.ees', b'saved')
    if os.path.exists(f'{one}/Data/data.ssa'):
        os.remove(f'{one}/Data/data.ssa')
    pc.run(SETUP, '/S')                                                 # an update renews it, without the switch
    pc.check(os.path.exists(f'{one}/Data/data.ssa'), f'an update did not renew the one game\n{pc.said()}')
    pc.check(os.path.exists(f'{one}/EE-AOC.exe') and os.path.exists(f'{one}/{NAMES["EEP_LAUNCHER_EXE"]}'), 'after an update the one game has no program')
    for f in (steam, aoc):                                              # but for the install's own record, which every update writes
        now = {k: v for k, v in state(f).items() if not k.startswith(NAMES['EEP_BACKUP_DIR'])}
        was = {k: v for k, v in before[f].items() if not k.startswith(NAMES['EEP_BACKUP_DIR'])}
        pc.check(now == was, f'{f}: the one game changed it: {install_pc.difference(was, now)}')

    pc.run(os.path.join(one, UNINSTALLER), '/S', want=None)
    left = sorted(k for k, v in state(one).items() if v != 'folder')
    pc.check(left == ['Data/Saved Games/war.ees', NAMES['EEP_INI']], f'left after removing the one game: {left}\n{pc.said()}')
    pc.check('OneGame' not in pc.apps(), f'still in Apps: {pc.apps()}')


def real(work, test):
    with Box(os.path.join(work, test.__name__)) as box:
        pc = RealPc(box)
        test(box, pc)
    what = test.__doc__.split('. ')[0].replace('\n    ', ' ')
    print(f'{"FAIL" if pc.bad else "ok  "} Setup for real: {what}')
    return [f'Setup for real, {test.__name__}: {x}' for x in pc.bad]
