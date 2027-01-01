"""make install-test, the part of The Art of Conquest and of the one game (install_test.py runs it)."""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, 'src'))
from install_pc import (AOC_GOG, AOC_NEO, AOC_STEAM, BACKUP, INI, LAUNCHER, MACHINE, RENDERER, make_aoc, make_exe, make_game, read, state, write,  # noqa: E402
                        written_in_use)
from product import NAMES  # noqa: E402


def conquest_menus(pc, game):
    """#105: its own menus and HUD for the chosen screen, and an update keeps the choice"""
    mod = NAMES['EEP_DIR']
    for again in (False, True):
        for f in ('dbuiback.dat', 'dbuiforms.dat'):
            pc.check(os.path.exists(f'{game}/Data/db/{f}') and read(f'{game}/Data/db/{f}') == read(f'{game}/{mod}/screen/1920x1080/115/{f}'),
                     f'{f} is not the one for the chosen screen (an update: {again})')
        width = pc.values().get((AOC_GOG, 'Game Window Width'))
        pc.check(width == 'DWord 1920', f'the game is not set to the chosen width: {width}')
        if not again:
            pc.run('aoc', game)


def art_of_conquest(pc):
    """#55, #76: The Art of Conquest: a shortcut, a round trip, and an error is an error"""
    game = os.path.join(pc.work, 'GOG', 'Empire Earth - The Art of Conquest')
    write(f'{game}/EE-AOC.exe', make_exe())
    write(f'{game}/Data/Textures/ingamebackground_01a.tga', b"the player's own")
    before, values = state(game), pc.values()
    pc.run('aoc', game, '-Screen', '1920x1080', '-HudSize', '115')
    pc.check(set(pc.shortcuts().values()) == {f'{game}/{LAUNCHER}'}, 'no shortcut')
    pc.check(os.path.exists(f'{game}/{NAMES["EEP_DIR"]}/modes/Nomad/Common Initial Units.rmv'), 'no game modes')
    pc.check(os.path.exists(f'{game}/{NAMES["EEP_DIR"]}/wiki/wiki.txt'), 'no wiki')
    conquest_menus(pc, game)
    write(f'{game}/EE-AOC.exe', make_exe(big=True))             # as the launcher marks it for 4 GB, and notes it
    write(f'{game}/{BACKUP}/bigmemory.txt', b'set\r\n')
    os.remove(f'{game}/{INI}')
    os.makedirs(f'{game}/{INI}.d')
    os.symlink('/proc/1/nowhere', f'{game}/{BACKUP}/a link')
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


def aoc_keys(pc):
    """A1: each edition's settings go to the key its program names, and come out of it again"""
    for name, key in (('steamapps/common/aoc', AOC_STEAM), ('GOG/aoc', AOC_GOG), ('NeoEE/aoc', AOC_NEO)):
        game = os.path.join(pc.work, name)
        make_aoc(game, key)
        before, values = state(game), pc.values()
        pc.run('aoc', game)
        now = pc.values()
        under = [k[0] for k, v in now.items() if k[1] == 'Rasterizer Name' and v == f'String {RENDERER}']
        pc.check(under == [key], f'{name}: the renderer is chosen under {under}, wanted {key}')
        pc.check(now.get((key, 'Game Bit Depth')) == 'DWord 32', f'{name}: no 32-bit colour under {key}')
        pc.run('aoc', game)                                      # an update over it
        pc.run('aoc', game, '-Uninstall')
        pc.same(game, before, name)
        pc.clean(values)


