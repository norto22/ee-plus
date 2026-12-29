"""The drop-down boxes of the menus: as high as their text, and the text as large as the labels beside it."""
from eedb import DB

DROPDOWN = 4                         # a control's type
AS_HIGH_AS_TEXT = 0x100              # in field 73: a closed drop-down box is as high as its text and borders
CELL = 1.207                                      # the height of a line of Tahoma for each pixel of its size


def size_dropdowns(ctrls):
    """The engine makes a closed drop-down box 20 pixels high on every screen, too low for larger text, unless its
    record asks for the height of its text (as the original's list of video cards does): they all ask for it.
    The engine then also fits their font to the screen itself: see dropdown_fonts.
    Where an open list goes is the engine's own work: up when there is more room, never past the screen."""
    boxes = [r for r in ctrls.records() if r[22] == DROPDOWN]
    for r in boxes:
        r[73] |= AS_HIGH_AS_TEXT
    print(f'  {len(boxes)} drop-down boxes as high as their text')


def fitted_size(size, design_h, screen_h):
    """The font size the engine makes of this one in a control that asks for it (Low-Level Engine 0x10069fa5 and
    0x1006f179): the font's height grows with the screen's lines, and three quarters of that, plus one, is the size."""
    return int(int(size * CELL) * screen_h / design_h) * 3 // 4 + 1


def dropdown_fonts(fonts, ctrls, forms, screen_h):
    """Drop-down boxes get their own fonts, so small that the engine's own enlarging ends at the size of the other
    text (scale_fonts, which runs first). With the same fonts they would be enlarged twice."""
    recs = fonts.groups[0]
    by_id = {r[2]: r for r in recs if r[2] >= 0}
    lines = {r[3]: r[11] for r in forms.records()}
    size, made = len(recs[0][0]), {}
    for r in ctrls.records():
        if r[22] != DROPDOWN or r[34] not in by_id:
            continue
        key = r[34], lines[r[20]]
        if key not in made:
            src = by_id[r[34]]
            new = list(src)
            new[0] = DB.mk(f'List {key[1]} {DB.s(src[0])}'[:size - 1], size)
            new[1], new[2] = max(f[1] for f in recs) + 1, max(f[2] for f in recs) + 1
            new[4] = max((n for n in range(1, src[4] + 1) if fitted_size(n, key[1], screen_h) <= src[4]), default=1)
            recs.append(new)
            made[key] = new[2]
        r[34] = made[key]
    print(f'  {len(made)} fonts for drop-down boxes')
