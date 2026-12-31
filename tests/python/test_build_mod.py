"""The interface tables: src/eedb.py reads and writes them, src/build_mod.py moves and scales what is in them.
The layouts below have the sizes of the game's; every record is made up."""
import struct
import sys
import types

import numpy as np
import pytest
from PIL import Image

import build_mod
import civ_font
import eedb
import techtree
from eedb import DB

S, F, N, B, L = (100, 'STRING'), (4, 'FLOAT'), (4, 'INTEGER'), (1, 'BOOLEAN'), (4, 'LINK')
LAYOUT = {'dbuiback.dat': [S] * 2 + [F] * 7 + [N] * 2 + [L] + [N] * 15 + [B] * 4 + [N],
          'dbuicontrols.dat': [S] * 6 + [F] * 12 + [N] * 2 + [L] + [N] * 48 + [B] * 4 + [N],
          'dbuiforms.dat': [S] * 2 + [N] * 4 + [F] * 4 + [N] * 8 + [B] * 4,
          'dbuifonts.dat': [S] + [N] * 5 + [B] * 4 + [N]}


@pytest.fixture(autouse=True)
def layouts(tmp_path, monkeypatch):
    d = tmp_path / 'dats'
    d.mkdir()
    (d / 'common.dats').write_text('Name\t100\tSTRING\tName\n')
    for f, fields in LAYOUT.items():
        rows = [f'{i}\t{size}\t{typ}\tfield {i}' + ('\tlinked' if typ == 'LINK' else '') for i, (size, typ) in enumerate(fields)]
        (d / (f + 's')).write_text('# made up\n' + '\n'.join(rows) + '\n')
    monkeypatch.setenv('EEP_DATS', str(d))
    for name in ('SCREEN_W', 'SCREEN_H', 'SQUEEZE', 'FONT_SCALE', 'BG_PREFIX'):
        monkeypatch.setattr(build_mod, name, getattr(build_mod, name))
    build_mod.set_screen(2560, 1440)


def record(table, name, **at):
    r = [DB.mk('') if t == 'STRING' else 0.0 if t == 'FLOAT' else 0 for _, t in LAYOUT[table]]
    r[0] = DB.mk(name)
    for k, v in at.items():
        r[int(k[1:])] = v
    return r


def table(tmp_path, name, records):
    path = tmp_path / name
    path.write_bytes(struct.pack('<i', 0))
    db = DB(str(path))
    db.groups = [records]
    return db


# ---- eedb
@pytest.mark.parametrize('name', LAYOUT)
def test_a_table_read_and_written_is_the_same_file(tmp_path, name):
    size = sum(s for s, _ in LAYOUT[name])
    rows = [bytes((i * 7 + k * 13) % 251 % 100 for i in range(size)) for k in range(3)]
    data = struct.pack('<i', 2) + rows[0] + rows[1] + struct.pack('<i', 1) + rows[2]
    (tmp_path / name).write_bytes(data)
    db = DB(str(tmp_path / name))
    assert [len(g) for g in db.groups] == [2, 1]
    db.save(str(tmp_path / 'copy.dat'))
    assert (tmp_path / 'copy.dat').read_bytes() == data


def test_a_cut_off_table_is_refused(tmp_path):
    (tmp_path / 'dbuifonts.dat').write_bytes(struct.pack('<i', 2) + bytes(sum(s for s, _ in LAYOUT['dbuifonts.dat'])) + b'abc')
    with pytest.raises(ValueError, match='ends inside'):
        DB(str(tmp_path / 'dbuifonts.dat'))


def test_a_text_that_does_not_fit_is_refused():
    assert DB.mk('x' * 99) == b'x' * 99 + b'\0'
    with pytest.raises(ValueError, match='too long'):
        DB.mk('x' * 100)


@pytest.mark.parametrize('at, value, says', [(0, b'short', 'bytes instead of 100'), (1, 1 << 40, 'does not fit'), (6, 300, 'does not fit')])
def test_a_wrong_value_never_reaches_the_file(tmp_path, at, value, says):
    r = record('dbuifonts.dat', 'a')
    r[at] = value
    (tmp_path / 'out.dat').write_bytes(b'as it was')
    with pytest.raises(ValueError, match=says):
        table(tmp_path, 'dbuifonts.dat', [r]).save(str(tmp_path / 'out.dat'))
    assert (tmp_path / 'out.dat').read_bytes() == b'as it was'


