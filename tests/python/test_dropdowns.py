"""Drop-down boxes: each is as high as its text, and the text as large as the labels beside it, at every size.
The engine's own arithmetic (Low-Level Engine 0x10068b6c and 0x10069fa5) is dropdowns.fitted_size."""
import pytest

import build_mod
import dropdowns
from eedb import DB
from test_build_mod import SIZES, control, layouts, record, table  # noqa: F401  (layouts: the made-up tables' fixture)

ROW = 0.0391                              # from one player's box to the next on the game setup screen, of the screen's lines


def lists(tmp_path, w, h, k):
    """the players' boxes under each other, a label beside them and the original's one box that already asked for it"""
    build_mod.set_screen(w, h)
    ctrls = table(tmp_path, 'dbuicontrols.dat', [control(f'Player {i}', 26, 0.1, 0.3, 0.1 + i * ROW, 0.4 + i * ROW, kind=dropdowns.DROPDOWN, _34=1) for i in range(8)]
                  + [control('Label', 26, 0.1, 0.3, kind=15, _34=1), control('Cards', 5, 0.1, 0.3, kind=dropdowns.DROPDOWN, _34=2, _73=0x100),
                     control('Army', build_mod.INGAME_FORM, 0.1, 0.3, kind=dropdowns.DROPDOWN, _34=1)])
    fonts = table(tmp_path, 'dbuifonts.dat', [record('dbuifonts.dat', n, _1=i, _2=i, _4=px) for i, (n, px) in enumerate([('none', 0), ('Tahoma 14', 14), ('Tahoma 16', 16)])])
    forms = table(tmp_path, 'dbuiforms.dat', [record('dbuiforms.dat', n, _3=i, _11=lines) for n, i, lines in (('Setup', 26, 768), ('Settings', 5, 768), ('Match', build_mod.INGAME_FORM, 1200))])
    dropdowns.size_dropdowns(ctrls)
    build_mod.scale_fonts(fonts, ctrls, k)
    dropdowns.dropdown_fonts(fonts, ctrls, forms, h)
    size = {r[2]: r[4] for r in fonts.records()}
    lines = {r[3]: r[11] for r in forms.records()}
    boxes = {DB.s(r[0]): (r[17] * h, dropdowns.fitted_size(size[r[34]], lines[r[20]], h), r) for r in ctrls.records() if r[22] == dropdowns.DROPDOWN}
    label = next(size[r[34]] for r in ctrls.records() if r[22] == 15)
    return boxes, label


@pytest.mark.parametrize('w, h, k', SIZES)
def test_no_closed_box_reaches_the_next_one(tmp_path, w, h, k):
    boxes, _ = lists(tmp_path, w, h, k)
    rows = sorted(v[:2] for n, v in boxes.items() if n.startswith('Player'))
    for (y, size), (below, _) in zip(rows, rows[1:]):
        assert y + int(size * dropdowns.CELL) + 1 + 4 <= below              # a line of text and two borders of two pixels


@pytest.mark.parametrize('w, h, k', SIZES)
def test_their_text_is_as_large_as_the_labels(tmp_path, w, h, k):
    boxes, label = lists(tmp_path, w, h, k)
    size = boxes['Player 0'][1]
    assert label * 0.85 <= size <= label


def test_every_box_asks_for_the_height_of_its_text_and_keeps_the_rest(tmp_path):
    boxes, _ = lists(tmp_path, 2560, 1440, 1.0)
    assert all(r[73] == dropdowns.AS_HIGH_AS_TEXT for _, _, r in boxes.values())
