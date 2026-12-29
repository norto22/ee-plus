"""Empire Earth .dat database reader/writer, driven by the DB Editor's .dats structure files.

File layout: one or more groups; each group = int32 count + count fixed-layout records (little endian).
"""
import struct

from paths import need


def load_common():
    common = {}
    for line in open(f'{need("EEP_DATS")}/common.dats', encoding='latin-1'):
        if not line.strip() or line.startswith('#'):
            continue
        p = line.rstrip('\n').split('\t')
        key, size, typ = p[0], int(p[1]), p[2]
        name = p[4] if typ in ('LINK',) else p[3]
        common[key] = (size, typ, name)
    return common


def load_struct(fname):
    common = load_common()
    fields = []
    for line in open(f'{need("EEP_DATS")}/{fname}s', encoding='latin-1'):
        if not line.strip() or line.startswith('#'):
            continue
        p = line.rstrip('\n').split('\t')
        if p[1].startswith('@'):
            size, typ, name = common[p[1][1:]]
            name = p[1][1:]
        else:
            size, typ = int(p[1]), p[2]
            name = p[4] if typ == 'LINK' else p[3]
        fields.append((name, size, typ))
    return fields


TEXT = ('STRING', 'DYNAMIC_STRING')


def read_record(fields, b, o):
    """one record's values from the bytes at o, by the layout's sizes; returns (values, where it ends)"""
    vals = []
    for name, size, typ in fields:
        v = b[o:o + size]
        if len(v) != size:
            raise ValueError(f'the file ends inside "{name}"')
        o += size
        if typ == 'FLOAT':
            v = struct.unpack('<f', v)[0]
        elif typ not in TEXT:
            v = int.from_bytes(v, 'little', signed=True)
        vals.append(v)
    return vals, o


def pack_record(fields, vals):
    """the bytes of one record; a value that does not fit its field is an error, never a shifted file"""
    if len(vals) != len(fields):
        raise ValueError(f'{len(vals)} values for {len(fields)} fields')
    out = bytearray()
    for (name, size, typ), v in zip(fields, vals):
        if typ == 'FLOAT':
            v = struct.pack('<f', v)
        elif typ not in TEXT:
            try:
                v = v.to_bytes(size, 'little', signed=True)
            except OverflowError:
                raise ValueError(f'"{name}": {v} does not fit {size} bytes') from None
        if len(v) != size:
            raise ValueError(f'"{name}": {len(v)} bytes instead of {size}')
        out += v
    return bytes(out)


class DB:
    def __init__(self, path, fname=None):
        import os
        self.path = path
        self.fname = fname or os.path.basename(path)
        self.fields = load_struct(self.fname)
        self.groups = []  # list of list of records (list of values)
        self._read()

    def _read(self):
        with open(self.path, 'rb') as f:
            b = f.read()
        o = 0
        while o < len(b):
            n = struct.unpack_from('<i', b, o)[0]
            o += 4
            recs = []
            for _ in range(n):
                vals, o = read_record(self.fields, b, o)
                recs.append(vals)
            self.groups.append(recs)

    def to_bytes(self):
        return b''.join(struct.pack('<i', len(recs)) + b''.join(pack_record(self.fields, vals) for vals in recs)
                        for recs in self.groups)

    def save(self, path):
        data = self.to_bytes()                      # before the file is opened: an error leaves it as it was
        with open(path, 'wb') as f:
            f.write(data)

    def idx(self, name, nth=0):
        hits = [i for i, f in enumerate(self.fields) if f[0] == name]
        return hits[nth]

    @staticmethod
    def s(v):
        return v.split(b'\0', 1)[0].decode('latin-1')

    @staticmethod
    def mk(text, size=100):
        b = text.encode('latin-1')
        if len(b) >= size:
            raise ValueError(f'{text!r} is too long for {size} bytes')
        return b.ljust(size, b'\0')

    def records(self):
        for recs in self.groups:
            for r in recs:
                yield r
