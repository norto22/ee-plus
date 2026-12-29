"""The game's archive, Data/data.ssa: list, read and unpack it.

usage: ssa.py <data.ssa> <folder> [jobs]      (makes EEP_UNPACKED: the folder with db/ and textures/)

Layout (little endian): "rass", version 1, 0, the size of the directory; then for each file the length of its
name, the name (with a zero at the end), the first and the last byte of its data and its size. Most data starts
with "PK01", the unpacked size and four zero bytes, followed by a PKWARE DCL "implode" stream."""
import concurrent.futures
import functools
import os
import re
import struct
import sys

LIMIT = 256 << 20                                  # no file of the game is near this size


class BadArchive(ValueError):
    """the file is not an archive this code can trust"""


# ------------------------------------------------------------------ PKWARE DCL explode
def _table(packed, width):
    """{the next `width` bits: (symbol, bits used)} from the format's packed list of code lengths"""
    lengths = [b & 15 for b in packed for _ in range((b >> 4) + 1)]
    table, code = [(0, 0)] * (1 << width), 0
    for n in range(1, width + 1):
        for sym in [i for i, k in enumerate(lengths) if k == n]:
            bits = int(f'{code ^ ((1 << n) - 1):0{n}b}'[::-1], 2)        # sent inverted, first bit lowest
            for rest in range(1 << (width - n)):
                table[bits | rest << n] = (sym, n)
            code += 1
        code <<= 1
    return table


_LEN = _table((2, 35, 36, 53, 38, 23), 7)
_DIST = _table((2, 20, 53, 230, 247, 151, 248), 8)
_LIT = _table((11, 124, 8, 7, 28, 7, 188, 13, 76, 4, 10, 8, 12, 10, 12, 10, 8, 23, 8, 9, 7, 6, 7, 8, 7, 6, 55, 8, 23, 24, 12, 11,
               7, 9, 11, 12, 6, 7, 22, 5, 7, 24, 6, 11, 9, 6, 7, 22, 7, 11, 38, 7, 9, 8, 25, 11, 8, 11, 9, 12, 8, 12, 5, 38, 5, 38,
               5, 11, 7, 5, 6, 21, 6, 10, 53, 8, 7, 24, 10, 27, 44, 253, 253, 253, 252, 252, 252, 13, 12, 45, 12, 45, 12, 61, 12,
               45, 44, 173), 13)
_BASE = (3, 2, 4, 5, 6, 7, 8, 9, 10, 12, 16, 24, 40, 72, 136, 264)
_EXTRA = (0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8)


_RAW = [(i & 255, 8) for i in range(1 << 13)]      # the bytes of a stream that does not pack them


def _pair(bits, window):
    """the piece to repeat that starts here: (its length, how far back it starts, bits used); (519, 0, ..) ends the stream"""
    sym, n = _LEN[bits & 127]
    more = _EXTRA[sym]
    length = _BASE[sym] + (bits >> n & (1 << more) - 1)
    n += more
    if length == 519:
        return length, 0, n
    low = 2 if length == 2 else window
    sym, k = _DIST[bits >> n & 255]
    n += k
    return length, (sym << low) + (bits >> n & (1 << low) - 1) + 1, n + low