def test_a_record_with_a_value_too_few_is_refused():
    fields = eedb.load_struct('dbuifonts.dat')
    with pytest.raises(ValueError, match='values for'):
        eedb.pack_record(fields, record('dbuifonts.dat', 'a')[:-1])


def test_the_tech_tree_refuses_a_name_of_the_wrong_length(tmp_path, monkeypatch):
    import make
    monkeypatch.setenv('EEP_DATS', make.HERE + '/dats')
    techtree.fields.cache_clear()
    groups = make.techs()
    techtree.write(groups, str(tmp_path / 't.dat'))
    data = (tmp_path / 't.dat').read_bytes()
    assert techtree.read(str(tmp_path / 't.dat')) == groups
    groups[0][0][0][0] = b'a name of the wrong length'
    with pytest.raises(ValueError):
        techtree.write(groups, str(tmp_path / 't.dat'))
    assert (tmp_path / 't.dat').read_bytes() == data


# ---- build_mod: positions and sizes
def control(name, form, x0, x1, y0=0.0, y1=0.1, kind=1, **at):
    return record('dbuicontrols.dat', name, **{'_14': x0, '_15': x1, '_16': y1, '_17': y0, '_20': form, '_22': kind, **at})


def test_menus_are_squeezed_and_the_world_is_not(tmp_path):
    ctrls = table(tmp_path, 'dbuicontrols.dat', [
        control('menu', 5, 0.0, 1.0), control('hud', build_mod.INGAME_FORM, 0.2, 0.4), control('world', build_mod.INGAME_FORM, 0.0, 1.0),
        control('orders', build_mod.INGAME_FORM, 0.2, 0.4, kind=1007), control('no form', 0, 0.0, 1.0)])
    back = table(tmp_path, 'dbuiback.dat', [])
    forms = table(tmp_path, 'dbuiforms.dat', [record('dbuiforms.dat', 'Some Form', _6=0.0, _7=1.0), record('dbuiforms.dat', 'Scenario Load Screen', _6=0.0, _7=1.0)])
    build_mod.squeeze_ui(back, ctrls, forms)
    assert [(round(r[14], 4), round(r[15], 4)) for r in ctrls.records()] == [(0.125, 0.875), (0.2, 0.4), (0.0, 1.0), (0.2, 0.4), (0.0, 1.0)]      # the match: layout_hud
    assert [(r[6], r[7]) for r in forms.records()] == [(0.125, 0.875), (0.0, 1.0)]


def test_a_wider_screen_squeezes_more():
    build_mod.set_screen(3440, 1440)
    assert build_mod.sq(0.0) == pytest.approx(0.5 - 0.5 * (4 / 3) / (3440 / 1440))
    build_mod.set_screen(3840, 2160)
    assert build_mod.sq(0.0) == pytest.approx(0.125)


def fonts(tmp_path):
    return table(tmp_path, 'dbuifonts.dat', [record('dbuifonts.dat', n, _1=i, _2=i, _4=px) for i, (n, px) in enumerate([('none', 0), ('Tahoma 10', 10), ('T' * 97, 20)])])


def test_fonts_grow_with_the_screen(tmp_path):
    f, c = fonts(tmp_path), table(tmp_path, 'dbuicontrols.dat', [control('hud', build_mod.INGAME_FORM, 0, 1, _34=1)])
    build_mod.scale_fonts(f, c)
    assert [r[4] for r in f.records()] == [0, 16, 33]
    assert len(f.groups[0]) == 3


def test_a_larger_hud_gets_its_own_fonts(tmp_path):
    f = fonts(tmp_path)
    c = table(tmp_path, 'dbuicontrols.dat', [control('hud', build_mod.INGAME_FORM, 0, 1, _34=1), control('long', build_mod.INGAME_FORM, 0, 1, _34=2),
                                             control('menu', 5, 0, 1, _34=1)])
    build_mod.scale_fonts(f, c, 1.2)
    assert [r[4] for r in f.records()] == [0, 18, 36, 20, 40]              # menus x1.65x1.1, then the HUD's x1.65x1.2
    assert [r[34] for r in c.records()] == [3, 4, 1]
    assert DB.s(f.groups[0][3][0]) == 'HUD Tahoma 10'
    f.save(str(tmp_path / 'dbuifonts.dat'))                               # a long name is cut off, never a longer record
    assert [len(r[0]) for r in DB(str(tmp_path / 'dbuifonts.dat')).records()] == [100] * 5


