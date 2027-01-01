"""make package: put the EE+ package together, from an empty folder.

usage: package.py --build <build folder> --data <data folder> --out <package folder>

The build folder holds the renderer and the launcher (make). The data folder holds what the Python tools make
from your own copy of the game (BUILDING.md has the commands):
  screen/<1920x1080 ...>/<100|115|130>/   build_mod.py, once for each screen and HUD size
  art/                                    art.py: the interface of a match in every age, the buttons
  hd/                                     hdtex.py: the Ultra HD textures
  buttons/                                gen_hdicons.py: the sharp button pictures
  rules/dbtechtree.dat                    rules_mod.py
  modes/<FastStart|Nomad|Regicide>/       make_modes.py
  wiki/                                   gen_wiki.py
  aoc/screen/..., aoc/art/, aoc/wiki/     the same for The Art of Conquest (make data with EEP_AOC)
Files of the game itself (its exe, its unchanged data) never go in: the installer patches the player's own."""
import argparse
import fnmatch
import hashlib
import itertools
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from product import NAMES, stamp_file  # noqa: E402

SCREENS = ('1920x1080', '2560x1440', '3440x1440', '3840x2160')
HUDS = ('100', '115', '130')
DB = ('dbuiback.dat', 'dbuicontrols.dat', 'dbuifonts.dat', 'dbuiforms.dat')
MODES = ('FastStart', 'Nomad', 'Regicide')
MODE_FILES = ('Common Initial Units.rmv', 'Tourney Common Initial Units.rmv')
WIKI = ('wiki.txt', 'pictures.dat')
SAME_PLACE = [f'modes/{m}/{f}' for m in MODES for f in MODE_FILES] + [f'wiki/{f}' for f in WIKI]
MAIN = 'screen/2560x1440/100'
CIV = NAMES['EEP_TEX_PREFIX'] + 'civbuilder_back_'


class Package:
    def __init__(self, out):
        self.out, self.missing = out, []

    def copy(self, src, dst):
        if not os.path.isfile(src):
            self.missing.append(src)
            return
        dst = os.path.join(self.out, dst)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        shutil.copyfile(src, dst)

    def copy_all(self, folder, pattern, dst, unless=None):
        names = sorted(fnmatch.filter(os.listdir(folder), pattern)) if os.path.isdir(folder) else []
        if not names:
            self.missing.append(os.path.join(folder, pattern))
        for n in names:
            if not (unless and os.path.exists(os.path.join(self.out, unless, n))):
                self.copy(os.path.join(folder, n), f'{dst}/{n}')


def menu_tables(p, data, to, mod):
    """menus and HUD: one set of tables for each size, and the main one in place"""
    for sc, hud, f in itertools.product(SCREENS, HUDS, DB):
        p.copy(f'{data}/screen/{sc}/{hud}/Data/db/{f}', f'{to}/{mod}/screen/{sc}/{hud}/{f}')
    for f in DB:
        p.copy(f'{data}/{MAIN}/Data/db/{f}', f'{to}/Data/db/{f}')


def conquest(p, data, mod):
    """The Art of Conquest's own menus, HUD, pictures and wiki, in files-aoc: only when make data had your copy of it"""
    if not os.path.isdir(data):
        return
    menu_tables(p, data, 'files-aoc', mod)
    tex = 'files-aoc/Data/Textures'
    p.copy_all(f'{data}/{MAIN}/Data/Textures', '*.sst', tex)
    p.copy_all(f'{data}/screen/3440x1440/100/Data/Textures', NAMES['EEP_TEX_WIDE_PREFIX'] + '*.sst', tex)
    p.copy_all(f'{data}/art', '*.sst', tex)
    p.copy_all(f'{data}/art', '*.tga', tex)                  # the HUD's skins, which that game reads as .tga
    p.copy_all(f'{data}/hd', '*.tga', 'files-aoc-hd/Data/Textures', unless=tex)     # its own sharper textures
    p.copy(f'{data}/own.txt', 'files-aoc-hd/own.txt')        # Empire Earth's sharper ones of these names are not for it
    for f in WIKI:
        p.copy(f'{data}/wiki/{f}', f'files-aoc/{mod}/wiki/{f}')


