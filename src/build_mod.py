"""Build EE+'s interface data from an unpacked copy of the original game data.

Produces a folder that is copied over the game directory:
  Data/db/dbuiback.dat, dbuicontrols.dat, dbuiforms.dat, dbuifonts.dat   (loose files override data.ssa)
  Data/Textures/eepl_*.sst                                             (menu backgrounds)
The art is the game's own, made larger; src/art.py makes the parts that are the same for every screen.
  WONLobby.cfg                                                         (the closed lobby servers switched off)
"""
import argparse
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from art import AOC_SCREENS, SCREENS, conquest, double_coords, picture, plain, texture_file, unpacked  # noqa: E402
from civ_font import civ_font  # noqa: E402
from dropdowns import DROPDOWN, dropdown_fonts, size_dropdowns  # noqa: E402
from editor_ground import editor_ground  # noqa: E402
from eedb import DB  # noqa: E402
from paths import need  # noqa: E402
from product import NAMES  # noqa: E402
from sstwrite import write_tiles  # noqa: E402

TEX, TEX_WIDE, TEX_STEM = NAMES['EEP_TEX_PREFIX'], NAMES['EEP_TEX_WIDE_PREFIX'], NAMES['EEP_TEX_STEM']

# --- layout constants -------------------------------------------------------
SCREEN_W, SCREEN_H = 2560, 1440
SQUEEZE = (4 / 3) / (SCREEN_W / SCREEN_H)       # 0.75 for 16:9: keeps 4:3-designed UI in proportion
FONT_SCALE = 1.65                                 # 1440/768 = 1.875 overflows some 800x600-era lists
INGAME_FORM = 11                                  # "Scott Main Game Form" (the in-game HUD)
WORLD_CONTROL_TYPES = {1003, 1007, 1008}         # error log / select units / command units: full-screen world areas
MATCH_INFO_W = 322                                # the match information in the unit panel (matchinfo.c), at 1440 lines


def sq(x):
    return 0.5 + (x - 0.5) * SQUEEZE


BG_PREFIX = TEX                                   # 3.1: ultrawide backgrounds have their own (both sets installed)


def set_screen(w, h):
    """3.1: build for another screen size. Positions in the UI database are fractions of the screen, so a
    16:9 size only changes the text (fonts are in pixels); a wider screen also squeezes the 4:3 menus
    more and needs its own backgrounds."""
    global SCREEN_W, SCREEN_H, SQUEEZE, FONT_SCALE, BG_PREFIX
    SCREEN_W, SCREEN_H = w, h
    SQUEEZE = (4 / 3) / (w / h)
    FONT_SCALE = 1.65 * h / 1440
    if abs(w / h - 16 / 9) > 0.01:
        BG_PREFIX = TEX_WIDE if w / h > 16 / 9 else '%s%dx%d_' % (TEX_STEM, w, h)


def covers_the_screen(form):
    """no place of its own (all 0), or one from edge to edge; the game menu is a form in the middle of the screen"""
    return form is None or not (form[6] or form[7]) or (form[6] <= 0.001 and form[7] >= 0.999)


def is_fullscreen_back(r, forms):
    """forms: the forms by their number. The first kind of ground goes from edge to edge of its form."""
    anchors = tuple(r[17:21])
    if anchors == (0, 3, 0, 3):
        return covers_the_screen(forms.get(r[11]))
    return anchors == (4, 4, 4, 4) and r[2] <= 0.001 and r[3] >= 0.999 and r[4] <= 0.001 and r[5] >= 0.999


def load_atlas(name, cols, rows, max_x, max_y):
    from PIL import Image
    stem = name.replace('\\', '/').rpartition('textures/')[2]
    tiles = [[picture(f'{stem}_{rr}_{cc}') for cc in range(1, cols + 1)]
             for rr in range(1, rows + 1)]
    tw, th = tiles[0][0].size
    img = Image.new('RGB', (cols * tw, rows * th))
    for rr, row in enumerate(tiles):
        for cc, t in enumerate(row):
            img.paste(t.convert('RGB'), (cc * tw, rr * th))
    return img.crop((0, 0, max_x, max_y))


def in_game(key):
    stem = key.replace(chr(92), '/').rpartition('textures/')[2]
    return 'demo outro' not in key and os.path.exists(texture_file(f'{stem}_1_1'))


def all_there(done, only):
    screens = AOC_SCREENS if conquest() else SCREENS
    missing = sorted(k for k in screens if k not in done and (not only or k in only))
    if missing:
        raise SystemExit('missing menu backgrounds (is EEP_UNPACKED complete?): ' + ', '.join(missing))


