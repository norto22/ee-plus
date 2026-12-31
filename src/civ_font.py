"""The font of the two lists of the Civilization Builder (build_mod.py)."""
from eedb import DB

CIV_LISTS = ('CB Available Bonuses List Box', 'CB Purchased Bonuses List Box')
CIV_FONT_SCALE = 0.74                # "10% Area Effect Conversion" ends before the column of the costs
CONQUEST_SCALE = 0.87                # there "Just In Time Manufacturing (Ages: all)" still touched its cost


def civ_font(fonts, ctrls, conquest_hud=0.0):
    """The lists of the Civilization Builder: the program draws a bonus from the left, set in by eight spaces, and its
    cost from the right over it, so with the larger text a long name ran into its cost. They get a font of their own
    that keeps the longest name out of the costs. Runs after scale_fonts.
    conquest_hud: the HUD size when the data is The Art of Conquest's. Its screen is the game's own (EE+ has no page
    for it there), so the growth of the menus' text with the HUD is taken back: the columns stay as wide as they are."""
    recs = fonts.groups[0]
    boxes = [r for r in ctrls.records() if DB.s(r[0]) in CIV_LISTS]
    src = next(r for r in recs if r[2] == boxes[0][34])
    new = list(src)
    new[0] = DB.mk(('Civ bonuses ' + DB.s(src[0]))[:len(src[0]) - 1], len(src[0]))
    new[1], new[2] = max(r[1] for r in recs) + 1, max(r[2] for r in recs) + 1
    scale = CIV_FONT_SCALE
    if conquest_hud:
        scale *= CONQUEST_SCALE / max(1, 1 + (conquest_hud - 1) * 0.5)
    new[4] = max(1, int(src[4] * scale))
    recs.append(new)
    for r in boxes:
        r[34] = new[2]