def _repeat(out, length, dist):
    if dist > len(out):
        raise BadArchive('the packed data points before its start')
    piece = out[len(out) - dist:][:length]
    out += (piece * (length // dist + 1))[:length]


def _check(have, over):
    if have < 0:
        raise BadArchive('the packed data is cut off')
    if over > 0:
        raise BadArchive('the packed data gives more than its size says')


def explode(data, size):
    """`data` unpacked; it must give exactly `size` bytes"""
    if len(data) < 2 or data[0] > 1 or not 4 <= data[1] <= 6:
        raise BadArchive('not an implode stream')
    literal, window = _LIT if data[0] else _RAW, data[1]
    out, pos, buf, have = bytearray(), 2, 0, 0
    length = dist = 0
    while length != 519:
        if have < 40:                              # more than one step ever needs
            _check(have, len(out) - size)
            chunk = data[pos:pos + 8]
            buf |= int.from_bytes(chunk, 'little') << have
            have += 8 * len(chunk)
            pos += 8
        if buf & 1:
            length, dist, n = _pair(buf >> 1, window)
            if dist:
                _repeat(out, length, dist)
        else:
            sym, n = literal[buf >> 1 & 8191]
            if not n:
                raise BadArchive('a wrong code in the packed data')
            out.append(sym)
        buf >>= n + 1
        have -= n + 1
    _check(have, len(out) - size)
    if len(out) != size:
        raise BadArchive('the packed data does not give the size it states')
    return bytes(out)


def unpack(data):
    if data[:4] != b'PK01':
        return data
    if len(data) < 14:
        raise BadArchive('the packed data is cut off')
    size = struct.unpack_from('<I', data, 4)[0]
    if size > LIMIT:
        raise BadArchive(f'a file of {size} bytes')
    return explode(data[12:], size)


# ------------------------------------------------------------------ the archive
_DEVICE = re.compile(r'^(con|prn|aux|nul|com\d|lpt\d)(\.|$)', re.I)


def safe(name):
    """the parts of a name that stays inside the target folder"""
    parts = name.replace('\\', '/').split('/')
    if any(p.strip(' .') == '' or ':' in p or '\0' in p or _DEVICE.match(p) for p in parts):
        raise BadArchive(f'a name that leaves the folder: {name!r}')
    return parts


class Archive:
    def __init__(self, path):
        self.path, self.size = path, os.path.getsize(path)
        with open(path, 'rb') as f:
            head = f.read(16)
            if len(head) < 16 or head[:4] != b'rass' or struct.unpack_from('<II', head, 4) != (1, 0):
                raise BadArchive('not one of the game\'s archives')
            n = struct.unpack_from('<I', head, 12)[0]
            if n > self.size - 16:
                raise BadArchive('the directory is longer than the file')
            d = f.read(n)
        self.files, o = {}, 0
        while o < n:
            o = self._entry(d, o)

    def _entry(self, d, o):
        """one file of the directory, at o: where the next one starts"""
        n = len(d)
        k = struct.unpack_from('<I', d, o)[0] if o + 4 <= n else 0
        o += 4
        if not 1 < k <= 260 or o + k + 12 > n or d[o + k - 1]:
            raise BadArchive('a wrong entry in the directory')
        name = d[o:o + k - 1].decode('latin-1')
        o += k
        first, last, size = struct.unpack_from('<III', d, o)
        if first < 16 + n or last + 1 - first != size or first + size > self.size:
            raise BadArchive(f'{name}: outside the file')
        key = '/'.join(safe(name)).lower()
        if key in self.files:
            raise BadArchive(f'{name}: listed twice')
        self.files[key] = (first, size)
        return o + 12

    def read(self, name):
        first, size = self.files[name.replace('\\', '/').lower()]
        with open(self.path, 'rb') as f:
            f.seek(first)
            return unpack(f.read(size))


@functools.lru_cache(maxsize=2)
def _archive(path):
    return Archive(path)


def _write(args):
    path, name, folder = args
    out = os.path.join(folder, *name.split('/'))
    os.makedirs(os.path.dirname(out), exist_ok=True)
    data = _archive(path).read(name)
    with open(out, 'wb') as f:
        f.write(data)
    return len(data)


def extract(path, folder, jobs=1):
    """every file into `folder`, with small letters (the tools look for them that way); returns (files, bytes)"""
    names = sorted(Archive(path).files)                 # everything is checked before the first file is written
    work = [(path, n, folder) for n in names]
    if jobs < 2:
        return len(names), sum(map(_write, work))
    with concurrent.futures.ProcessPoolExecutor(jobs) as pool:
        return len(names), sum(pool.map(_write, work, chunksize=16))


if __name__ == '__main__':
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__.splitlines()[2])
    try:
        print('%d files, %d bytes' % extract(sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 1))
    except BadArchive as e:
        sys.exit(f'{sys.argv[1]}: {e}')
