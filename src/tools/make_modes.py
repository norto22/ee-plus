#!/usr/bin/env python3
# usage: make_modes.py <out dir> <the game's Data\\Random Map Scripts\\Common>
"""3.9.8: the game modes' starting-units scripts, made from the game's own two files.
out: <dir>/<Mode>/Common Initial Units.rmv and Tourney Common Initial Units.rmv"""
import os, re, sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
from product import NAMES  # noqa: E402

NAME = NAMES['EEP_NAME']
KING = 'h1-4AlexandertheGreat(heal)'

FAST = f'''
// {NAME} Fast Start: the town is already built: three houses and a barracks (PlaceUnit: tiles from the
// player's start, like the Capitol; the citizens are the game's own, as many as the setup screen gives)
PlaceUnit				(bHouse,		5.5,	-1)
PlaceUnit				(bHouse,		-1,		5.5)
PlaceUnit				(bHouse,		-6.5,	-1)
PlaceUnit				(bBarracks,		-6.5,	5)
'''
REGICIDE = f'''
// {NAME} Regicide: the king. If he falls, his player is out.
PlaceUnit				({KING},	-2.5,	1.5,	180)
'''


def body(txt):
    i = txt.index('// Initial units')
    j = txt.rindex('#endif')
    return txt[:i], txt[i:j], txt[j:]


NOMAD_SPOTS = [(-9, -4), (8, -6), (-3, 10), (11, 5), (-11, 6), (2, -11), (6, 9), (-7, -10), (12, -2), (-12, -1),
               (4, 12), (-5, 12), (9, -10), (-10, -8), (13, 8), (-2, -13), (-13, 9), (7, 13), (11, -9), (-8, 13)]


def nomad(units):
    """no Capitol; the citizens one by one around the start, 3 to 7 tiles away"""
    out, k = [], 0
    for l in units.splitlines():
        m = re.match(r'\s*PlaceUnit\s*\(\s*(\w+)\s*,', l)
        if m and m.group(1) == 'bCapitol':
            out.append(f'// {NAME} Nomad: no Capitol, no Town Center: settle where you like')
            continue
        if m:
            x, y = NOMAD_SPOTS[k % len(NOMAD_SPOTS)]; k += 1
            x, y = round(x / 2, 1), round(y / 2, 1)   # 3 to 7 tiles: farther and the game drops them
            out.append(f'PlaceUnit\t\t\t\t({m.group(1)},\t{x},\t{y},\t{(k * 47) % 360})')
            continue
        out.append(l)
    return '\n'.join(out) + '\n'


def make(out, src):
    for name in ('Common Initial Units.rmv', 'Tourney Common Initial Units.rmv'):
        txt = open(os.path.join(src, name), encoding='latin-1').read()
        head, units, tail = body(txt)
        modes = {'FastStart': head + units + FAST + tail,
                 'Nomad': head + nomad(units) + tail,
                 'Regicide': head + units + REGICIDE + tail}
        for mode, t in modes.items():
            os.makedirs(os.path.join(out, mode), exist_ok=True)
            open(os.path.join(out, mode, name), 'w', encoding='latin-1', newline='\r\n').write(t.replace('\r\n', '\n'))
    print('written to', out)


if __name__ == '__main__':
    if len(sys.argv) != 3:
        raise SystemExit('usage: make_modes.py <out dir> <the game\'s Data\\Random Map Scripts\\Common>')
    make(sys.argv[1], sys.argv[2])