def aoc_old_key(pc):
    """A1: what an earlier EE+ wrote under the wrong key moves to the right one once, and the uninstall takes all of it out"""
    for name, update in (('updated', True), ('uninstalled at once', False), ('launcher only', None)):
        game = os.path.join(pc.work, name, 'steamapps', 'common', 'aoc')
        values = pc.values()
        if update is None:                                       # no list of what was there: only the launcher had written
            make_aoc(game, AOC_STEAM)
            pc.set(AOC_GOG, 'Rasterizer Name', f'String {RENDERER}')
            pc.run('aoc', game)
        else:
            write(f'{game}/EE-AOC.exe', b'MZ made up')           # names no key: the name EE+ used until now
            pc.run('aoc', game)
            pc.check(pc.values().get((AOC_GOG, 'Rasterizer Name')) == f'String {RENDERER}', f'{name}: nothing under the old key')
            listed = f'{game}/{BACKUP}/aoc_registry.txt'
            write(listed, b''.join(x for x in read(listed).splitlines(True) if not x.startswith(b'Key\t')))       # as 3.12.0 wrote it
            make_aoc(game, AOC_STEAM)
        if update is not False:
            pc.run('aoc', game)
            now = pc.values()
            pc.check(now.get((AOC_STEAM, 'Rasterizer Name')) == f'String {RENDERER}', f'{name}: the renderer is not under the new key')
            pc.check(not [k for k in now if k[0] == AOC_GOG], f'{name}: left under the old key: {[k for k in now if k[0] == AOC_GOG]}')
        pc.run('aoc', game, '-Uninstall')
        now = pc.values()
        pc.check(not [v for k, v in now.items() if k[0] == AOC_GOG], f'{name}: left under the old key: {[(k, v) for k, v in now.items() if k[0] == AOC_GOG]}')
        pc.check(now.get((AOC_STEAM, 'Rasterizer Name')) != f'String {RENDERER}', f'{name}: the renderer is still chosen')
        for k in [x for x in now if x[0] == AOC_STEAM and x not in values]:
            pc.check(False, f'{name}: left under the new key: {k} {now[k]}')


def one_sources(pc):
    """a made-up Steam pair: Empire Earth with EE+ installed, and The Art of Conquest beside it"""
    top = os.path.join(pc.work, 'steamapps', 'common')
    ee, aoc = os.path.join(top, 'Empire Earth'), os.path.join(top, 'Empire Earth - The Art of Conquest')
    make_game(ee)
    make_aoc(aoc, AOC_STEAM)
    for f in ('Campaigns/EETheGreeks.ssa', 'Campaigns/EETheBritish.ssa', 'Campaigns/EETheGermans.ssa', 'Campaigns/EETheFuture.ssa', 'Music/Fallen.sgt'):
        write(f'{ee}/Data/{f}', b'Empire Earth: ' + f.encode())
    for f in ('Data/data.ssa', 'Data/Campaigns/AOCAsian.ssa', 'Data/Saved Games/mine.ees', 'Users/default/config.cfg', 'Low-Level Engine.dll'):
        write(f'{aoc}/{f}', b'The Art of Conquest: ' + f.encode())
    pc.install(ee)
    return ee, aoc


def one_game(pc, games, target, *args, **kw):
    """the one game in `target`, from `games`: Empire Earth's folder and The Art of Conquest's"""
    return pc.run('onegame', target, '-EmpireEarth', games[0], '-Conquest', games[1], *args, **kw)


def one_refused(pc):
    """A31: a folder with other files, a game's own folder, a folder inside one, a linked folder and a full drive are refused"""
    ee, aoc = one_sources(pc)
    other = os.path.join(pc.work, 'other')
    write(f'{other}/letter.txt', b'mine')
    link = os.path.join(pc.work, 'link')
    os.makedirs(os.path.join(pc.work, 'elsewhere'))
    os.symlink(os.path.join(pc.work, 'elsewhere'), link)
    before = {f: state(f) for f in (ee, aoc, other, os.path.join(pc.work, 'elsewhere'))}
    values = pc.values()
    for what, target in (('other files', other), ('the game', ee), ('inside a game', f'{aoc}/One'), ('a link', f'{link}/One')):
        out = one_game(pc, (ee, aoc), target, want=2)
        pc.check('Nothing was changed' in out, f'{what}: it does not say that nothing was changed: {out[-200:]}')
    one_game(pc, (ee, aoc), os.path.join(pc.work, 'big'), '-Reserve', str(10 ** 18), want=6)
    pc.check(not os.path.exists(os.path.join(pc.work, 'big')), 'a full drive: the folder was made')
    for f, was in before.items():
        pc.same(f, was, 'a refused folder')
    pc.check(pc.values() == values, 'a refused folder: the registry changed')


