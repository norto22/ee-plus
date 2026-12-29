"""The game's own interface art, twice as large.

The game changes the interface of a match with the ages: five sets of two pictures (ingamebackground_01a/b ... 05a/b),
swapped by their names. Each stays what it is, at 512 x 512 instead of 256 x 256. The buttons' pictures get new names,
because the engine also draws from the originals by itself, with places it knows by heart.

usage: art.py <out-folder>"""
import concurrent.futures
import os
import sys

from eedb import DB
from paths import need
from product import NAMES
from sst import sst_to_image
from sstwrite import write_sst

HUD_SETS = range(1, 6)
SCREENS = {                                # the menu backgrounds the game has to have
    'textures\\mainmenuback',
    'textures\\splash',
    'textures\\singleplayer',
    'textures\\civbuilder_back',
    'textures\\formback',
    'textures\\gametools',
    'textures\\multiplayer',
    'textures\\gamesettings',
    'textures\\eebackground',
    'textures\\camped',
    'textures\\post game victory',
    'textures\\post game defeat',
}
CONTROL_ART = {                            # the picture a control names: the name of its larger copy
    'topbuttons': 'topbuttons',
    'mgbevels': 'bevels',
    'se buttons': 'editorbuttons',
    'civ buttons_01': 'civbuttons1',
    'civ buttons_02': 'civbuttons2',
    'act_borderup': 'ringup',
    'act_borderdown': 'ringdown',
    'eegenericbutton': 'button',
    'eegenericbutton2': 'buttonround',
    'eegenericbutton_gold': 'buttongold',
}


def twice(name):
    from upscale import upscale                             # OpenCV: only where a picture is made
    return upscale(sst_to_image(f'{need("EEP_UNPACKED")}/textures/{name}.sst')[1], 'edsr', 2)


def make(job):
    name, mode, path = job
    write_sst(path, twice(name).convert(mode))


def jobs(folder, prefix):
    """(picture of the game, its mode, the file it becomes); the 'b' pictures have no holes in the original either"""
    hud = [(f'ingamebackground_0{n}{part}', mode) for n in HUD_SETS for part, mode in (('a', 'RGBA'), ('b', 'RGB'))]
    return [(n, mode, f'{folder}/{n}.sst') for n, mode in hud] + [(n, 'RGBA', f'{folder}/{prefix}{new}.sst') for n, new in CONTROL_ART.items()]


def span(a, b):
    """two edges in the larger picture; a mirrored piece starts at its last pixel and ends one before its first"""
    return (a * 2, b * 2) if a <= b else (a * 2 + 1, b * 2 + 1)


def control_art(r):
    """the names of a control's two pictures when art.py makes them larger, else nothing"""
    names = [DB.s(r[i]).lower().rpartition('\\')[2] for i in (1, 2)]
    if r[20] <= 0 or not any(r[39:47]):
        return None
    ours = names[0] in CONTROL_ART and (not names[1] or names[1] in CONTROL_ART)
    return names if ours or 'ingamebackground' in names[0] else None


def double_coords(back, ctrls, prefix):
    """every place in a picture that is now twice as large; the controls get the larger copies' names"""
    n = 0
    for r in back.records():
        if 'ingamebackground' in DB.s(r[1]).lower():
            (r[13], r[15]), (r[12], r[14]) = span(r[13], r[15]), span(r[12], r[14])
            n += 1
    for r in ctrls.records():
        names = control_art(r)
        if not names:
            continue
        for i in (39, 41, 43, 45):                              # x0 x1, y0 y1, and the same for the pressed button
            r[i], r[i + 1] = span(r[i], r[i + 1])
        for i, name in enumerate(names, 1):
            if name in CONTROL_ART:                             # the panels' own pictures keep their names
                r[i] = DB.mk('textures\\' + prefix + CONTROL_ART[name])
        n += 1
    return n


def main(folder):
    os.makedirs(folder, exist_ok=True)
    todo = jobs(folder, NAMES['EEP_TEX_PREFIX'])
    with concurrent.futures.ProcessPoolExecutor(min(4, os.cpu_count() or 1)) as pool:       # a minute each
        list(pool.map(make, todo))
    print(f'  {len(todo)} pictures of the interface of a match and its buttons, twice as large')


if __name__ == '__main__':
    main(sys.argv[1])