def wide_picture(atlas, r, out, preview_dir):
    """the background's picture for this screen, written as tiles: its name, columns, rows, width and height"""
    from widescreen import widescreen
    src = plain(atlas.lower().replace('\\', '/'))
    name = BG_PREFIX + os.path.basename(src).replace(' ', '_')
    img = load_atlas(src, r[21], r[22], r[15], r[14])
    wide = widescreen(img)
    if preview_dir:
        wide.resize((1280, 720)).save(f'{preview_dir}/{name}.png')
    cols, rows = write_tiles(wide, f'{out}/Data/Textures', name)
    print(f'  background {atlas} {img.size} -> {name} {cols}x{rows} tiles')
    end = '.sst' if atlas.lower().endswith('.sst') else ''
    return 'textures\\' + name + end, cols, rows, wide.width, wide.height


def build_backgrounds(back, forms, out, only=None, preview_dir=None):
    by_number = {f[3]: f for f in forms.records()}
    done, skipped = {}, {}
    for r in back.records():
        atlas = DB.s(r[1])
        if not atlas or min(r[21], r[22], r[15]) <= 0 or not is_fullscreen_back(r, by_number):
            continue                     # tiled border styles (EEGenericBack etc.) stay as they are
        key = plain(atlas.lower())
        if only and key not in only:
            continue
        if not in_game(key):
            skipped[key] = atlas         # demo-only screens are never shown in the full game
            continue
        if key not in done:
            done[key] = wide_picture(atlas, r, out, preview_dir)
        newname, cols, rows, aw, ah = done[key]
        r[1] = DB.mk(newname)
        r[12], r[13], r[14], r[15] = 0, 0, ah, aw      # the art's own size (2560x1440 for every 16:9 screen)
        r[21], r[22] = cols, rows
        r[6], r[7] = 1.0, 1.0          # no extra texture scaling: the atlas is now exactly screen-sized
    for atlas in skipped.values():
        print(f'  background {atlas} skipped: not in the unpacked game')
    all_there(done, only)
    return done


def video_lists(ctrls):
    """The video settings' lists: entries like '2560 x 1440 x 32 Bit' are too long for the box at 1.65x text."""
    for r in ctrls.records():
        if r[20] == 5 and r[21] == 1 and r[22] in (DROPDOWN, 9):
            r[34] = 26                              # Tahoma 12 instead of Tahoma 16


def squeeze_ui(back, ctrls, forms):
    n = 0
    by_number = {f[3]: f for f in forms.records()}
    for r in ctrls.records():
        if r[20] <= 0 or r[20] == INGAME_FORM:      # the interface of a match: layout_hud
            continue
        r[14], r[15] = sq(r[14]), sq(r[15])
        n += 1
    for r in forms.records():
        if DB.s(r[0]) in ('Scenario Load Screen', 'Predefined Civ Form'):
            continue                     # v2.7.2: the scenario / saved-game list (load and save) keeps the whole
                                         # screen, else its own 16:9 background is drawn squeezed into 4:3. (The
                                         # briefing stays squeezed: it draws its map in the form's rectangle.)
        if r[6] or r[7]:
            r[6], r[7] = sq(r[6]), sq(r[7])
    for r in back.records():
        if DB.s(r[1]) and not is_fullscreen_back(r, by_number) and tuple(r[17:21]) == (4, 4, 4, 4) and not DB.s(r[0]).startswith('SRM'):
            r[4], r[5] = sq(r[4]), sq(r[5])
    print(f'  squeezed {n} controls to a centred 4:3 area')


HUD_NUMBER_FONT = 59                 # 'Tahoma 14 - Bold' (was Tahoma 10): resource and population counters, the age
MAP_Y0 = 0.715                       # the top of the minimap's frame in the original
MAP_NAMES = ('SRMMiniMap*', 'SRM Large Scen Briefing Alert*')
CROWN = 'SRM Large Civ Builder Alert*'   # a second, larger copy of the top bar's crown, floating over the ground above the map


