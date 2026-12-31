"""The wiki's pages (3.13), made from your own copy of the game: every unit, building, technology, age, hero, wonder
and civilization bonus with its price, its numbers, what it is strong and weak against and what it becomes.

Nothing of the game's text goes in: a page holds the IDs of its words, and the game's own Language.dll has them, in the
player's language. Written to <out>: wiki.txt (one line for each page, see line()) and pictures.dat (see pictures()).
usage: gen_wiki.py <out dir> <dbtechtree.dat> <the folder hdtex.py wrote>
       gen_wiki.py --aoc <the same three> <Empire Earth's unpacked folder> <its hdtex.py folder>
from The Art of Conquest's own data (EEP_UNPACKED is its unpacked folder). It has only its new pictures: the rest are
Empire Earth's, as in the game."""
import collections
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import eedb  # noqa: E402
import techtree  # noqa: E402
from paths import need  # noqa: E402
from wiki_links import (  # noqa: E402
    AGE, AGES, BUILDINGS, HEROES, MOST, OBJECT, POWERS, RESEARCH, SHIPS, T_BUTTON, T_FIRST, T_ID, T_LANG, T_LAST, T_OBJ,
    T_SCENARIO, T_TIME, T_TYPE, TECHS, UNITS, WONDER, WONDERS, link_fights, link_upgrades)
from wiki_pictures import picture_names, pictures  # noqa: E402
from wiki_records import effects, events, long_records  # noqa: E402

# the units' groups, in the order of the page: a unit's ObjectType, then the families that have a group of their own
GROUP_OF_TYPE = {7: 0, 5: 1, 3: 2, 8: 3, 4: 5, 6: 6, 9: 7, 1: 8, 2: 1}
TANKS, CYBERS = 4, 9
GROUP_OF_FAMILY = {2: TANKS, 4: TANKS, 32: TANKS, 34: TANKS, 25: CYBERS, 26: CYBERS, 27: CYBERS, 28: CYBERS, 33: CYBERS, 43: CYBERS}
CITIZEN = 32
TOWN = (43, 35, 41)                  # Settlement, Town Center, Capitol: the first becomes the second by its citizens
PREHISTORIC = 9065                   # the first age has no technology that leads to it
FIRST_BONUS, BONUS_NAMES = 6, 29717  # dbcivilization.dat: pairs of share and cost from this column on; their names
LAST_AGE = 13
EFFECT_SIZE = 68                     # a record of dbeffects.dat

# dbobjects.dat
FAMILY, OBJ, STATS, CLASS, BUTTON, LANG, TYPE = 2, 5, (6, 24, 23, 8, 9, 11, 13, 10, 71, 72, 19, 25, 26, 27, 28, 29, 30), 32, 38, 88, 96
ATTACK, SPEED, IS_BUILDING = 24, 13, 226
PRICE = (13, 7, 10, 8, 12)           # food, wood, gold, stone, iron


Game = collections.namedtuple('Game', 'objects events effects families civs')       # the tables, as pages() reads them


class Entry:
    """one page; its lists hold other pages until line() writes their numbers"""

    def __init__(self, kind, lang, **values):
        self.kind, self.lang = kind, lang
        self.group = self.text = self.time = self.obj = self.tech = 0
        self.first, self.last, self.button = 0, LAST_AGE, 0       # read now: The Art of Conquest has one more
        self.price, self.stats = [0] * 5, []
        self.made, self.before, self.after, self.strong, self.weak, self.bonuses = [], [], [], [], [], []
        self.__dict__.update(values)


def the_art_of_conquest():
    """its differences: the Space Age, longer records (what is read here stays where it is) and one more field in the tree"""
    global LAST_AGE, EFFECT_SIZE
    LAST_AGE, EFFECT_SIZE = 14, 88
    fields = techtree.fields()
    techtree.fields = lambda: fields[:39] + [('AOC_EXTRA', 4, 'INTEGER')] + fields[39:]


def is_played(rec, builders, age):
    """a technology a player meets in a match: not the editor's, not another age's copy"""
    name = techtree.name(rec)
    if not name or name.lower().startswith(('zz', 'x ', 'x0', 'x1', 'xsp', 'not used', 'female', '(')):
        return False
    if not builders or rec[T_SCENARIO]:
        return False
    return rec[T_ID] > 0 and rec[T_FIRST] == age


def group_of(obj):
    if obj[FAMILY] in SHIPS:
        return GROUP_OF_TYPE[9]
    return GROUP_OF_FAMILY.get(obj[FAMILY], GROUP_OF_TYPE.get(obj[TYPE], 1))


def stands_still(obj):
    """the game's own mark is missing on gates, which neither move nor fight"""
    return obj[IS_BUILDING] or not obj[SPEED] and obj[ATTACK] <= 0


def object_entry(obj, rec, builders):
    name = techtree.name(rec)
    if rec[T_TYPE] == WONDER:
        kind, text = WONDERS, rec[T_LANG]
    elif name.startswith('h '):
        kind, text = HEROES, rec[T_LANG]
    else:
        kind, text = (BUILDINGS if CITIZEN in builders or stands_still(obj) else UNITS), 0
    return Entry(kind, obj[LANG], text=text, group=group_of(obj) if kind == UNITS else 0, obj=obj[OBJ], button=obj[BUTTON],
                 stats=[obj[i] for i in STATS], family=obj[FAMILY], armour=obj[CLASS], attack=obj[ATTACK], type=obj[TYPE])


