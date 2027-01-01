"""make setup-check: Setup and the install scripts refuse a folder with Empire Earth Re-Vision, and change nothing;
Setup installs, updates and removes for real.

Setup runs in Wine, the PowerShell scripts in PowerShell 7, on made-up game folders (setup_real.py has what installs,
updates and removes for real). Screenshots of Setup's first two pages go to build/smoke/."""
import concurrent.futures
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [HERE, os.path.join(ROOT, 'src')]
import install_pc  # noqa: E402
from product import NAMES  # noqa: E402
from setup_real import PKG, SETUP, STEAM_GAME, UNINSTALL, failures, make_powershell, one_game, real, setup_log, state, steam_and_gog, taken, win  # noqa: E402
from winebox import Box  # noqa: E402

OUT = os.path.join(ROOT, 'build', 'smoke')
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
    """what Wine does not show: Windows looks for a bare program name next to Setup first, and whatever Setup starts
    itself has its administrator rights. 3.13.2: nor does the launcher do again what Defender took it away for"""
    with open(os.path.join(ROOT, 'src', 'setup', 'setup.nsi'), encoding='utf-8') as f:
        code = [line for line in f if not line.lstrip().startswith(';')]
    bad = [f'setup.nsi starts PowerShell without its full path: {line.strip()[:90]}' for line in code
           if re.search(r'powershell\.exe', re.sub(r'"\$SYSDIR\\WindowsPowerShell\\v1\.0\\powershell\.exe"', '', line), re.I)]
    bad += [f'setup.nsi starts a program with administrator rights: {line.strip()[:90]}' for line in code if re.search(r'\bExec(Wait|Shell\w*)?\b', line)]
    if not any('powershell.exe' in line for line in code) or not any('open.ps1' in line for line in code):
        bad.append('setup.nsi: nothing was checked, the patterns in setup_check.py no longer match')
    with open(os.path.join(ROOT, 'build', NAMES['EEP_LAUNCHER_EXE']), 'rb') as f:
        launcher = f.read()
    for what in ('CreateProcessWithTokenW', 'CreateProcessAsUserW', 'DuplicateTokenEx', 'cmd.exe', 'icacls', 'powershell'):
        if what.encode() in launcher or what.encode('utf-16-le') in launcher:
            bad.append(f'the launcher has "{what}" in it: it does not take another program\'s rights or start a command window')
    if b'GetNamedSecurityInfoW' not in launcher:
        bad.append('the launcher does not give the rights to save its settings')
    print(f'{"FAIL" if bad else "ok  "} Setup starts PowerShell by its full path and no other program; the launcher borrows no rights')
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
            install_pc.write(os.path.join(steam, 'steamapps', 'libraryfolders.vdf'), data)
            code, took = search()
            took -= start
            said = setup_log(box)[1]
            good = code == (0 if there else 3) and (win(game) in said) == there and took < 10
            print(f'{"ok  " if good else "FAIL"} Steam library list, {what}: exit code {code}, searched {took:.1f} s')
            bad += [] if good else [f'Steam library list, {what}: exit code {code}, searched {took:.1f} s, log "{said}"']
    return bad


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


def same_page(a, b):
    """but for the focus outline of a button, which Wine does not always draw alike"""
    return len(a) == len(b) and sum(a[i:i + 3] != b[i:i + 3] for i in range(0, len(a), 3)) < 100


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
        good = state(folder) == before and message != page and same_page(after, page)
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
    make_powershell(os.path.join(work, 'stand-in'))
    cases = [('Re-Vision in the Steam copy', {'steam': 'revision-backup'}, ['/S'], 2),
             ('one clean copy and one with Re-Vision', {'steam': 'clean', 'neoee': 'revision-dll'}, ['/S'], 2),
             ('the tools folder in one of two copies', {'steam': 'clean', 'neoee': 'revision-tools'}, ['/S'], 2),
             ('Re-Vision in The Art of Conquest only', {'steam': 'clean', 'aoc': 'revision-dll'}, ['/S'], 2),
             ('a clean Steam copy', {'steam': 'clean'}, ['/S', '/CHECK'], 0),
             ('a clean copy in a second Steam library', {'library': 'clean'}, ['/S', '/CHECK'], 0),
             ('no game at all', {}, ['/S'], 3)]
    only = sys.argv[1:]                                     # names of tests for real, to try one alone
    tests = {t.__name__: t for t in (steam_and_gog, failures, one_game, taken)}
    if set(only) - set(tests):
        sys.exit(f'setup-check: no test "{" ".join(set(only) - set(tests))}", there are: {" ".join(tests)}')
    alone = [t for name, t in tests.items() if not only or name in only]
    bad = [] if only else setup_source() + broken_lists(work)           # it measures time: before the others start
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        jobs = [pool.submit(real, work, t) for t in alone]
        if not only:
            jobs += [pool.submit(f, work) for f in (pages, refusal, scripts)] + [pool.submit(silent, work, *c) for c in cases]
        bad += [line for j in jobs for line in j.result()]
    if bad:
        print('\n'.join(bad))
        sys.exit(f'setup-check: FAILED ({len(bad)})')
    print('setup-check: ok')


if __name__ == '__main__':
    main()