def one_made(pc):
    """A31: the folder is made from both copies, renewed and removed: the copies stay as they are, the player's files stay"""
    ee, aoc = one_sources(pc)
    before = {f: state(f) for f in (ee, aoc)}
    one = os.path.join(pc.work, 'Games', 'One')
    one_game(pc, (ee, aoc), one, '-CheckOnly')
    pc.check(not os.path.exists(one), '-CheckOnly made the folder')
    one_game(pc, (ee, aoc), one)
    have = state(one)
    for f in ('EE-AOC.exe', 'Data/data.ssa', 'Data/Campaigns/AOCAsian.ssa', 'Data/Campaigns/EETheGreeks.ssa', 'Data/Campaigns/EETheFuture.ssa',
              'Empire Earth/Data/data.ssa', 'Empire Earth/Data/Music/Fallen.sgt', 'Users/default/config.cfg', NAMES['EEP_DLL'], NAMES['EEP_INI']):
        pc.check(f in have, f'the one game has no {f}')
    for f in ('Data/Saved Games/mine.ees', 'Empire Earth/Empire Earth.exe', 'Empire Earth/Data/db', 'Empire Earth/Data/Textures', BACKUP):
        pc.check(f not in have, f'the one game has {f}')
    pc.check(pc.values().get((MACHINE + r'\Copies', 'OneGame')) == f'String {one}', 'the one game is not listed for the launcher')
    for f, was in before.items():
        pc.same(f, was, 'making the one game')

    mine = {'Data/Saved Games/war.ees': b'saved', 'Users/default/config.cfg': b'my settings', 'Data/Scenarios/mine.scn': b'my map', NAMES['EEP_INI']: b'mine'}
    for f, data in mine.items():
        write(f'{one}/{f}', data)
    write(f'{aoc}/Data/data.ssa', b'a newer game')                  # an update of the game: the one game gets it
    one_game(pc, (ee, aoc), one)
    for f, data in mine.items():
        pc.check(read(f'{one}/{f}') == data, f'after an update {f} is not the player\'s own')
    pc.check(read(f'{one}/Data/data.ssa') == b'a newer game', 'the update did not renew the game\'s file')
    for f in ('EE-AOC.exe', NAMES['EEP_LAUNCHER_EXE']):                 # also when they did not change
        pc.check(os.path.exists(f'{one}/{f}'), f'after an update the one game has no {f}')
    write(f'{one}/Data/Campaigns/AOCAsian.ssa', b'changed by the player')
    base = f'{one}/{NAMES["EEP_DIR"]}/{NAMES["EEP_FILE_PREFIX"]}tnl_base.dll'
    write(base, b'the game\'s own renderer')                          # the renderer makes this copy at a game's start
    out = pc.run('onegame', one, '-Uninstall')
    pc.check(sorted(k for k, v in state(one).items() if v != 'folder') == sorted([*mine, 'Data/Campaigns/AOCAsian.ssa']),
             f'left after the uninstall: {[k for k, v in state(one).items() if v != "folder"]}')
    pc.check(one in out, 'the uninstaller does not say where the files stay')
    pc.check(not [k for k in pc.values() if k[0].startswith(MACHINE + r'\OneGame')], 'the record stayed')
    pc.check(not [v for v in pc.values().values() if v == f'String {one}'], 'the one game is still listed')
    pc.run('onegame', one, '-Uninstall', want=4)


def one_half_way(pc):
    """A31: a copy that stops half-way leaves nothing that looks finished, and the next try completes it"""
    ee, aoc = one_sources(pc)
    one = os.path.join(pc.work, 'One')
    shortcuts = pc.shortcuts()
    one_game(pc, (ee, aoc), one, '-Tools', os.path.join(pc.work, 'no such folder'), want=1)     # stopped before the first file: it is its own now
    os.makedirs(f'{one}/Data/data.ssa/in the way')
    one_game(pc, (ee, aoc), one, want=1)
    pc.check(not os.path.exists(f'{one}/EE-AOC.exe') and not os.path.exists(f'{one}/{NAMES["EEP_LAUNCHER_EXE"]}'), 'half-way: there is a program to start')
    pc.check(pc.shortcuts() == shortcuts, 'half-way: a shortcut points at it')
    shutil.rmtree(f'{one}/Data/data.ssa')
    one_game(pc, (ee, aoc), one)
    pc.check(os.path.exists(f'{one}/EE-AOC.exe') and os.path.exists(f'{one}/Data/data.ssa'), 'the second try did not complete it')
    listed = f'{one}/{NAMES["EEP_DIR"]}-onegame.txt'
    write(listed, read(listed) + b'0\t..\\steamapps\r\n')                # a changed list is not believed
    was = state(one)
    pc.run('onegame', one, '-Uninstall', want=1)
    pc.same(one, was, 'a changed list')