def assemble(build, data, out):
    if os.path.isdir(out) and os.listdir(out):
        raise SystemExit(f'package.py: {out} is not empty: a package starts from nothing')
    p = Package(out)
    mod = f"files/{NAMES['EEP_DIR']}"

    # the scripts, starters and README, with the names filled in
    for n in sorted(os.listdir(f'{HERE}/installer')):
        stamp_file(f'{HERE}/installer/{n}', f'{out}/{n}')

    # the programs, their settings file (Windows line ends)
    p.copy(f"{build}/{NAMES['EEP_LAUNCHER_EXE']}", f"files/{NAMES['EEP_LAUNCHER_EXE']}")
    for d in ('files', f'{mod}/repair'):                    # the launcher puts the second one back when the first is gone
        p.copy(f"{build}/{NAMES['EEP_DLL']}", f"{d}/{NAMES['EEP_DLL']}")
    # what these programs are, so that the scripts notice when an antivirus took one (eeplus_open.ps1)
    with open(f'{out}/programs.txt', 'w', encoding='utf-8', newline='\r\n') as f:
        for rel in (NAMES['EEP_LAUNCHER_EXE'], NAMES['EEP_DLL'], f"{NAMES['EEP_DIR']}\\repair\\{NAMES['EEP_DLL']}"):
            path = os.path.join(out, 'files', *rel.split('\\'))
            if os.path.isfile(path):
                with open(path, 'rb') as b:
                    f.write(f'{hashlib.sha256(b.read()).hexdigest()}\t{rel}\n')
    ini = f"{out}/files/{NAMES['EEP_INI']}"
    stamp_file(f'{HERE}/renderer/eeplus_renderer.ini', ini)
    with open(ini, 'rb') as f:
        text = f.read().replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
    os.makedirs(f'{out}/{mod}', exist_ok=True)
    for path in (ini, f"{out}/{mod}/{NAMES['EEP_DEFAULT_INI']}"):
        with open(path, 'wb') as f:
            f.write(text)

    # menus and HUD; the pictures are shared (ultrawide has its own backgrounds)
    menu_tables(p, data, 'files', NAMES['EEP_DIR'])
    p.copy_all(f'{data}/{MAIN}/Data/Textures', '*.sst', 'files/Data/Textures')
    p.copy_all(f'{data}/screen/3440x1440/100/Data/Textures', NAMES['EEP_TEX_WIDE_PREFIX'] + '*.sst', 'files/Data/Textures')
    p.copy_all(f'{data}/art', '*.sst', 'files/Data/Textures')
    p.copy(f'{data}/{MAIN}/WONLobby.cfg', 'files/WONLobby.cfg')

    p.copy_all(f'{data}/hd', '*.sst', 'files-hd/Data/Textures', unless='files/Data/Textures')
    p.copy_all(f'{data}/buttons', '*' + NAMES['EEP_HD_EXT'], f'{mod}/hd')
    conquest(p, f'{data}/aoc', NAMES['EEP_DIR'])
    p.copy(f'{data}/rules/dbtechtree.dat', f'{mod}/rules/dbtechtree.dat')    # to know an earlier version's copy in Data/db
    for f in SAME_PLACE:
        p.copy(f'{data}/{f}', f'{mod}/{f}')
    if p.missing:
        raise SystemExit('package.py: missing:\n  ' + '\n  '.join(p.missing))


def manifest():
    """[(kind, pattern)]: what a package holds"""
    out = []
    with open(os.path.join(HERE, '..', 'tools', 'ci', 'package-manifest.txt'), encoding='utf-8') as f:
        for line in f:
            if line.strip() and not line.startswith('#'):
                kind, pattern = line.rstrip('\n').split(None, 1)
                if kind not in ('built', 'generated'):
                    raise SystemExit(f'package-manifest.txt: "{kind}" is not built or generated')
                out.append((kind, pattern))
    return out


def family(name):
    """which kind of texture a file or a pattern is: ours, ours for ultrawide, the Civilization Builder's, or none of these"""
    name = os.path.basename(name)
    return next((p for p in (CIV, NAMES['EEP_TEX_WIDE_PREFIX'], NAMES['EEP_TEX_PREFIX']) if name.startswith(p)), '')


def problems(out, patterns=None):
    """(the package's files, what is wrong with them)"""
    files = sorted(os.path.relpath(os.path.join(d, f), out).replace(os.sep, '/') for d, _, fs in os.walk(out) for f in fs)
    pats = patterns or [p for _, p in manifest()]

    def listed(f, p):                                       # *.sst does not stand for the textures that have their own line
        return fnmatch.fnmatchcase(f, p) and family(f) == family(p)
    bad = [f'not in package-manifest.txt: {f}' for f in files if not any(listed(f, p) for p in pats)]
    bad += [f'in package-manifest.txt but not in the package: {p}' for p in pats if not any(listed(f, p) for f in files)]
    bad += [f'a file of the game itself: {f}' for f in files if os.path.basename(f).lower() in ('empire earth.exe', 'ee-aoc.exe', 'language.dll', 'data.ssa')]
    for f in files:
        if f.endswith(('.ps1', '.bat', '.txt', '.ini')):
            with open(os.path.join(out, f), 'rb') as h:
                if b'@EEP_' in h.read():
                    bad.append(f'a name was not filled in: {f}')
    return files, bad


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for a in ('--build', '--data', '--out'):
        ap.add_argument(a, required=True)
    a = ap.parse_args()
    # put together beside the old one, which is only replaced by a complete package
    new = a.out.rstrip('/') + '.new'
    shutil.rmtree(new, ignore_errors=True)
    assemble(a.build, a.data, new)
    files, bad = problems(new)
    if bad:
        raise SystemExit('package.py: ' + '\n  '.join(bad))
    if os.path.isdir(a.out):
        if not os.path.isfile(os.path.join(a.out, 'README.txt')) and os.listdir(a.out):
            raise SystemExit(f'package.py: {a.out} is not a package: not replaced')
        shutil.rmtree(a.out)
    os.rename(new, a.out)
    print(f'package: {a.out} ({len(files)} files)')


if __name__ == '__main__':
    main()
