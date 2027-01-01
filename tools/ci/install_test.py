"""make install-test: the install scripts on made-up game folders: install, break off, repeat, uninstall.

The scripts of the made-up package (make package-test) run unchanged in PowerShell 7. What only Windows has - the
registry, shortcuts, icacls, the question "am I an administrator?", the launcher's --age-text and the download - is
answered by the stand-ins in install_pc.py; setup_check.py uses the same ones under the real Setup in Wine.
EEP_TEST_PKG names another package folder (to see these tests fail on scripts without the fixes)."""
import concurrent.futures
import os
import re
import shutil
import signal
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, 'src'))
from install_pc import (BACKUP, DIR, GAME_KEY, INI, LAUNCHER, MACHINE, NEO, NEO_KEY, PKG, Pc, REG, RENDERER, RULES, SLEEP, WORK, difference,  # noqa: E402
                        make_exe, read, stand_in, state, write, written_in_use)
from install_test_aoc import aoc_keys, aoc_old_key, art_of_conquest, one_half_way, one_made, one_refused  # noqa: E402
import package  # noqa: E402
from product import NAMES  # noqa: E402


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


def install_with_rules(pc, game, own=None):
    """an install of before 3.13.0 with the launcher's Engineer switch on: its rules file is in the game's data, and
    another mod's that was there (own) is saved"""
    now = pc.pkg
    if own:
        write(f'{game}/{RULES}', own)
        pc.pkg = old_package(pc, 'package with the rules', [f'files/{RULES}'])
    pc.install(game)
    pc.pkg = now
    shutil.copy(f'{game}/{DIR}/rules/dbtechtree.dat', f'{game}/{RULES}')


def rules_switch(pc):
    """3.13.0: the Engineer is chosen for each match, so an update takes the old switch's file out"""
    for name, own in (('plain', None), ('with a rules file', b"another mod's rules")):
        game = pc.folder(f'{name}/Empire Earth')
        install_with_rules(pc, game, own)
        pc.install(game)
        pc.check(read(f'{game}/{RULES}') == own if own else not os.path.exists(f'{game}/{RULES}'), f'{name}: the old Engineer rules are still there')
    pc.uninstall(game)
    pc.check(read(f'{game}/{RULES}') == own, "another mod's rules file is gone after the uninstall")


def newer_exe(pc):
    """A10: NeoEE's updater brought a newer exe, and an earlier version's Engineer rules are still there"""
    for name, neo, own in (('neo', True, False), ('neo with a rules file', True, True), ('gog', False, False)):
        game = pc.folder(f'{name}/Empire Earth', neo)
        text = (NEO if neo else b'') + b'the second version'
        install_with_rules(pc, game, own and b"another mod's rules")
        write(f'{game}/Empire Earth.exe', make_exe(text, patched=not neo, big=True))           # as the launcher patches it
        pc.uninstall(game)
        pc.check(read(f'{game}/Empire Earth.exe') == make_exe(text), f'{name}: not the newer exe with the patches undone')
        left = f'{game}/{RULES}'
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
    ini = read(f'{game}/{INI}')
    pc.check(b'AgeNotEpoch=1' in ini, 'the settings file has no AgeNotEpoch=1')
    write(f'{game}/{INI}', ini.replace(b'AgeNotEpoch=1', b'AgeNotEpoch=0'))
    pc.set(GAME_KEY, 'Game Window Width', 'DWord 3840')                         # chosen in the launcher, which did not save it
    pc.set(GAME_KEY, 'Game Window Height', 'DWord 2160')
    pc.run('install', game, '-SkipDgVoodoo', '-HudSize', '130')                 # as Setup does it: no screen size
    pc.check(b'AgeNotEpoch=0' in read(f'{game}/{INI}'), 'a setting was lost')
    pc.check(read(f'{game}/{BACKUP}/screen.txt').strip() == b'3840x2160', 'the screen size chosen in the launcher was lost (#64)')
    pc.uninstall(game)
    pc.same(game, before, 'uninstalled after an update from 3.10.0')


def shipped_now(rel):
    """is a file of the 3.11.0 package still made and put into the package by this version? Said from the package list and
    the tools that make the pictures, not from the installer's clean-up rule"""
    if not any(package.fnmatch.fnmatchcase(rel, p) and package.family(rel) == package.family(p) for _, p in package.manifest()):
        return False
    name = os.path.basename(rel)
    if rel.startswith('files-hd/'):                        # src/hdtex.py leaves these families alone
        with open(os.path.join(ROOT, 'src', 'hdtex.py'), encoding='utf-8') as f:
            skip = re.search(r"^SKIP_RE = re\.compile\((.*?)\)\n", f.read(), re.S | re.M)[1]
        return not re.match(''.join(re.findall(r"r'([^']*)'", skip)), name.lower())
    if rel.startswith('files/Data/Textures/'):              # src/build_mod.py's and src/art.py's
        return name.startswith((NAMES['EEP_TEX_PREFIX'], NAMES['EEP_TEX_WIDE_PREFIX'], 'ingamebackground_0'))
    return True


