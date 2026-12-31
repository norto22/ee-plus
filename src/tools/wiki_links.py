"""Which pages of the wiki lead to each other (gen_wiki.py): who does much more damage to whom, and what becomes what."""
UNITS, BUILDINGS, TECHS, AGES, POWERS, HEROES, WONDERS = range(7)
RESEARCH, OBJECT, AGE, WONDER, UPGRADE = 0, 1, 2, 4, 7       # TechType
BECOMES = 19                         # EffectCode: every "Object 1" is an "Object 2" from now on
STRONG = 140                         # percent of damage
MOST = 8                             # names in one list
AIRCRAFT = 1                        # ObjectType
SHIPS = {7, 9, 21, 47, 50}          # families: submarines, frigates, battleships, galleys, carriers
# dbtechtree.dat
T_ID, T_FIRST, T_LAST, T_EVENT, T_TIME, T_OBJ, T_BUTTON, T_ISOBJ, T_LANG, T_TYPE, T_SCENARIO = 2, 3, 4, 5, 14, 19, 20, 21, 22, 23, 38


def damage(families, attacker, victim):
    """percent of its damage an attacker does to a victim: the victim's family has a column for every class of attackers"""
    row = families.get(victim.family)
    return round(row[3 + attacker.armour]) if row and 0 <= attacker.armour < 66 else 100


def fights(e):
    return e.kind in (UNITS, HEROES) and e.stats and e.attack > 0


def meet(a, b):
    """units of different kinds that a player sees against each other in the first unit's first two ages"""
    if a.family == b.family or AIRCRAFT not in (a.type, b.type) and (a.family in SHIPS) != (b.family in SHIPS):
        return False
    return a.first + 1 >= b.first and b.last >= a.first


def link_fights(entries, families):
    """strong and weak against: who does much more damage to whom"""
    fighters = [e for e in entries if fights(e) and e.kind == UNITS]
    for e in fighters:
        met = [(damage(families, e, o), damage(families, o, e), o) for o in fighters if meet(e, o)]
        strong = [(does, o) for does, takes, o in met if does > takes]
        weak = [(takes, o) for does, takes, o in met if takes > does]
        for name, found in (('strong', strong), ('weak', weak)):
            best = sorted((f for f in found if f[0] >= STRONG), key=lambda f: -f[0])
            setattr(e, name, [(o, percent) for percent, o in best[:MOST]])


def becomes(rec, age, game):
    """[(object, the object it becomes)] of an upgrade"""
    if rec[T_TYPE] != UPGRADE or rec[T_FIRST] != age or not 0 <= rec[T_EVENT] < len(game.events):
        return []
    found = [game.effects.get(i, (0, 0, 0)) for i in game.events[rec[T_EVENT]]]
    return [(old, new) for code, old, new in found if code == BECOMES and old != new]


def link_upgrades(entries, tree, game):
    by_obj = {e.obj: e for e in entries if e.obj}
    for age, recs in enumerate(tree):
        for rec, _ in recs:
            for old, new in becomes(rec, age, game):
                a, b = by_obj.get(old), by_obj.get(new)
                if a and b and b not in a.after:
                    a.after.append(b)
                    b.before.append(a)
