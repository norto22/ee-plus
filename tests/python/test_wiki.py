"""The wiki's pages equal the game's data (gen_wiki.py): twenty made-up units, technologies, ages and upgrades."""
import struct

import gen_wiki as W
import wiki_links as L

FOOD, WOOD, STONE, GOLD, IRON = 13, 7, 8, 10, 12


def thing(ident, family, kind=5, attack=10, armour=None, health=100, building=0, speed=1):
    """a record of dbobjects.dat"""
    r = [0] * 451
    r[0], r[W.OBJ], r[W.FAMILY], r[W.CLASS], r[W.TYPE] = b'thing', ident, family, family if armour is None else armour, kind
    r[6], r[W.ATTACK], r[W.BUTTON], r[W.LANG], r[W.IS_BUILDING] = health, attack, 100 + ident, 1000 + ident, building
    r[W.SPEED] = 0 if building else speed
    return r


def tech(ident, name, age, last=13, kind=W.OBJECT, obj=0, lang=0, event=-1, **price):
    """a record of dbtechtree.dat"""
    r = [0] * 46
    r[0], r[W.T_ID], r[W.T_FIRST], r[W.T_LAST], r[W.T_TYPE], r[W.T_OBJ], r[W.T_LANG], r[L.T_EVENT] = name, ident, age, last, kind, obj, lang, event
    r[W.T_TIME] = 30500
    for column, value in price.items():
        r[globals()[column]] = value
    return r


def event_bytes(*lists):
    return b''.join(struct.pack('<100s2i', b'an event', 7, len(e)) + struct.pack(f'<{len(e)}i', *e) for e in lists)


def effect_bytes(*rows):
    return b''.join(struct.pack('<2i3f12i', 0, ident, 0, 0, 0, old, new, 0, code, *[0] * 8) for ident, code, old, new in rows)


SWORD, SPEAR, HORSE, BOW, SHIP = 11, 12, 13, 14, 9


def family(ident, **takes):
    """percent of damage a family takes from the classes named"""
    row = [100] * 66
    for by, percent in takes.items():
        row[globals()[by]] = percent
    return [b'family', 0, ident] + row + [0, 0]


def made_up():
    objects = {r[W.OBJ]: r for r in [
        thing(32, 36, kind=7, attack=5), thing(34, 3, kind=0, attack=0, building=1), thing(43, 3, kind=0, attack=0, building=1),
        thing(35, 3, kind=0, attack=0, building=1), thing(41, 3, kind=0, attack=0, building=1),
        thing(1, SWORD, health=135), thing(2, SWORD, health=150), thing(3, SPEAR), thing(4, HORSE, kind=8), thing(5, BOW, kind=3),
        thing(6, SHIP, kind=9), thing(7, BOW, kind=3, attack=0), thing(8, HORSE, kind=8), thing(9, 2, kind=8), thing(10, 25),
        thing(11, 8, kind=2), thing(12, 3, kind=0, building=1), thing(13, 3, kind=0, attack=0, speed=0)]}
    first = [(tech(50, b'Citizen', 0, obj=32, FOOD=50), [35]), (tech(51, b'Barracks', 0, obj=34, WOOD=150), [32]),
             (tech(52, b'Sword One', 0, 2, obj=1, FOOD=30, IRON=20), [34]), (tech(53, b'Spear', 0, 3, obj=3, FOOD=40), [34]),
             (tech(54, b'Horse', 0, 3, obj=4, GOLD=60), [34]), (tech(55, b'Bow', 0, obj=5), [34]), (tech(56, b'Ship', 0, obj=6), [34]),
             (tech(57, b'Mysticism', 0, kind=W.RESEARCH, lang=9031, STONE=75), [34]), (tech(58, b'zzz gone', 0, obj=7), [34]),
             (tech(59, b'Engine', 0, kind=W.RESEARCH, lang=9032), []), (tech(63, b'Medic', 0, obj=7), [34]),
             (tech(64, b'Gate', 0, obj=13), [999])]
    second = [(tech(60, b'Epoch Stone', 1, kind=W.AGE, lang=9168, FOOD=850), [35]), (tech(61, b'Sword Two', 1, 6, obj=2, FOOD=35), [34]),
              (tech(62, b'Upgrade', 1, kind=L.UPGRADE, lang=8000, event=1), [34]), (tech(65, b'Late horse', 1, 3, obj=8), [34]),
              (tech(66, b'Tank', 1, obj=9), [34]), (tech(67, b'Robot', 1, obj=10), [34]), (tech(68, b'h Caesar', 1, obj=11, lang=8613), [35]),
              (tech(69, b'w Lighthouse', 1, kind=W.WONDER, obj=12, lang=8603, WOOD=500), [32])]
    families = [family(SWORD, SPEAR=60, BOW=250, HORSE=150), family(SPEAR, SWORD=200, SHIP=300), family(HORSE, SPEAR=300, SWORD=150), family(BOW, HORSE=175),
                family(SHIP), family(36), family(2), family(25), family(8)]
    civ = [0, 1, b'Archers', 31501, 0, 0] + [0.2, 0.04, 0.0, 0.0, 0.25, 0.02] + [0.0] * 68
    return W.pages([first, second], W.Game(objects, W.events(event_bytes([], [900, 901])), W.effects(effect_bytes((900, 8, 3, 4), (901, 19, 1, 2))),
                                           {f[2]: f for f in families}, [civ]))


def page(found, obj):
    return next(e for e in found if e.obj == obj)