def tree_entry(rec, builders, objects):
    """the page of one record of the technology tree, or None"""
    if rec[T_TYPE] in (OBJECT, WONDER) and rec[T_OBJ] in objects:
        e = object_entry(objects[rec[T_OBJ]], rec, builders)
    elif rec[T_TYPE] == RESEARCH and rec[T_LANG]:
        e = Entry(TECHS, rec[T_LANG], button=rec[T_BUTTON])
    elif rec[T_TYPE] == AGE:
        e = Entry(AGES, rec[T_LANG], button=rec[T_BUTTON])
    else:
        return None
    e.first, e.last = rec[T_FIRST], min(rec[T_LAST], LAST_AGE)
    e.tech, e.time = rec[T_ID], rec[T_TIME] // 1000
    e.price = [max(0, rec[i]) for i in PRICE]
    e.builders = builders
    return e if e.lang else None


def town_entries(objects):
    """the Settlement, the Town Center and the Capitol: the technology tree has only the first"""
    return [Entry(BUILDINGS, o[LANG], obj=o[OBJ], button=o[BUTTON], stats=[o[i] for i in STATS], family=o[FAMILY], armour=o[CLASS],
                  attack=o[ATTACK]) for o in (objects[i] for i in TOWN if i in objects)]


def powers(civs):
    """the Civilization Builder's categories with their bonuses: (name, percent, points)"""
    out = []
    for r in civs:
        found = [(BONUS_NAMES + (i - FIRST_BONUS) // 2, round(100 * r[i]), round(100 * r[i + 1]))
                 for i in range(FIRST_BONUS, len(r) - 1, 2) if r[i] > 0]
        if r[3] and found:
            out.append(Entry(POWERS, r[3], bonuses=found))
    return out


def pages(tree, game):
    """all pages in the order of the wiki: by kind, group, age"""
    found = town_entries(game.objects)
    seen = {e.obj for e in found}
    for age, recs in enumerate(tree):
        for rec, builders in recs:
            e = tree_entry(rec, builders, game.objects) if is_played(rec, builders, age) else None
            if e and not (e.obj and e.obj in seen):
                seen.add(e.obj)
                found.append(e)
    found.append(Entry(AGES, PREHISTORIC, last=LAST_AGE))
    found += powers(game.civs)
    found.sort(key=lambda e: (e.kind, e.group, e.first, 0 if e.lang == PREHISTORIC else 1))
    by_obj = {e.obj: e for e in found if e.obj}
    for e in found:
        e.made = [by_obj[b] for b in getattr(e, 'builders', ()) if b in by_obj and by_obj[b] is not e][:MOST]
    town = [by_obj[i] for i in TOWN if i in by_obj]
    for a, b in zip(town, town[1:]):
        a.after, b.before = [b], [a]
    link_upgrades(found, tree, game)
    link_fights(found, game.families)
    return found


def line(e, number):
    """kind, group, first age, last age, object, name, text, picture, price (food, wood, gold, stone, iron), seconds, stats
    (as STATS), made at, came from, becomes, strong against, weak against (page:percent), bonuses (name:percent:points)"""
    def ids(entries):
        return ','.join(str(number[id(x)]) for x in entries)

    def percents(found):
        return ','.join(f'{number[id(x)]}:{p}' for x, p in found)
    cells = [e.kind, e.group, e.first, e.last, e.obj, e.lang, e.text, e.picture, ','.join(map(str, e.price)), e.time,
             ','.join(f'{v:g}' for v in e.stats), ids(e.made), ids(e.before), ids(e.after), percents(e.strong), percents(e.weak),
             ','.join('%d:%d:%d' % b for b in e.bonuses)]
    return '\t'.join(map(str, cells))


def main(out, tree, hd, base=None):
    """base: (unpacked, hd) of Empire Earth, given for The Art of Conquest"""
    aoc = base is not None
    unpacked = need('EEP_UNPACKED')
    if aoc:
        the_art_of_conquest()

    def table(name):
        return list(eedb.DB(f'{unpacked}/db/{name}.dat').records())

    def raw(name):
        with open(f'{unpacked}/db/{name}.dat', 'rb') as f:
            return f.read()

    def objects():
        return long_records(raw('dbobjects'), 'dbobjects', 1960) if aoc else table('dbobjects')
    civs = long_records(raw('dbcivilization'), 'dbcivilization', 600) if aoc else table('dbcivilization')
    found = pages(techtree.read(tree), Game({r[OBJ]: r for r in objects()}, events(raw('dbevents')), effects(raw('dbeffects'), EFFECT_SIZE),
                                            {r[2]: r for r in table('dbfamily')}, civs))
    folders = [(unpacked, hd)] + ([base] if aoc else [])
    there = {f for folder, _ in folders for f in os.listdir(f'{folder}/textures')}
    names = picture_names(found, {r[3]: eedb.DB.s(r[1]) for r in table('dbbuttons')}, there)
    os.makedirs(out, exist_ok=True)
    number = {id(e): i for i, e in enumerate(found)}
    with open(f'{out}/wiki.txt', 'w', encoding='ascii', newline='\n') as f:
        f.write(f'EEWIKI 1 {len(found)}\n' + ''.join(line(e, number) + '\n' for e in found))
    pictures(names, folders, f'{out}/pictures.dat')
    print(len(found), 'pages,', len(names), 'pictures')


if __name__ == '__main__':
    conquest = sys.argv[1:2] == ['--aoc']
    args = sys.argv[1 + conquest:]
    if len(args) != (5 if conquest else 3):
        raise SystemExit(__doc__[__doc__.index('usage:'):])
    main(*args[:3], base=tuple(args[3:]) if conquest else None)
