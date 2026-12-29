"""dbtechtree.dat: fixed records (DB Editor layout) each followed by 'Num of tech builders' object IDs."""
import functools, struct, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from eedb import load_struct, pack_record, read_record


@functools.lru_cache(maxsize=None)
def fields():
    """the record layout, read from the DB Editor's file on first use"""
    return load_struct('dbtechtree.dat')


def read(path):
    F = fields()
    with open(path, 'rb') as f:
        B = f.read()
    o = 0
    groups = []
    while o < len(B):
        n = struct.unpack_from('<i', B, o)[0] + 1; o += 4      # the count is one less than the entries (DB Editor: adjustNumEntries)
        recs = []
        for _ in range(n):
            vals, o = read_record(F, B, o)
            nb = vals[-1]
            if nb < 0 or o + 4 * nb > len(B):
                raise ValueError('the file ends inside the builders')
            recs.append([vals, list(struct.unpack_from('<%di' % nb, B, o))]); o += 4 * nb
        groups.append(recs)
    return groups


def write(groups, path):
    F = fields()
    out = bytearray()
    for recs in groups:
        out += struct.pack('<i', len(recs) - 1)
        for vals, builders in recs:
            out += pack_record(F, vals[:-1] + [len(builders)]) + struct.pack('<%di' % len(builders), *builders)
    with open(path, 'wb') as f:
        f.write(out)


def name(v):
    return v[0].split(b'\0', 1)[0].decode('latin-1')
