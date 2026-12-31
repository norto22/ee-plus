"""renderer/techtree.h for the in-game tech tree (3.9): what each age brings, where, and its price.
From the mod's rules/dbtechtree.dat (one group per age), the game's dbobjects.dat (the buildings' names) and
Language.dll (English names, used only when the player's own Language.dll has no text for the ID).
usage: gen_techtree.py <the mod's rules/dbtechtree.dat>
       gen_techtree.py --aoc     writes renderer/techtree_aoc.h from The Art of Conquest's own files (EE+ changes none of its
                                 rules): EEP_GAME is its folder, EEP_UNPACKED its unpacked data"""
import collections
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..'))
from paths import need  # noqa: E402

AOC = sys.argv[1:] == ['--aoc']
if len(sys.argv) != 2:
    raise SystemExit(__doc__.splitlines()[-1])
GAME, UNPACKED = need('EEP_GAME'), need('EEP_UNPACKED')
import pefile  # noqa: E402
import techtree as T, eedb  # noqa: E402

pe = pefile.PE(f'{GAME}/Language.dll')
S = {}
for t in pe.DIRECTORY_ENTRY_RESOURCE.entries:
    if t.id == 6:
        for e in t.directory.entries:
            for l in e.directory.entries:
                d = pe.get_data(l.data.struct.OffsetToData, l.data.struct.Size); o = 0
                for i in range(16):
                    n = struct.unpack_from('<H', d, o)[0]; o += 2
                    if n: S[(e.id - 1) * 16 + i] = d[o:o + 2 * n].decode('utf-16le')
                    o += 2 * n

def objects():
    """{object ID: (name, language ID)}. The Art of Conquest's record is 12 bytes longer; the three fields are where
    they are in Empire Earth's"""
    OBJ = {}
    if AOC:
        with open(f'{UNPACKED}/db/dbobjects.dat', 'rb') as f:
            b = f.read()
        for o in range(4, len(b) - 1959, 1960):
            OBJ.setdefault(struct.unpack_from('<i', b, o + 116)[0], (b[o:o + 100].split(b'\0', 1)[0].decode('latin-1'), struct.unpack_from('<i', b, o + 472)[0]))
        return OBJ
    for recs in eedb.DB(f'{UNPACKED}/db/dbobjects.dat').groups:
        for v in recs:
            OBJ.setdefault(v[5], (v[0].split(b'\0', 1)[0].decode('latin-1'), v[88]))
    return OBJ


OBJ = objects()
if AOC:                                                        # one more field, after "only in scenario"
    F = T.fields()
    T.fields = lambda: F[:39] + [('AOC_EXTRA', 4, 'INTEGER')] + F[39:]
G = T.read(f'{UNPACKED}/db/dbtechtree.dat' if AOC else sys.argv[1])

# where things are made: the first builder names the place (Town Center for [Town Center, Capitol])
PLACE_ORDER = [35, 32, 52, 34, 54, 38, 40, 37, 36, 39, 60, 62, 46, 270]
items, places = [], []
def place_of(b):
    k = b[0]
    if k not in places: places.append(k)
    return places.index(k)
for age, recs in enumerate(G):
    for v, b in recs:
        nm, typ, lang, obj, isobj = T.name(v), v[23], v[22], v[19], v[21]
        if not nm or not b or nm.startswith(('zz', 'x ', 'not used', 'xsp')) or v[38] or v[3] != age:   # v[38]: only in scenarios
            continue
        if typ not in (0, 1, 7, 4): continue
        if nm.startswith('h '): continue                       # heroes come with the age, two to choose from
        cost = [v[13], v[7], v[8], v[10], v[12]]              # food, wood, stone, gold, iron
        if OBJ.get(b[0], ('',))[0].lstrip('b ').lower().startswith('wall'): continue   # gates, built from walls
        if typ == 1:
            on, ol = OBJ.get(obj, ('', 0))
            lang = lang or ol
            kind = 3 if b[0] == 32 else 1                       # what citizens make is a building
        elif typ == 4:
            kind = 4                                            # a wonder: its name, then what it does
            on, ol = OBJ.get(obj, ('', 0))
            if not S.get(ol) or not S.get(lang): continue
            items.append((age, kind, 0, S[ol] + ': ' + S[lang].strip('[] '), place_of(b), cost)); continue
        elif typ == 7: continue                                 # 'Upgrade to ...': the unit itself is listed
        else: kind = 0
        if S.get(lang, '').startswith('- '): continue          # The Art of Conquest's hero choices
        if not lang or not S.get(lang): continue                # nothing a player would recognise
        text = S[lang]
        items.append((age, kind, lang, text, place_of(b), cost))
pl = []
for k in places:
    on, ol = OBJ.get(k, ('?', 0))
    pl.append((k, ol, S.get(ol, on)))
def cs(s): return '"' + s.replace('\\', '\\\\').replace('"', '\\"').encode('ascii', 'replace').decode() + '"'
HEAD = ['/* techtree.h - 3.9: the in-game tech tree, made by tools/gen_techtree.py from the mod\'s rules/dbtechtree.dat,',
        '   dbobjects.dat and Language.dll. kind: 0 research, 1 unit, 2 upgrade, 3 building, 4 wonder. The names are the',
        '   player\'s own Language.dll text for the ID when it has one; the English text here otherwise. */',
        'typedef struct { unsigned char age, kind, place; unsigned short lang; const char *en; short cost[5]; } TTItem;',
        'typedef struct { short obj; unsigned short lang; const char *en; } TTPlace;']
if AOC:
    HEAD = ['/* techtree_aoc.h - The Art of Conquest\'s tech tree (15 ages), made by tools/gen_techtree.py --aoc from its own',
            '   dbtechtree.dat, dbobjects.dat and Language.dll. The types are techtree.h\'s. */']
tag, low = ('TT_AOC', 'tt_aoc') if AOC else ('TT', 'tt')
out = HEAD + [f'#define {tag}_NPLACE {len(pl)}', f'static const TTPlace {low}_place[{tag}_NPLACE] = {{']
out += [f'    {{ {k}, {ol}, {cs(n)} }},' for k, ol, n in pl] + ['};', f'#define {tag}_NITEM {len(items)}', f'static const TTItem {low}_item[{tag}_NITEM] = {{']
out += [f'    {{ {a}, {k}, {p}, {l}, {cs(t)}, {{ {", ".join(str(max(0, x)) for x in c)} }} }},' for a, k, l, t, p, c in items] + ['};', '']
with open(os.path.join(HERE, '..', 'renderer', 'techtree_aoc.h' if AOC else 'techtree.h'), 'w') as f:
    f.write('\n'.join(out))
print(len(items), 'items', len(pl), 'places')
print(collections.Counter((i[0]) for i in items))
for k, ol, n in pl:
    print(k, n)