def test_price_time_and_numbers_equal_the_data():
    found = made_up()
    sword = page(found, 1)
    assert (sword.kind, sword.first, sword.last, sword.lang, sword.time) == (W.UNITS, 0, 2, 1001, 30)
    assert sword.price == [30, 0, 0, 0, 20] and page(found, 4).price == [0, 0, 60, 0, 0]
    assert sword.stats[0] == 135 and page(found, 2).stats[0] == 150
    faith = next(e for e in found if e.lang == 9031)
    assert faith.kind == W.TECHS and faith.price == [0, 0, 0, 75, 0] and [b.obj for b in faith.made] == [34]


def test_every_page_has_its_kind_and_group():
    found = made_up()
    kinds = {o: page(found, o).kind for o in (32, 34, 43, 35, 41, 11, 12, 13)}
    assert kinds == {32: W.UNITS, 34: W.BUILDINGS, 43: W.BUILDINGS, 35: W.BUILDINGS, 41: W.BUILDINGS, 11: W.HEROES, 12: W.WONDERS, 13: W.BUILDINGS}
    assert [page(found, o).group for o in (32, 1, 5, 4, 9, 6, 10)] == [0, 1, 2, 3, W.TANKS, 7, W.CYBERS]
    assert [e.lang for e in found if e.kind == W.AGES] == [9065, 9168]
    assert not [e for e in found if e.lang == 9032]                            # nobody makes it
    assert next(e for e in found if e.kind == W.POWERS).bonuses == [(29717, 20, 4), (29719, 25, 2)]


def test_upgrades_equal_the_data():
    found = made_up()
    assert [e.obj for e in page(found, 1).after] == [2] and [e.obj for e in page(found, 2).before] == [1]
    assert page(found, 3).after == []                                          # another effect of the same upgrade
    assert [e.obj for e in page(found, 35).before + page(found, 35).after] == [43, 41]


def test_strong_and_weak_follow_the_damage_table():
    found = made_up()
    horse, spear, sword = page(found, 4), page(found, 3), page(found, 1)
    assert [(o.obj, p) for o, p in spear.strong] == [(4, 300), (8, 300)]
    assert (3, 300) in [(o.obj, p) for o, p in horse.weak]
    assert 1 not in [o.obj for o, _ in horse.strong + horse.weak]              # the same both ways: neither strong nor weak
    assert (5, 250) in [(o.obj, p) for o, p in sword.weak]
    assert 6 not in [o.obj for o, _ in spear.weak]                             # a ship against a unit on land
    assert page(found, 7).strong == page(found, 7).weak == []                  # it does not fight


def test_a_line_names_other_pages_by_their_number():
    found = made_up()
    number = {id(e): i for i, e in enumerate(found)}
    for i, e in enumerate(found):
        e.picture = -1
        cells = W.line(e, number).split('\t')
        assert len(cells) == 17 and cells[0] == str(e.kind)
        links = [int(c.split(':')[0]) for k in range(11, 16) for c in cells[k].split(',') if c]
        assert all(0 <= k < len(found) and k != i for k in links)
    sword = W.line(page(found, 1), number).split('\t')
    assert sword[8:10] == ['30,0,0,0,20', '30'] and sword[13] == str(number[id(page(found, 2))])


def test_a_picture_that_is_not_there_is_left_out():
    a, b, c = (W.Entry(W.UNITS, 1, button=n) for n in (1, 2, 0))
    assert W.picture_names([a, b, c], {1: 'textures\\But_One', 2: 'textures\\but_gone'}, {'but_one.sst'}) == ['but_one.sst']
    assert [a.picture, b.picture, c.picture] == [0, -1, -1]


def test_a_cut_off_file_is_an_error():
    data = event_bytes([1, 2, 3])
    try:
        W.events(data[:-4])
    except ValueError as e:
        assert 'dbevents.dat' in str(e)
    else:
        raise AssertionError('no error')


def test_the_art_of_conquest_writes_an_ending_and_has_tga_pictures():
    a, b = (W.Entry(W.UNITS, 1, button=n) for n in (1, 2))
    buttons = {1: 'textures\\but_new_14T.sst', 2: 'textures\\but_old.sst'}
    assert W.picture_names([a, b], buttons, {'but_new_14t.tga', 'but_old.sst'}) == ['but_new_14t.tga', 'but_old.sst']


def test_the_art_of_conquest_has_longer_effects_and_one_age_more(monkeypatch):
    fields = [('f%d' % i, 4, 'INTEGER') for i in range(46)]
    monkeypatch.setattr(W, 'LAST_AGE', W.LAST_AGE)
    monkeypatch.setattr(W, 'EFFECT_SIZE', W.EFFECT_SIZE)
    monkeypatch.setattr(W.techtree, 'fields', lambda: fields)
    W.the_art_of_conquest()
    assert W.LAST_AGE == 14 and W.Entry(W.AGES, 1).last == 14
    assert W.techtree.fields()[39][0] == 'AOC_EXTRA' and W.techtree.fields()[40] == fields[39]
    rows = effect_bytes((5, 19, 1, 2), (6, 19, 3, 4))
    longer = b''.join(rows[o:o + 68] + bytes(20) for o in range(0, len(rows), 68))
    assert W.effects(longer, W.EFFECT_SIZE) == {5: (19, 1, 2), 6: (19, 3, 4)}


def test_the_art_of_conquests_twenty_units_are_read_where_they_are(monkeypatch):
    monkeypatch.setattr(W.eedb, 'load_struct', lambda name: [('ident', 4, 'INTEGER'), ('attack', 4, 'INTEGER')])
    data = bytes(4) + b''.join(struct.pack('<2i', n, 10 * n) + bytes(1952) for n in range(20))
    assert [tuple(r) for r in W.long_records(data, 'dbobjects', 1960)] == [(n, 10 * n) for n in range(20)]
