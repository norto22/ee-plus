"""make setup-check: Setup and the install scripts refuse a folder with Empire Earth Re-Vision, and change nothing.

Setup runs in Wine, the PowerShell scripts in PowerShell 7, on made-up game folders. Screenshots of Setup's
first two pages go to build/smoke/."""
import concurrent.futures
import hashlib
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [HERE, os.path.join(ROOT, 'src')]
from product import NAMES  # noqa: E402
from winebox import Box  # noqa: E402

OUT = os.path.join(ROOT, 'build', 'smoke')
PKG = os.path.join(ROOT, 'build', 'package-test', NAMES['EEP_TOOLS_DIR'])
SETUP = os.path.join(ROOT, 'build', 'package-test', 'EE Plus Test Setup.exe')        # made from made-up data: never the one in build/
UNINSTALL = r'HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall'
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


def setup_log(box):
    for d, _, fs in os.walk(os.path.join(box.env['WINEPREFIX'], 'drive_c')):
        for x in fs:
            if x == NAMES['EEP_FILE_NAME'] + ' Setup.log':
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
                folders[edition] = os.path.join(box.work, 'steam games', 'Empire Earth - The Art of Conquest')
                make_game(folders[edition], kind)
                continue
            top = os.path.join(box.work, edition + ' games')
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
        top = os.path.join(box.work, 'steam games')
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
    cases = [('Re-Vision in the Steam copy', {'steam': 'revision-backup'}, ['/S'], 2),
             ('one clean copy and one with Re-Vision', {'steam': 'clean', 'neoee': 'revision-dll'}, ['/S'], 2),
             ('the tools folder in one of two copies', {'steam': 'clean', 'neoee': 'revision-tools'}, ['/S'], 2),
             ('Re-Vision in The Art of Conquest only', {'steam': 'clean', 'aoc': 'revision-dll'}, ['/S'], 2),
             ('a clean Steam copy', {'steam': 'clean'}, ['/S', '/CHECK'], 0),
             ('a clean copy in a second Steam library', {'library': 'clean'}, ['/S', '/CHECK'], 0),
             ('no game at all', {}, ['/S'], 3)]
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        jobs = [pool.submit(pages, work), pool.submit(refusal, work), pool.submit(scripts, work)] + [pool.submit(silent, work, *c) for c in cases]
        bad = [line for j in jobs for line in j.result()]
    if bad:
        print('\n'.join(bad))
        sys.exit(f'setup-check: FAILED ({len(bad)})')
    print('setup-check: ok')


if __name__ == '__main__':
    main()
