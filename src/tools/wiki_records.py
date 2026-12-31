"""The tables gen_wiki.py reads by their bytes: dbevents.dat, dbeffects.dat and the records that are longer in The Art of
Conquest."""
import struct

import eedb


def events(data):
    """[the effects' IDs of each event], by the event's number: name (100), a number, the count, the effects"""
    out, o = [], 0
    while o < len(data):
        n = struct.unpack_from('<i', data, o + 104)[0]
        if n < 0 or o + 108 + 4 * n > len(data):
            raise ValueError('dbevents.dat ends inside an event')
        out.append(struct.unpack_from(f'<{n}i', data, o + 108))
        o += 108 + 4 * n
    return out


def long_records(data, table, size):
    """the values of each record of a table whose records are longer than the structure file says"""
    fields = eedb.load_struct(f'{table}.dat')
    return [eedb.read_record(fields, data, o)[0] for o in range(4, len(data) - size + 1, size)]


def effects(data, size=68):
    """{ID: (EffectCode, Object 1, Object 2)}; size: of a record of dbeffects.dat (The Art of Conquest's are longer)"""
    out = {}
    for o in range(0, len(data) - size + 1, size):
        v = struct.unpack_from('<2i3f12i', data, o)
        out[v[1]] = v[8], v[5], v[6]
    return out