class MatchLayout:
    """The interface of a match on a screen wider than 4:3, `k` times its normal size. Every piece keeps the
    proportions it has in the original and goes to where it belongs there: the unit panel and the units to the left
    edge, the map, the groups and the messages to the right one, the age to the middle; bars and panels run on between
    them. The match information gets a place of its own at the left of the unit panel where the screen has room for
    it, so nothing shares one. The map stays a square of the same size (vanilla.c tells the engine), as the engine
    draws it at one height whatever the size of the rest."""

    def __init__(self, k):
        self.u = 4 / 3 * SCREEN_H / SCREEN_W          # one 4:3 screen as a share of this one
        self.k, self.uk = k, self.u * k
        self.map_dy = self.bottom(0.9417) - 0.9417
        room = self.map_x(0.8138) - self.left(0.8206)     # what the last command button leaves free
        info = MATCH_INFO_W / 1440 * SCREEN_H / SCREEN_W * k
        self.info = min(info, room) if room >= info * 0.75 else 0.0
        self.bar0, self.bar1 = self.unit(0.175), self.map_x(0.8256)      # the row of the resources, from the unit panel to the map
        self.groups = self.right(0.5)

    def map_x(self, x):
        return 1 - (1 - x) * self.u

    def left(self, x):
        return x * self.uk

    def right(self, x):
        return 1 - (1 - x) * self.uk

    def middle(self, x):
        return 0.5 + (x - 0.5) * self.uk

    def unit(self, x):
        return self.info + x * self.uk

    def resource(self, x):
        return self.bar0 + (x - 0.175) / 0.6506 * (self.bar1 - self.bar0)

    def bottom(self, y):
        return 1 - (1 - y) * self.k

    def top(self, y):
        return y * self.k

    # ---- panels
    def across(self, r, x0, x1, old):
        """a tiled piece from x0 to x1, its pattern as large as in the original"""
        if abs(r[6]) not in (0.0, float('inf')):
            r[6] *= (x1 - x0) / (old * self.uk)
        r[4], r[5] = x0, x1

    def tiled(self, name, x0, x1):
        """(from, to, its width in the original) of a piece that runs on over the wider screen, or None"""
        if name.startswith('SRM Unit Info') and x0 <= 0:
            return 0.0, self.unit(x1), x1
        return {'SRM No-Unit-Info Background': (0.0, self.bar0, x1),
                'SRM Unit Icons Middle': (self.left(x0), self.groups - self.left(0.125), x1 - x0),
                'SRM Top Bar Tileable': (0.0, 1.0, 1.0)}.get(name)

    def panel_x(self, name, x0, x1, y0):
        """where a piece that keeps its shape goes"""
        if name == 'SRM Resource Bar':
            return self.bar0, self.bar1
        if name == 'SRM Unit Icons Right':
            return self.groups - self.left(0.125), self.groups
        if name.startswith('SRM Unit Info') or name.endswith('Buttons BG'):
            return self.unit(x0), self.unit(x1)
        if 0.9 < y0 < 0.94:                          # the pictures of the resources: before their numbers
            return self.resource(x0), self.resource(x0) + (x1 - x0) * self.uk
        side = {'SRM Unit Icons Left': self.left, 'SRM Saved Groups': self.right, 'SRM Saved Groups End': self.right}
        place = side.get(name, self.middle)          # the middle: the age and its ornaments
        return place(x0), place(x1)

    def panel(self, name, r):
        y0, y1, x0, x1 = r[2:6]
        if 'Minimap' in name:
            r[2:6] = [y0 + self.map_dy, y1 + self.map_dy, self.map_x(x0), self.map_x(x1)]
            return
        place = self.bottom if y0 >= 0.5 else self.top
        r[2], r[3] = place(y0), place(y1)
        tiled = self.tiled(name, x0, x1)
        if tiled:
            self.across(r, *tiled)
        else:
            r[4], r[5] = self.panel_x(name, x0, x1, y0)

    # ---- controls
    def control_y(self, y0, y1):
        if y0 <= 0.05 and y1 >= 0.6:
            return y0, y1
        place = self.bottom if y0 >= 0.55 else self.top
        return place(y0), place(y1)

    def control_side(self, name, x0, x1, y0):
        """what the place across the screen is counted from"""
        if name.startswith(('SRMResource', 'SRMPopulation')):
            return self.resource
        if y0 >= 0.95 or y0 < 0.02:                  # the bars at the bottom and the top
            return self.left if x1 < 0.5 else self.middle if x0 < 0.5 else self.right
        if y0 >= 0.55:                               # the unit panel, the orders, and the lines over them
            return self.middle if x0 >= 0.18 and x1 - x0 > 0.5 else self.unit
        if x0 <= 0.001:                              # the world: chat at the left, clocks and signs at the right
            return self.left
        return self.right if x1 >= 0.76 else self.middle

    def control(self, name, r):
        if name == CROWN:                            # beside the screen, where the original puts what it does not show
            r[14], r[15] = 1.1, 1.1 + r[15] - r[14]
        x0, x1, y0, y1 = r[14], r[15], r[17], r[16]                 # left, right, top, bottom
        if name in MAP_NAMES:
            r[14], r[15], r[17], r[16] = self.map_x(x0), self.map_x(x1), y0 + self.map_dy, y1 + self.map_dy
            return
        if x0 >= 1:                                  # switched off in the original: beside the screen
            return
        if r[22] in WORLD_CONTROL_TYPES:             # the world's own areas: all of the screen between the bars
            r[17], r[16] = self.top(y0), self.bottom(y1) if y1 >= 0.85 else self.top(y1)
            return
        r[17], r[16] = self.control_y(y0, y1)
        if x0 <= 0.001 and x1 >= 0.999:
            return
        place = self.control_side(name, x0, x1, y0)
        r[14], r[15] = place(x0), place(x1)
        if name.startswith(('SRMResource', 'SRMPopulation')) or name == 'SRMTitle*':
            r[34] = HUD_NUMBER_FONT


