"""The interface tables: src/eedb.py reads and writes them, src/build_mod.py moves and scales what is in them.
The layouts below have the sizes of the game's; every record is made up."""
import struct
import sys
import types

import numpy as np
import pytest
from PIL import Image

import build_mod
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
    for name in ('SCREEN_W', 'SCREEN_H', 'SQUEEZE', 'FONT_SCALE', 'CIV_SQUEEZE', 'BG_PREFIX', 'EPOCH_HUD'):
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
    assert [(round(r[14], 4), round(r[15], 4)) for r in ctrls.records()] == [(0.125, 0.875), (0.275, 0.425), (0.0, 1.0), (0.2, 0.4), (0.0, 1.0)]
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


def hud(tmp_path):
    def b(name, x0, x1, y0, y1):
        return record('dbuiback.dat', name, _2=y0, _3=y1, _4=x0, _5=x1, _6=1.0, _7=1.0)
    back = table(tmp_path, 'dbuiback.dat', [
        b('SRM Minimap BG Left', 0.83, 0.84, 0.75, 0.9), b('SRM Minimap Bottom BookEnd Left Edge', 0.83, 0.84, 0.9, 1.0), b('SRM Saved Groups End', 0.7, 0.8, 0.9, 0.95),
        b('SRM Resource Bar', 0.3, 0.7, 0.9, 0.95), b('SRM Top Bar Tileable', 0.0, 1.0, 0.0, 0.05), b('Menu', 0.3, 0.7, 0.9, 0.95)])
    ctrls = table(tmp_path, 'dbuicontrols.dat', [
        control('bottom', build_mod.INGAME_FORM, 0.4, 0.6, 0.9, 1.0), control('top', build_mod.INGAME_FORM, 0.4, 0.6, 0.0, 0.1), control('menu', 5, 0.4, 0.6, 0.9, 1.0)])
    return back, ctrls


def test_the_hud_grows_from_its_screen_edges(tmp_path):
    back, ctrls = hud(tmp_path)
    build_mod.scale_hud(back, ctrls, 1.1)
    c = [[round(v, 4) for v in r[14:18]] for r in ctrls.records()]
    assert c == [[0.39, 0.61, 1.0, 0.89], [0.39, 0.61, 0.11, 0.0], [0.4, 0.6, 1.0, 0.9]]
    by = {DB.s(r[0]): [round(v, 4) for v in r[2:6]] for r in back.records()}
    assert by['SRM Resource Bar'] == [0.89, 0.945, 0.28, 0.72]
    assert by['SRM Top Bar Tileable'] == [0.0, 0.055, 0.0, 1.0]
    assert by['SRM Minimap BG Left'] == [0.74, 0.89, 0.83, 0.84]           # the engine's map has a fixed size: only moved
    assert by['SRM Saved Groups End'] == [0.89, 0.945, 0.72, 0.831]        # still from the bar to the map
    assert by['Menu'] == [0.9, 0.95, 0.3, 0.7]


def test_the_normal_hud_size_changes_nothing(tmp_path):
    back, ctrls = hud(tmp_path)
    before = back.to_bytes(), ctrls.to_bytes()
    build_mod.scale_hud(back, ctrls, 1.0)
    assert (back.to_bytes(), ctrls.to_bytes()) == before


# ---- build_mod: menu backgrounds, the lobby's files
def test_a_missing_menu_background_stops_the_build(tmp_path, monkeypatch, capsys):
    monkeypatch.setenv('EEP_UNPACKED', str(tmp_path / 'unpacked'))
    monkeypatch.setitem(sys.modules, 'theme', types.SimpleNamespace(SCREENS={'textures\\main': None, 'button': None}))
    monkeypatch.setitem(sys.modules, 'widescreen', types.SimpleNamespace(widescreen=lambda img: img))
    back = table(tmp_path, 'dbuiback.dat', [record('dbuiback.dat', 'main', _1=DB.mk('Textures\\Main'), _14=600, _15=800, _17=0, _18=3, _19=0, _20=3, _21=4, _22=3)])
    with pytest.raises(SystemExit, match='textures.main'):
        build_mod.build_backgrounds(back, str(tmp_path / 'out'))
    assert 'Main skipped' in capsys.readouterr().out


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


def test_an_unknown_lobby_skin_stops_the_build():
    keys = ('Scrollbar', 'Back', 'Hilight', '3DFace', '3DShadow', '3DHilight', '3DDarkShadow', 'GrayText', 'ToolTipBack')
    skin = ''.join(f'\t{k}:\t123456\r\n' for k in keys) + 'Define: LoginTitleColor FFFF55\r\n'
    new = build_mod.lobby_skin(skin)
    assert '123456' not in new and 'F0C46C' in new and new.count('\r\n') == 10
    with pytest.raises(SystemExit):
        build_mod.lobby_skin(skin.replace('\tGrayText', '\tGreyText'))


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
