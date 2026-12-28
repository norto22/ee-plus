import os
import sys
import types

import pytest
from PIL import Image

import make
import make_modes
import rules_mod
import techtree
from sst import read_sst, sst_to_image, stitch
from sstwrite import write_sst, write_tiles

HERE = os.path.dirname(os.path.abspath(__file__))
MODES = os.path.join(HERE, '..', 'fixtures', 'expected-modes')


def picture(mode, size):
    img = Image.new(mode, size)
    img.putdata([tuple((x * 7 + y * 13 + c * 50) % 256 for c in range(len(mode))) for y in range(size[1]) for x in range(size[0])])
    return img


@pytest.mark.parametrize('mode', ['RGB', 'RGBA'])
def test_texture_written_then_read_is_the_same_picture(tmp_path, mode):
    img = picture(mode, (37, 20))
    write_sst(tmp_path / 'a.sst', img)
    header, back = sst_to_image(tmp_path / 'a.sst')
    assert (header['x'], header['y']) == img.size
    assert back.convert(mode).tobytes() == img.tobytes()


def test_big_picture_in_tiles_comes_back_whole(tmp_path):
    img = picture('RGB', (600, 300))
    assert write_tiles(img, tmp_path, 'big') == (3, 2)
    whole = stitch(tmp_path, 'big', 2, 3)
    assert whole.size == (768, 512)
    assert whole.crop((0, 0, 600, 300)).convert('RGB').tobytes() == img.tobytes()
    assert read_sst(tmp_path / 'big_1_1.sst')[0]['x'] == 256


def test_tech_tree_read_then_written_is_the_same_file(tmp_path):
    techtree.write(make.techs(), tmp_path / 'a.dat')
    techtree.write(techtree.read(tmp_path / 'a.dat'), tmp_path / 'b.dat')
    assert (tmp_path / 'a.dat').read_bytes() == (tmp_path / 'b.dat').read_bytes()
    assert techtree.read(tmp_path / 'b.dat') == make.techs()


def test_engineer_rules_change_exactly_three_techs(tmp_path):
    techtree.write(make.techs(), tmp_path / 'in.dat')
    rules_mod.engineer_rules(tmp_path / 'in.dat', tmp_path / 'out.dat')
    names = [f[0] for f in techtree.fields()]
    changed = {}
    for a, b in zip(sum(make.techs(), []), sum(techtree.read(tmp_path / 'out.dat'), [])):
        assert a[1] == b[1]
        diff = {n: y for n, x, y in zip(names, a[0], b[0]) if x != y}
        if diff:
            changed[a[0][names.index('ID')]] = diff
    assert changed == {10016: {'Only in scenario': 0, 'Ending epoch': 14},
                       10011: {'Only in scenario': 0},
                       10019: {'Only in scenario': 0, 'Stone cost': 100, 'Iron cost': 30, 'Build time': 45000}}


def test_engineer_rules_write_nothing_when_a_tech_is_missing(tmp_path):
    """another mod's tech tree without the Pillbox: a half-changed file must not reach the package"""
    groups = [[t for t in g if 10019 not in t[0]] for g in make.techs()]
    assert sum(map(len, groups)) == sum(map(len, make.techs())) - 1
    techtree.write(groups, tmp_path / 'in.dat')
    with pytest.raises(AssertionError):
        rules_mod.engineer_rules(tmp_path / 'in.dat', tmp_path / 'out.dat')
    assert not (tmp_path / 'out.dat').exists()


@pytest.mark.parametrize('mode', ['FastStart', 'Nomad', 'Regicide'])
@pytest.mark.parametrize('name', ['Common Initial Units.rmv', 'Tourney Common Initial Units.rmv'])
def test_mode_scripts_come_out_as_in_3_10_0(tmp_path, mode, name):
    """expected-modes/ was written by the 3.10.0 make_modes.py from the same made-up scripts"""
    make_modes.make(tmp_path, make.MAPS)
    with open(os.path.join(MODES, mode, name), 'rb') as f:
        old = f.read().replace(b'// Re-Vision ', b'// EE+ ')
    assert (tmp_path / mode / name).read_bytes() == old


def test_every_interface_picture_is_drawn(tmp_path, monkeypatch):
    """the theme asks the browser for each picture once; a stand-in takes the browser's place"""
    sys.path.insert(0, os.path.join(HERE, '..', '..', 'src', 'theme'))
    drawn = []

    class Page:
        def screenshot(self, path, clip, **_):
            drawn.append(path)
            Image.new('RGBA', (int(clip['width']), int(clip['height']))).save(path)

        def __getattr__(self, _):
            return lambda *a, **k: None

    class Browser:
        def __enter__(self):
            page = types.SimpleNamespace(new_page=Page, close=lambda: None)
            return types.SimpleNamespace(chromium=types.SimpleNamespace(launch=lambda: page))

        def __exit__(self, *_):
            return False
    fake = types.ModuleType('playwright.sync_api')
    fake.sync_playwright = Browser
    monkeypatch.setitem(sys.modules, 'playwright', types.ModuleType('playwright'))
    monkeypatch.setitem(sys.modules, 'playwright.sync_api', fake)
    import theme
    monkeypatch.setattr(theme, 'W', 64, raising=False)
    monkeypatch.setattr(theme, 'H', 36, raising=False)
    paths = theme.render_all(str(tmp_path))
    assert len(drawn) > 20 and all(os.path.isfile(p) for p in paths.values())