def layout_hud(back, ctrls, k=1.0):
    at = MatchLayout(k)
    panels = {DB.s(r[0]): r for r in back.records() if DB.s(r[0]).startswith('SRM')}
    for name, r in panels.items():
        at.panel(name, r)
    controls = [r for r in ctrls.records() if r[20] == INGAME_FORM]
    for r in controls:
        at.control(DB.s(r[0]), r)
    print(f'  interface of a match at {k * 100:.0f}%: {len(panels)} panels and {len(controls)} controls placed, match information {at.info * SCREEN_W:.0f} px wide')


QUEUE_FONT_SCALE = 1.4


def queue_font(fonts, ctrls):
    """3.9: clearer production queues. The number on a Train/Research button (how many are queued) is
    drawn in the buttons' small shadowed font; those buttons get their own copy of it, 1.4 times larger
    (bold, with the shadow), so the queue reads at a glance. Runs after scale_fonts (sizes in pixels).
    Also used on finished interface sets by tools/queue_font.py."""
    recs = fonts.groups[0]
    btn = [r for r in ctrls.records() if r[20] == INGAME_FORM and DB.s(r[0]).startswith('SRMTrain/Research Button')]
    if not btn:
        return 0
    by_id = {r[2]: r for r in recs if r[2] >= 0}
    if any(DB.s(r[0]).startswith('Queue ') for r in recs):
        return 0                                       # done already
    src = by_id[btn[0][34]]
    size = len(recs[0][0])
    new = list(src)
    new[0] = DB.mk(('Queue ' + DB.s(src[0]))[:size - 1], size)
    new[1], new[2] = max(r[1] for r in recs) + 1, max(by_id) + 1
    new[4] = max(1, round(src[4] * QUEUE_FONT_SCALE))
    new[6], new[9] = 1, 1                              # bold, shadow
    recs.append(new)
    for r in btn:
        r[34] = new[2]
    print(f'  production queues: {len(btn)} Train/Research buttons use a {new[4]} px queue font (was {src[4]} px)')
    return len(btn)


def scale_fonts(fonts, ctrls, hud=1.0):
    """All fonts x FONT_SCALE. With a larger HUD (v2.7) the in-game HUD gets its own copies of the
    fonts it uses, sized with the HUD, while menu text grows only half as much: the menus' boxes
    and lists were laid out for the normal size."""
    menu = 1 + (hud - 1) * 0.5
    recs = fonts.groups[0]
    orig = {id(r): r[4] for r in recs}
    for r in recs:
        if r[4] > 0:
            r[4] = max(1, round(r[4] * FONT_SCALE * menu))
    if abs(hud - 1) < 1e-6:
        return
    by_id = {r[2]: r for r in recs if r[2] >= 0}
    used = sorted({r[34] for r in ctrls.records() if r[20] == INGAME_FORM and r[34] > 0})
    next_id = max(by_id) + 1
    next_seq = max(r[1] for r in recs) + 1
    size = len(recs[0][0])
    remap = {}
    for fid in used:
        src = by_id[fid]
        new = list(src)
        new[0] = DB.mk(('HUD ' + DB.s(src[0]))[:size - 1], size)
        new[1], new[2] = next_seq, next_id
        new[4] = max(1, round(orig[id(src)] * FONT_SCALE * hud))
        recs.append(new)
        remap[fid] = next_id
        next_id += 1
        next_seq += 1
    n = 0
    for r in ctrls.records():
        if r[20] == INGAME_FORM and r[34] in remap:
            r[34] = remap[r[34]]
            n += 1
    print(f'  fonts: menus x{menu:.3f}, in-game HUD x{hud:.2f} ({len(remap)} HUD fonts, {n} controls)')