def old_package(pc, name, files):
    """this package with these files of an earlier one in it"""
    pkg = os.path.join(pc.work, name)
    shutil.copytree(PKG, pkg)
    for rel in files:
        if not os.path.exists(f'{pkg}/{rel}'):
            write(f'{pkg}/{rel}', b'of an earlier version')
    return pkg


def all_folders(pc):
    """3.13.2: one PowerShell installs into every folder; one that fails does not stop the others, and can be tried again alone"""
    first, second = pc.folder("one's folder/Empire Earth"), pc.folder('two/Empire Earth')
    jobs = os.path.join(pc.work, 'jobs.txt')
    blocks = f'{first}/{DIR}/repair/{NAMES["EEP_DLL"]}/in the way'
    os.makedirs(blocks)
    with open(jobs, 'w', encoding='utf-16', newline='\r\n') as f:
        f.write(f'Steam|install|GameDir={first}|HudSize=130|Screen=1920x1080|NoHD\nGOG|install|GameDir={second}|HudSize=100|SkipDgVoodoo\nno|install\n')

    def run(*args):
        p = subprocess.run(['pwsh', '-NoProfile', '-NonInteractive', '-File', Pc.stand_in, os.path.join(pc.pkg, f'{NAMES["EEP_FILE_PREFIX"]}all.ps1'), '-Jobs', jobs, *args],
                           env=pc.env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, check=False, timeout=300)
        pc.check(p.returncode == 0, f'all.ps1: exit code {p.returncode}: {p.stdout[-600:]}')
        return dict(x.split('=') for x in read(f'{jobs}.ini').decode().split() if '=' in x)
    codes = run()
    pc.check(codes.get('Steam') == '1' and codes.get('GOG') == '0' and codes.get('no') not in (None, '0'), f'the exit codes are {codes}')
    pc.check(os.path.exists(f'{second}/{NAMES["EEP_LAUNCHER_EXE"]}') and read(f'{second}/{BACKUP}/hudsize.txt').strip() == b'100', 'the second folder did not get its install')
    shutil.rmtree(os.path.dirname(blocks))
    was = state(second)
    again = run('-Only', 'Steam')
    pc.check(again == {**codes, 'Steam': '0'}, f'after the second try the codes are {again}, before {codes}')
    pc.check(read(f'{first}/{BACKUP}/hudsize.txt').strip() == b'130' and os.path.exists(f'{first}/{NAMES["EEP_LAUNCHER_EXE"]}'), 'the second try did not install')
    pc.same(second, was, 'the other folder during the second try')

    # an antivirus that blocks a copy, or takes a program from the package meanwhile, is told from other errors
    pc.pkg = old_package(pc, 'package blocked', [])
    prefix = NAMES['EEP_FILE_PREFIX']
    param = b'param([string]$GameDir)\n'
    write(f'{pc.pkg}/{prefix}blocked.ps1', param + b"throw [IO.IOException]::new('the file contains a virus', -2147024671)\n")
    write(f'{pc.pkg}/{prefix}broken.ps1', param + b"throw 'something else'\n")
    write(f'{pc.pkg}/{prefix}gone.ps1', param + f"Remove-Item -LiteralPath (Join-Path $PSScriptRoot 'files/{NAMES['EEP_LAUNCHER_EXE']}')\nthrow 'not there'\n".encode())
    with open(jobs, 'w', encoding='utf-16') as f:
        f.write(''.join(f'{x}|{x}|GameDir={second}\n' for x in ('blocked', 'broken', 'gone')))
    codes = run()
    pc.check(codes == {'blocked': '9', 'broken': '1', 'gone': '9'}, f'with an antivirus the exit codes are {codes}')