def test_the_builders_lists_get_a_smaller_font_of_their_own(tmp_path):
    """as large as the other text, "Build Time Decrease" ran into its cost"""
    f = fonts(tmp_path)
    c = table(tmp_path, 'dbuicontrols.dat', [control(n, 7, 0, 1, _34=2) for n in civ_font.CIV_LISTS] + [control('other', 7, 0, 1, _34=2)])
    build_mod.scale_fonts(f, c)
    build_mod.civ_font(f, c)
    size = {r[2]: r[4] for r in f.records()}
    lists = [size[r[34]] for r in c.records()]
    assert lists == [24, 24, 33]
    # measured at 3440x1440 (text 100 %): a list starts at 1085, a bonus 145 further, its cost at 1595; the longest name is 540 wide
    k = lists[0] / lists[2]
    assert 1085 + (145 + 540) * k < 1595


def test_in_the_art_of_conquest_a_larger_hud_does_not_grow_the_builders_lists(tmp_path):
    """their columns stay as wide as they are: at HUD 130 the menus' text grows by 15 %, a name ran into its cost"""
    f = fonts(tmp_path)
    c = table(tmp_path, 'dbuicontrols.dat', [control(n, 7, 0, 1, _34=2) for n in civ_font.CIV_LISTS])
    build_mod.scale_fonts(f, c, 1.3)
    build_mod.civ_font(f, c, 1.3)
    size = {r[2]: r[4] for r in f.records()}
    assert [size[r[34]] for r in c.records()] == [21, 21]


SIZES = [(w, h, k) for w, h in ((1920, 1080), (2560, 1440), (3440, 1440), (3840, 2160)) for k in (1.0, 1.15, 1.3)]


def match(tmp_path):
    """some pieces of the interface of a match, where a 4:3 screen has them: x and y are shares of it"""
    def b(name, x0, x1, y0, y1):
        return record('dbuiback.dat', name, _2=y0, _3=y1, _4=x0, _5=x1, _6=1.0, _7=1.0)
    back = table(tmp_path, 'dbuiback.dat', [
        b('SRM Minimap Top Book End Left Edge', 0.80, 0.84, 0.74, 0.80), b('SRM Unit Info Translucent BG', 0.0, 0.4, 0.75, 0.94), b('SRM Unit Icons Left', 0.0, 0.05, 0.95, 1.0),
        b('SRM Top Bar Tileable', 0.0, 1.0, 0.0, 0.03), b('Menu', 0.3, 0.7, 0.9, 0.95)])
    form = build_mod.INGAME_FORM
    ctrls = table(tmp_path, 'dbuicontrols.dat', [
        control('SRMMiniMap*', form, 0.84, 1.0, 0.76, 0.9733), control('SRMSB: Civ Unit Name*', form, 0.05, 0.2, 0.76, 0.8), control('SRMTitle*', form, 0.4, 0.6, 0.0, 0.019),
        control('SRMSB: World*', form, 0.0, 1.0, 0.03, 0.95, kind=1007), control('SRM Large Civ Builder Alert*', form, 0.912, 0.953, 0.65, 0.72), control('menu', 5, 0.4, 0.6, 0.9, 1.0)])
    return back, ctrls