def replace_line(text, pattern, new):
    """the one line that `pattern` matches from its start to its end becomes `new`, with the line end it had"""
    text, n = re.subn(r'(?m)^' + pattern + r'(?=\r?$)', lambda m: m.expand(new) if m.groups() else new, text)
    if n != 1:
        raise SystemExit(f'{n} lines match "{pattern}" where one is expected: is this the original file?')
    return text


def write_lobby_cfg(src, dst):
    """The Sierra (WON) lobby servers were shut down in 2008. Trying them can hang the Multiplayer
    screen for a long time, so point the lobby at this PC: it fails at once and offers
    'Other Multiplayer' (LAN / Direct Connect), which still works."""
    with open(src, 'rb') as f:
        t = f.read().decode('latin-1')
    short = NAMES['EEP_SHORT']
    t = replace_line(t, r'DirServer:.*?', f'DirServer: 127.0.0.1:15101\t// {short}: Sierra servers are offline')
    t = replace_line(t, r'CheckForInternet:.*?', f'CheckForInternet: false\t// {short}')
    with open(dst, 'wb') as f:
        f.write(t.encode('latin-1'))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('out')
    ap.add_argument('--only', nargs='*', help='only these background atlases (lowercase, e.g. textures\\mainmenuback)')
    ap.add_argument('--preview')
    ap.add_argument('--no-backgrounds', action='store_true')
    ap.add_argument('--hd', help='folder with AI-upscaled textures (hdtex.py output) to include')
    ap.add_argument('--hud', type=float, default=1.0, help='HUD and text size, e.g. 0.9 or 1.15')
    ap.add_argument('--screen', default='2560x1440', help='3.1: screen size, e.g. 1920x1080, 3440x1440, 3840x2160')
    a = ap.parse_args()
    sw, sh = (int(v) for v in a.screen.lower().split('x'))
    set_screen(sw, sh)
    print(f'  screen {sw}x{sh}: menus squeezed to {SQUEEZE:.3f}, fonts x{FONT_SCALE:.3f}')
    out = a.out
    os.makedirs(f'{out}/Data/db', exist_ok=True)
    back = DB(unpacked('db/dbuiback.dat'))
    ctrls = DB(unpacked('db/dbuicontrols.dat'))
    forms = DB(unpacked('db/dbuiforms.dat'))
    fonts = DB(unpacked('db/dbuifonts.dat'))
    if SCREEN_W / SCREEN_H > 16 / 9 + 0.01:
        import widescreen
        widescreen.W = SCREEN_W * 1440 // SCREEN_H                    # the ultrawide backgrounds
    if not a.no_backgrounds:
        build_backgrounds(back, forms, out, set(a.only) if a.only else None, a.preview)
    editor_ground(f'{out}/Data/Textures/{TEX}edstone.sst')
    n = double_coords(back, ctrls, TEX)
    print(f'  {n} places in the art doubled (src/art.py makes it)')
    squeeze_ui(back, ctrls, forms)
    video_lists(ctrls)
    size_dropdowns(ctrls)
    layout_hud(back, ctrls, a.hud)
    scale_fonts(fonts, ctrls, a.hud)
    civ_font(fonts, ctrls, a.hud if conquest() else 0.0)
    dropdown_fonts(fonts, ctrls, forms, SCREEN_H)
    queue_font(fonts, ctrls)                            # 3.9
    if a.hd:
        import shutil as _sh
        src = os.path.join(a.hd, 'Data', 'Textures')
        k = 0
        for f in os.listdir(src):
            if not os.path.exists(os.path.join(out, 'Data', 'Textures', f)):
                _sh.copy2(os.path.join(src, f), os.path.join(out, 'Data', 'Textures', f))
                k += 1
        print(f'  Ultra HD: {k} AI-upscaled icons and world textures added')
    for d, n in ((back, 'dbuiback'), (ctrls, 'dbuicontrols'), (forms, 'dbuiforms'), (fonts, 'dbuifonts')):
        d.save(f'{out}/Data/db/{n}.dat')
    write_lobby_cfg(f'{need("EEP_GAME")}/WONLobby.cfg', f'{out}/WONLobby.cfg')
    print('built', out)


if __name__ == '__main__':
    main()
