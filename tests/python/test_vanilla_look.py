"""The look of the original game: its own art in every age, and no colour of the navy theme left"""
import re

import pytest

import art
import checks
from eedb import DB
from test_build_mod import control, layouts, record, table  # noqa: F401  (layouts: the made-up tables' fixture)


def test_every_age_keeps_its_own_art_set():
    """the engine swaps the five sets by file name: each is made from itself and keeps its name"""
    made = {path: name for name, _, path in art.jobs('out', 'x_')}
    for n in range(1, 6):
        for part in 'ab':
            assert made[f'out/ingamebackground_0{n}{part}.sst'] == f'ingamebackground_0{n}{part}'


def test_the_places_in_the_larger_art_are_doubled(tmp_path):
    back = table(tmp_path, 'dbuiback.dat', [record('dbuiback.dat', 'SRM piece', _1=DB.mk('Textures\\ingamebackground_01a'), _12=9, _13=0, _14=19, _15=10),
                                            record('dbuiback.dat', 'menu', _1=DB.mk('Textures\\mainmenuback'), _12=9, _13=0, _14=19, _15=10)])
    ctrls = table(tmp_path, 'dbuicontrols.dat', [control('plain', 5, 0, 1)])
    art.double_coords(back, ctrls, 'x_')
    piece, menu = back.records()
    assert piece[12:16] == [18, 0, 38, 20]
    assert menu[12:16] == [9, 0, 19, 10]


def test_no_colour_of_the_old_theme_is_drawn():
    assert checks.look_check() == []


@pytest.mark.parametrize('value', ['0x0c1729', '0xff5dc8d2', 'RGB(12, 23, 41)', '#5DC8D2'])
def test_a_navy_value_put_back_is_named(monkeypatch, value):
    real = checks.text
    monkeypatch.setattr(checks, 'text', lambda p: real(p) + f'\nint x = {value};\n' if p == 'src/renderer/panel.c' else real(p))
    bad = checks.look_check()
    assert len(bad) == 1 and re.match(r'src/renderer/panel\.c:\d+: ' + re.escape(value), bad[0])