@pytest.mark.parametrize('w, h, k', SIZES)
def test_the_interface_of_a_match_keeps_its_shapes_on_a_wide_screen(tmp_path, w, h, k):
    build_mod.set_screen(w, h)
    back, ctrls = match(tmp_path)
    build_mod.layout_hud(back, ctrls, k)
    at = {DB.s(r[0]): ((r[14] * w, r[15] * w, r[17] * h, r[16] * h) if len(r) > 60 else (r[4] * w, r[5] * w, r[2] * h, r[3] * h)) for t in (ctrls, back) for r in t.records()}
    x0, x1, y0, y1 = at['SRMMiniMap*']
    assert x1 == pytest.approx(w) and (x1 - x0) / (y1 - y0) == pytest.approx(0.16 * 4 / 3 / 0.2133, abs=0.001)          # the map is a square
    post = at['SRM Minimap Top Book End Left Edge']
    assert w - post[1] == pytest.approx(0.16 * h * 4 / 3) and post[1] == pytest.approx(x0)                              # its frame came along
    left = at['SRM Unit Icons Left']
    assert left[0] == 0 and left[1] == pytest.approx(0.05 * h * 4 / 3 * k) and left[3] == pytest.approx(h)
    assert at['SRM Top Bar Tileable'][:2] == (0, w)
    title = at['SRMTitle*']
    assert (title[0] + title[1]) / 2 == pytest.approx(w / 2)
    assert at['SRMSB: World*'][:2] == (0, w)
    assert at['SRM Large Civ Builder Alert*'][0] > w                         # no crown over the ground
    assert at['menu'] == pytest.approx((0.4 * w, 0.6 * w, 0.9 * h, h)) and at['Menu'] == pytest.approx((0.3 * w, 0.7 * w, 0.9 * h, 0.95 * h))


@pytest.mark.parametrize('w, h, k', SIZES)
def test_unit_details_stand_beside_the_match_information(tmp_path, w, h, k):
    build_mod.set_screen(w, h)
    back, ctrls = match(tmp_path)
    build_mod.layout_hud(back, ctrls, k)
    info = build_mod.MatchLayout(k).info * w
    name = next(r for r in ctrls.records() if DB.s(r[0]).startswith('SRMSB: Civ'))
    panel = next(r for r in back.records() if DB.s(r[0]).startswith('SRM Unit Info'))
    assert name[14] * w >= info and panel[4] == 0 and panel[5] > name[15]
    assert info > 0 or (w, k) != (3440, 1.0)                               # the screen of the report has room for both


# ---- build_mod: menu backgrounds, the lobby's files
def test_a_missing_menu_background_stops_the_build(tmp_path, monkeypatch, capsys):
    monkeypatch.setenv('EEP_UNPACKED', str(tmp_path / 'unpacked'))
    monkeypatch.setattr(build_mod, 'SCREENS', {'textures\\main'})
    monkeypatch.setitem(sys.modules, 'widescreen', types.SimpleNamespace(widescreen=lambda img: img))
    back = table(tmp_path, 'dbuiback.dat', [record('dbuiback.dat', 'main', _1=DB.mk('Textures\\Main'), _14=600, _15=800, _17=0, _18=3, _19=0, _20=3, _21=4, _22=3)])
    with pytest.raises(SystemExit, match='textures.main'):
        build_mod.build_backgrounds(back, table(tmp_path, 'dbuiforms.dat', []), str(tmp_path / 'out'))
    assert 'Main skipped' in capsys.readouterr().out


def test_only_the_ground_of_a_whole_screen_is_made_wide(tmp_path, monkeypatch):
    monkeypatch.setenv('EEP_UNPACKED', str(tmp_path / 'unpacked'))
    monkeypatch.setattr(build_mod, 'SCREENS', {'textures\\main'})
    monkeypatch.setattr(build_mod, 'in_game', lambda key: True)
    monkeypatch.setattr(build_mod, 'load_atlas', lambda *a: Image.new('RGB', (4, 3)))
    monkeypatch.setattr(build_mod, 'write_tiles', lambda *a: (10, 6))
    monkeypatch.setitem(sys.modules, 'widescreen', types.SimpleNamespace(widescreen=lambda img: img.resize((16, 9))))
    ground = dict(_6=1.25, _7=1.25, _14=480, _15=640, _17=0, _18=3, _19=0, _20=3, _21=3, _22=2)         # from edge to edge of its form
    back = table(tmp_path, 'dbuiback.dat', [record('dbuiback.dat', 'main', _1=DB.mk('Textures\\Main'), _11=12, **ground),
                                            record('dbuiback.dat', 'game menu', _1=DB.mk('Textures\\Menu'), _11=28, **ground)])
    forms = table(tmp_path, 'dbuiforms.dat', [record('dbuiforms.dat', 'Main Menu', _3=12), record('dbuiforms.dat', 'In-game Options', _3=28, _6=0.225, _7=0.776)])
    main, menu = back.records()
    before = list(menu)
    build_mod.build_backgrounds(back, forms, str(tmp_path / 'out'))
    assert (main[14], main[15], main[21], main[22]) == (9, 16, 10, 6)
    assert menu == before


