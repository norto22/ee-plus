"""Made-up game data for the tests: nothing in here comes from the game."""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, '..', '..', 'src')
sys.path.insert(0, SRC)
os.environ['EEP_DATS'] = os.path.join(HERE, 'dats')
from PIL import Image  # noqa: E402
from product import NAMES  # noqa: E402

TEX = NAMES['EEP_TEX_PREFIX']
MAPS = os.path.join(HERE, 'maps')


def techs():
    """tech tree groups in dbtechtree.dat's layout: the three Engineer techs and two that must not change"""
    import techtree
    names = [f[0] for f in techtree.fields()]

    def tech(tid, name, builders, **over):
        v = {'Name': name.encode().ljust(100, b'\0'), 'ID': tid, 'Starting epoch': 9, 'Ending epoch': 11, 'Only in scenario': 1,
             'Stone cost': 0, 'Iron cost': 0, 'Build time': 1000, 'Speed': 1.5, 'Num of tech builders': len(builders), **over}
        return [[v[n] for n in names], builders]
    return [[tech(10016, 'x10 Engineer', [35]), tech(500, 'x10 Rifleman', [35, 36])],
            [tech(10011, 'Barbed Wire', [10016]), tech(10019, 'Pillbox', [10016]), tech(501, 'Campaign hero', [])]]


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f:
        f.write(data)


def database(prefix):
    """bytes that look like an interface table: a count and one 100-byte texture name in the middle"""
    return struct.pack('<i', 1) + b'\1' * 64 + f'textures\\{prefix}mainmenuback'.encode().ljust(100, b'\0') + b'\2' * 64


def package_data(out):
    """a stand-in for the data folder src/package.py reads; the rules and modes come from the real tools"""
    import techtree
    sys.path[:0] = [os.path.join(SRC, 'rules'), os.path.join(SRC, 'tools')]
    import make_modes
    import package
    import rules_mod
    from sstwrite import write_sst
    img = Image.new('RGB', (8, 8), (47, 45, 37))

    def sst(path):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        write_sst(path, img)
    for sc in package.SCREENS:
        wide = NAMES['EEP_TEX_WIDE_PREFIX'] if sc == '3440x1440' else TEX
        for hud in package.HUDS:
            d = f'{out}/screen/{sc}/{hud}'
            for f in package.DB:
                write(f'{d}/Data/db/{f}', database(wide))
            for n in ('mainmenuback_1_1', 'civbuilder_back_1_1', 'civbuilder_back_1_2'):
                sst(f'{d}/Data/Textures/{wide}{n}.sst')
            write(f'{d}/WONLobby.cfg', b'DirServer: 127.0.0.1:15101\r\n')
            write(f'{d}/Empire Earth.exe', b'MZ made up: must never reach the package')
    for n in ('ingamebackground_01a', 'ingamebackground_05b', TEX + 'topbuttons'):
        sst(f'{out}/art/{n}.sst')
    for sc in package.SCREENS:                              # The Art of Conquest's own: the same kinds of file
        wide = NAMES['EEP_TEX_WIDE_PREFIX'] if sc == '3440x1440' else TEX
        for hud in package.HUDS:
            for f in package.DB:
                write(f'{out}/aoc/screen/{sc}/{hud}/Data/db/{f}', database(wide))
            for n in ('bkg_title_1_1', 'civbuilder_back_1_1'):
                sst(f'{out}/aoc/screen/{sc}/{hud}/Data/Textures/{wide}{n}.sst')
    sst(f'{out}/aoc/art/ingamebackground_01a.sst')
    write(f'{out}/aoc/art/ingamebackground_01a.tga', b'made up')
    write(f'{out}/aoc/hd/crate.tga', b'made up')
    write(f'{out}/aoc/own.txt', b'crate.tga\nmars_water_1_1.sst\nbkg_title_1_1.tga\n')
    sst(f'{out}/hd/men_archer.sst')
    write(f"{out}/buttons/0badcafe{NAMES['EEP_HD_EXT']}", b'made up')
    techtree.write(techs(), f'{out}/original-dbtechtree.dat')
    rules_mod.engineer_rules(f'{out}/original-dbtechtree.dat', f'{out}/rules/dbtechtree.dat')
    make_modes.make(f'{out}/modes', MAPS)
    for n in package.WIKI:
        write(f'{out}/wiki/{n}', b'made up')
        write(f'{out}/aoc/wiki/{n}', b'made up')
