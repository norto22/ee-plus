"""AI 2x upscaling of Empire Earth textures (HUD icons + world textures) for EE+.

- HUD icons (unit/building/command buttons): EDSR x2 (best quality, ~1 s per 64px icon)
- world textures (terrain, units, ambient objects, ships, aircraft): FSRCNN x2 (fast)
  terrain tiles are wrap-padded before upscaling so they stay seamless.
Alpha channels (team-colour masks, cut-outs) are scaled separately with Lanczos.
Textures referenced with explicit texel rectangles in the UI database are left alone, because
doubling their size would break those rectangles.
"""
import os
import re
import struct
import sys
from PIL import Image, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from eedb import DB  # noqa: E402
from paths import need  # noqa: E402
from sst import sst_to_image  # noqa: E402
from sstwrite import write_sst  # noqa: E402
from upscale import upscale  # noqa: E402


ICON_RE = re.compile(r'^(but_|act_|button_|mp_|genbut_)')
WORLD_RE = re.compile(r'^(men_|amb_|gun_|air_|nav_|bld_|u_|res_|gen_|flag_|zut_)')
# Only whitelisted families are upscaled: small UI sprite sheets (uicontrols, mgicons, ub_border,
# dragbar, unitselection ...) are read by pixel coordinates inside the engine and break at 2x.
SKIP_RE = re.compile(r'^(sha_|fx_|sfx_|f_|demo outro|ingamebackground|eegeneric|border_|statusbar|'
                     r'mainmenuback|singleplayer|multiplayer|gametools|gamesettings|formback|civbuilder|'
                     r'camped|scenfull|splash|post game|eebackground|mainscreen|white_|dither|'
                     r'colorpalette|waterpalette|cloud|raindrop|snowflake|sparkle|dottedline)')

TERRAIN_BASES = ['asphalt_1', 'bcrackedmud_1', 'basegrass_1', 'bricks_1', 'cliff_11', 'cliff_12', 'cliff_1', 'cliff_2',
                 'cliffwinter_1', 'cliffwinter_2', 'cobblestones_1', 'driedleaves_1', 'finesand_1', 'grasstufts_1',
                 'grass_6', 'ice_1', 'longgrass_1', 'marbletiles_1', 'marsh_1', 'paleostones_1', 'pavement_1',
                 'pebbles_1', 'plaza_1', 'rock_1', 'rock_2', 'rockysand_1', 'sandybeach_1', 'smoothstones_1',
                 'snowtufts_1', 'snow_1', 'snowdirt_1', 'snowgrass_1', 'sparsegrass_1', 'stoneroad_2', 'stones_1',
                 'tcrackedmud_1', 'techplates_1', 'underwater_1', 'water_ocean', 'gwildgrass_1', 'dwildgrass_1',
                 'grasspatch_1', 'overgrowngrass_1', 'desert', 'marsh', 'rock', 'brick', 'side_']

# The Art of Conquest's own families (Mars and space ground, fields, its new units), many of them .tga
CONQUEST_RE = re.compile(r'^(spc_|barrel|crate|sandbag|farm_|male_medic|gallic_warrior|hu_kwan_do|dauntless|obelisk_button)')
CONQUEST_GROUND = ('mars_', 'space_', 'spacecliff_', 'cliffedge_', 'water_oceanb')


def conquest():
    """is EEP_UNPACKED The Art of Conquest's own data?"""
    return os.path.exists(need('EEP_UNPACKED') + '/textures/bkg_title_1_1.tga')


def is_terrain(name):
    n = name.lower()
    return any(n.startswith(b) for b in TERRAIN_BASES + (list(CONQUEST_GROUND) if conquest() else []))


def twice(img, kind='fsrcnn', wrap=False):
    out = upscale(img, kind, 2, pad=8 if wrap else 4, wrap=wrap)
    if kind == 'fsrcnn':                  # the colours only: the transparency stays as it was scaled
        rgb = out.convert('RGB').filter(ImageFilter.UnsharpMask(radius=1.0, percent=45, threshold=2))
        if out.mode == 'RGBA':
            rgb.putalpha(out.getchannel('A'))
        out = rgb
    return out


def coord_referenced():
    """textures the UI database addresses with explicit texel rectangles"""
    db = need('EEP_UNPACKED') + '/db'
    refs = set()
    c = DB(f'{db}/dbuicontrols.dat')
    for r in c.records():
        if any(r[39:47]):
            for k in (1, 2, 3, 4, 5):
                s = DB.s(r[k]).lower()
                if s.startswith('textures'):
                    refs.add(s.split('\\')[-1].removesuffix('.sst'))
    b = DB(f'{db}/dbuiback.dat')
    for r in b.records():
        s = DB.s(r[1]).lower()
        if s.startswith('textures'):
            refs.add(s.split('\\')[-1].removesuffix('.sst'))
    return refs


def is_simple(path):
    """one uncompressed picture of at most 128 x 128: mip-mapped, multi-tile, DDS or JPEG textures stay as they are"""
    with open(path, 'rb') as f:
        hdr = f.read(18)
    if path.endswith('.tga'):                              # uncompressed true colour
        return hdr[2] == 2 and max(struct.unpack('<HH', hdr[12:16])) <= 128
    return (hdr[0], hdr[14], hdr[1], hdr[2]) == (0, 0, 1, 1) and max(struct.unpack('<II', hdr[6:14])) <= 128


def plan():
    tex = need('EEP_UNPACKED') + '/textures'
    refs = coord_referenced()
    aoc = conquest()
    kinds = '.tga' if aoc else '.sst'                       # none of its few .sst is a single small picture
    icons, world = [], []
    for f in sorted(os.listdir(tex)):
        name = f[:-4].lower()
        if not f.endswith(kinds) or SKIP_RE.match(name) or name in refs or not is_simple(os.path.join(tex, f)):
            continue
        if ICON_RE.match(name):
            icons.append(f)
        elif WORLD_RE.match(name) or is_terrain(name) or (aoc and CONQUEST_RE.match(name)):
            world.append(f)
    return icons, world


def run(out_tex, which=('icons', 'world'), log_every=50, part=(0, 1)):
    """part (i, n): every n-th texture from the i-th on, so that several processes can share the work"""
    icons, world = plan()
    os.makedirs(out_tex, exist_ok=True)
    tex = need('EEP_UNPACKED') + '/textures'
    jobs = []
    if 'icons' in which:
        jobs += [(f, 'edsr', False) for f in icons]
    if 'world' in which:
        jobs += [(f, 'fsrcnn', is_terrain(f)) for f in world]
    jobs = jobs[part[0]::part[1]]
    for i, (f, kind, wrap) in enumerate(jobs):
        path, out = os.path.join(tex, f), os.path.join(out_tex, f)
        img = Image.open(path) if f.endswith('.tga') else sst_to_image(path)[1]
        if f.endswith('.tga'):
            twice(img, kind, wrap).save(out)
        else:
            write_sst(out, twice(img, kind, wrap))
        if i % log_every == 0:
            print(f'  [{i + 1}/{len(jobs)}] {f} {img.size} -> 2x ({kind}{", seamless" if wrap else ""})', flush=True)
    return icons, world


if __name__ == '__main__':       # hdtex.py <out> [icons,world] [i/n]
    out = sys.argv[1]
    which = sys.argv[2].split(',') if len(sys.argv) > 2 else ('icons', 'world')
    i, w = run(out, which, part=tuple(int(v) for v in sys.argv[3].split('/')) if len(sys.argv) > 3 else (0, 1))
    print('done', len(i), 'icons,', len(w), 'world textures')