CFG = '// lobby\r\nDirServer: a.example:15101\t// first\r\nCheckForInternet: true\r\nOther: 1\r\n'


def test_the_lobby_servers_are_switched_off_and_the_line_ends_stay(tmp_path):
    (tmp_path / 'in.cfg').write_bytes(CFG.encode())
    build_mod.write_lobby_cfg(str(tmp_path / 'in.cfg'), str(tmp_path / 'out.cfg'))
    text = (tmp_path / 'out.cfg').read_bytes().decode()
    assert 'DirServer: 127.0.0.1:15101' in text and 'CheckForInternet: false' in text and 'a.example' not in text
    assert text.count('\r\n') == text.count('\n') == 4


@pytest.mark.parametrize('change', [('DirServer', 'Server'), ('CheckForInternet: true', ''), ('Other: 1', 'DirServer: b.example:1')])
def test_an_unknown_lobby_file_stops_the_build(tmp_path, change):
    (tmp_path / 'in.cfg').write_bytes(CFG.replace(*change).encode())
    with pytest.raises(SystemExit, match='where one is expected'):
        build_mod.write_lobby_cfg(str(tmp_path / 'in.cfg'), str(tmp_path / 'out.cfg'))
    assert not (tmp_path / 'out.cfg').exists()


# ---- the pictures
class Model:
    """twice the size, each pixel repeated"""

    def upsample(self, a):
        assert a.dtype == np.uint8
        self.seen = a
        return a.repeat(2, 0).repeat(2, 1)


@pytest.mark.parametrize('mode', ['RGB', 'RGBA'])
def test_a_picture_is_doubled_without_its_added_border(monkeypatch, mode):
    monkeypatch.setitem(sys.modules, 'cv2', types.SimpleNamespace(COLOR_RGB2BGR=0, COLOR_BGR2RGB=1, cvtColor=lambda a, _: a[:, :, ::-1]))
    monkeypatch.delitem(sys.modules, 'upscale', raising=False)
    import upscale
    m = Model()
    monkeypatch.setattr(upscale, 'model', lambda kind, scale: m)
    img = Image.effect_noise((6, 4), 90).convert(mode)
    img.putpixel((0, 0), (200, 10, 30, 255)[:len(mode)])
    out = upscale.upscale(img, 'edsr', 2)
    assert out.mode == mode and out.size == (12, 8)
    assert out.convert('RGB').tobytes() == img.convert('RGB').resize((12, 8), Image.NEAREST).tobytes()
    assert m.seen.shape == (12, 14, 3) and tuple(m.seen[0, 0]) == (30, 10, 200)       # the border repeats the edge
    upscale.upscale(img, 'edsr', 2, wrap=True)
    assert tuple(m.seen[0, 0]) == tuple(np.asarray(img.convert('RGB'))[0, 2][::-1])    # ... or the other side
    monkeypatch.delitem(sys.modules, 'upscale')


def test_the_editor_ground(tmp_path):
    build_mod.editor_ground(str(tmp_path / 'Data/Textures/eepl_edstone.sst'))
    raw = (tmp_path / 'Data/Textures/eepl_edstone.sst').read_bytes()
    assert struct.unpack_from('<II', raw, 6) == (256, 256)
    px = np.frombuffer(raw[15 + 18:], np.uint8).reshape(256, 256, 3)[::-1, :, ::-1].astype(int)   # as seen, red first
    assert tuple(px[1, 0]) == (0x26, 0x25, 0x1f)                                                  # the joint at its head
    stone = px[5:]
    assert abs(stone.mean(axis=(0, 1)) - (0x96, 0x94, 0x87)).max() < 3
    assert abs(stone[:, 0] - stone[:, -1]).mean() < 6                                             # the tiles meet unseen
    build_mod.editor_ground(str(tmp_path / 'again/Data/Textures/eepl_edstone.sst'))
    assert (tmp_path / 'again/Data/Textures/eepl_edstone.sst').read_bytes() == raw