def program_taken(pc):
    """3.13.2: an antivirus takes one of EE+'s programs: from the package, then nothing is changed; from the game's folder
    right after it was copied, then the install stops there and says so, and does not start what is left"""
    launcher = NAMES['EEP_LAUNCHER_EXE']
    game = pc.folder('taken/Empire Earth')
    before = state(game)
    pc.pkg = old_package(pc, 'package without', [])
    for what in ('missing', 'another one'):
        os.remove(f'{pc.pkg}/files/{launcher}')
        if what == 'another one':
            write(f'{pc.pkg}/files/{launcher}', b'MZ an older launcher')
        said = pc.run('install', game, '-HudSize', '130', want=8)
        pc.same(game, before, f'the launcher in the package is {what}')
        pc.check(launcher in said and 'antivirus' in said, f'{what}: it does not say which program is gone and why: {said[-400:]}')
        write(f'{pc.pkg}/files/{launcher}', read(f'{PKG}/files/{launcher}'))
    pc.pkg = PKG
    done = threading.Event()

    def antivirus():
        while not done.is_set():
            if os.path.exists(f'{game}/{launcher}'):
                os.remove(f'{game}/{launcher}')
            time.sleep(0.0005)
    watch = threading.Thread(target=antivirus)
    watch.start()
    said = pc.run('install', game, '-HudSize', '130', want=9)
    done.set()
    watch.join()
    pc.check(launcher in said and 'not completely installed' in said, f'taken from the game: {said[-400:]}')
    pc.run('install', game, '-HudSize', '130')
    pc.check(read(f'{game}/{launcher}') == read(f'{PKG}/files/{launcher}'), 'the next install does not bring the launcher back')


def from_3110(pc):
    """A39: an update from the real 3.11.0 file list, and one from a 3.12.0 that left the old frames behind: every file is
    either shipped now or gone, and what the player had in its place comes back"""
    with open(os.path.join(ROOT, 'tests', 'fixtures', 'package-3.11.0.txt'), encoding='utf-8') as f:
        then = f.read().splitlines()
    pc.check(len(then) > 3000, f'the list of 3.11.0 has {len(then)} files')
    now = [r for r in then if shipped_now(r)]
    frames = [f'files/Data/Textures/eegeneric{n}.sst' for n in ('back', 'back_gold', 'button', 'button2', 'button_gold')]
    pc.check(set(frames) <= set(then) - set(now), 'the old frames are not in the list, or count as shipped')
    newer = old_package(pc, 'package of now', now)
    # what 3.12.0's rule left behind: the old frames, and the match screen's pictures of 3.11.0 and before
    kept = frames + [r for r in then if r.startswith('files/Data/Textures/eep_')]
    for version, files in (('3.11.0', then), ('3.12.0', now + kept)):
        game = pc.folder(f'{version}/Empire Earth')
        own = ['Data/WONLobby Resources/_LobbySkin.cfg', 'Data/Textures/uicontrols.sst', 'Data/Textures/eegenericback.sst']
        write(f'{game}/{own[2]}', b"the player's own frame")
        before = state(game)
        mine = {f: read(f'{game}/{f}') for f in own}
        pc.pkg = old_package(pc, f'package of {version}', files)
        pc.install(game)
        pc.check(os.path.exists(f'{game}/{frames[1].partition("/")[2]}'), f'{version}: the old look was not installed')
        pc.pkg = newer
        pc.install(game)
        with open(f'{game}/{BACKUP}/manifest.txt', encoding='utf-8') as f:
            listed = set(f.read().replace('\\', '/').splitlines())
        there = set(state(game))
        left = [r for r in files if r not in now and r.partition('/')[2] in there and r.partition('/')[2] not in own]
        pc.check(not left, f'{version}: {len(left)} files are neither shipped now nor taken out: {left[:8]}')
        pc.check(all(r.partition('/')[2] in there for r in now), f'{version}: files of this version are missing')
        for f in own:
            if f'files/{f}' not in now:
                pc.check(read(f'{game}/{f}') == mine[f], f"{version}: {f} is not the player's own")
        pc.check(not [r for r in frames if r.partition('/')[2] in listed and r.partition('/')[2] not in own], f'{version}: the old frames are still listed')
        pc.pkg = PKG
        pc.uninstall(game)
        pc.same(game, before, f'uninstalled after an update from {version}')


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


TESTS = [(round_trip, True), (round_trip, False), (all_users, True), (broken_copy, True), (killed, True), (killed_and_repeated, True), (killed_uninstall, True), (broken_uninstall, True), (running, True), (newer_exe, True), (rules_switch, True),
         (bad_lists, True), (bad_lists, False), (changed_original, True), (planted_text_file, True), (cut_off_backup, True), (from_3100, True), (program_taken, True), (all_folders, True), (from_3110, True), (dgvoodoo, True), (honest, True), (two_copies, True),
         (art_of_conquest, True), (aoc_keys, True), (aoc_old_key, True), (one_refused, True), (one_made, True), (one_half_way, True)]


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
    unknown = set(names) - {t.__name__ for t, _ in TESTS}
    if unknown:
        sys.exit(f'install-test: no test "{" ".join(unknown)}"')
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        bad = [x for j in [pool.submit(one, t, a) for t, a in TESTS if not names or t.__name__ in names] for x in j.result()]
    if bad:
        print('\n'.join(bad))
        sys.exit(f'install-test: FAILED ({len(bad)})')
    print('install-test: ok')


if __name__ == '__main__':
    main()
