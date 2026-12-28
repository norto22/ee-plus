"""make verify-identical: the renaming changed names and nothing else.

Builds the 3.10.0 baseline with its own two Makefiles, and this tree with the old names put back
(tests/legacy/product.h), with the same compiler. The code and data of both programs must be the same bytes.
The launcher's resources may differ in the version (3.10.0, was 3.2), the icon and the font files' own names."""
import concurrent.futures
import os
import shutil
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
BASE = os.environ.get('EEP_BASELINE', '/work/baseline')
SCRATCH = os.path.join(ROOT, 'build', 'scratch', 'identical')
sys.path.insert(0, os.path.join(ROOT, 'src'))
import product  # noqa: E402
CODE = ('.text', '.data', '.rdata', '.edata', '.idata')


def run(cmd, cwd):
    p = subprocess.run(cmd, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if p.returncode:
        raise SystemExit(f'{" ".join(cmd)} failed in {cwd}:\n{p.stdout[-4000:]}')
    return p.stdout


def sections(path):
    with open(path, 'rb') as f:
        b = f.read()
    pe = struct.unpack_from('<I', b, 0x3c)[0]
    n, opt = struct.unpack_from('<H', b, pe + 6)[0], struct.unpack_from('<H', b, pe + 20)[0]
    out = {}
    for i in range(n):
        o = pe + 24 + opt + 40 * i
        size, va, raw, ptr = struct.unpack_from('<IIII', b, o + 8)
        out[b[o:o + 8].rstrip(b'\0').decode()] = (va, bytearray(b[ptr:ptr + min(size, raw)]))
    if '.edata' in out:
        out['.edata'][1][4:8] = bytes(4)         # the time of the build
    relocate(out, struct.unpack_from('<I', b, pe + 52)[0])
    return out


def relocate(secs, base):
    """addresses inside the program counted from 0: the linker takes a DLL's base address from the path it is written to"""
    r, o = secs.get('.reloc', (0, b''))[1], 0
    while o + 8 <= len(r):
        page, size = struct.unpack_from('<II', r, o)
        if size < 8:
            break
        for (e,) in struct.iter_unpack('<H', r[o + 8:o + size]):
            if e >> 12 == 3:
                at = page + (e & 0xfff)
                va, d = next((va, d) for va, d in secs.values() if va <= at < va + len(d))
                struct.pack_into('<I', d, at - va, (struct.unpack_from('<I', d, at - va)[0] - base) & 0xffffffff)
        o += size


def resources(path):
    """{kind: bytes} of the .rsrc section"""
    va, d = sections(path)['.rsrc']
    kinds = {3: 'icon', 14: 'icon group', 16: 'version', 24: 'manifest', 10: 'data'}
    out = {}

    def walk(o, trail):
        named, ids = struct.unpack_from('<HH', d, o + 12)
        for i in range(named + ids):
            k, p = struct.unpack_from('<II', d, o + 16 + 8 * i)
            if p & 0x80000000:
                walk(p & 0x7fffffff, trail + [k])
            else:
                rva, size = struct.unpack_from('<II', d, p)
                kind = kinds.get(trail[0], str(trail[0]))
                if kind == 'data':
                    kind = f'font {trail[1]}' if trail[1] in (102, 103, 104) else f'data {trail[1]}'
                out[kind] = out.get(kind, b'') + bytes(d[rva - va:rva - va + size])
    walk(0, [])
    return out


def font_tables(b):
    """{table: bytes} of a font; the checksum over the whole file is left out, and its own names are filled in as new"""
    out = {}
    for i in range(struct.unpack_from('>H', b, 4)[0]):
        o, size = struct.unpack_from('>II', b, 20 + 16 * i)
        out[b[12 + 16 * i:16 + 16 * i].decode('latin-1')] = b[o:o + size]
    out['head'] = out['head'][:8] + bytes(4) + out['head'][12:]
    d, names = out.pop('name'), []
    count, text = struct.unpack_from('>HH', d, 2)
    for i in range(count):
        *kind, size, o = struct.unpack_from('>6H', d, 6 + 12 * i)
        value = d[text + o:text + o + size].decode('latin-1' if kind[0] == 1 else 'utf-16-be')
        names.append((*kind, value.replace('EE2K ', 'EE Plus ').replace('EE2K', 'EEPlus') if kind[3] in (1, 3, 4, 6, 16) else value))
    return {**out, 'name': names}


def version_values(b, o=0):
    """[(path, value)] of a version resource"""
    size, vsize, is_text = struct.unpack_from('<HHH', b, o)
    end, p = o + size, o + 6
    q = p
    while b[q:q + 2] != b'\0\0':
        q += 2
    key = b[p:q].decode('utf-16-le')
    p = (q + 2 + 3) & ~3
    value = b[p:p + vsize * (2 if is_text else 1)]
    if key == 'VS_VERSION_INFO':
        value = struct.unpack('<13I', value)
    elif is_text:
        value = value.decode('utf-16-le').rstrip('\0')
    out = [(key, value)] if vsize else []
    p = (p + vsize * (2 if is_text else 1) + 3) & ~3
    while p + 6 <= end:
        child = struct.unpack_from('<H', b, p)[0]
        if not child:
            break
        out += [(f'{key}/{k}', v) for k, v in version_values(b, p)]
        p = (p + child + 3) & ~3
    return out


def as_new_version(values):
    """the 3.2 the old launcher still said, as the version it should have said"""
    a, b, c = (int(x) for x in product.NAMES['EEP_VERSION'].split('.'))
    high, low = a << 16 | b, c << 16
    out = []
    for k, v in values:
        if k == 'VS_VERSION_INFO':
            v = (*v[:2], high, low, high, low, *v[6:])
        elif k.endswith(('/FileVersion', '/ProductVersion')):
            v = product.NAMES['EEP_VERSION']
        out.append((k, v))
    return out


def ico_pictures(path):
    with open(path, 'rb') as f:
        b = f.read()
    return b''.join(b[o:o + size] for size, o in (struct.unpack_from('<II', b, 6 + 16 * i + 8) for i in range(struct.unpack_from('<H', b, 4)[0])))


def compare_resources(a, b, icon):
    """what differs between the two launchers beyond the new version, the new icon and the fonts' own names"""
    if set(a) != set(b):
        return [f'launcher resources: {sorted(a)} / {sorted(b)}']
    bad = []
    for k in sorted(a):
        if k.startswith('font '):
            x, y = font_tables(a[k]), font_tables(b[k])
            wrong = [t for t in sorted(set(x) | set(y)) if x.get(t) != y.get(t)]
            what = 'only its own name differs'
        elif k == 'version':
            x, y = as_new_version(version_values(a[k])), version_values(b[k])
            wrong = [f'{p} / {q}' for p, q in zip(x, y) if p != q] or (['number of values'] if len(x) != len(y) else [])
            what = 'only the version number differs'
        elif k == 'icon':
            wrong = [] if b[k] == icon else ['not the pictures of src/launcher/eeplus.ico']
            what = 'the redrawn icon'
        elif k == 'icon group':
            wrong = [] if len(b[k]) == 6 + 14 * struct.unpack_from('<H', b[k], 4)[0] else ['not a list of icons']
            what = 'the sizes of the redrawn icon'
        else:
            wrong = [] if a[k] == b[k] else ['different bytes']
            what = 'identical'
        print(f'launcher resource {k}: {"DIFFERENT: " + ", ".join(wrong) if wrong else what}')
        bad += [f'launcher resource {k}: {w}' for w in wrong]
    return bad


def main():
    shutil.rmtree(SCRATCH, ignore_errors=True)
    os.makedirs(SCRATCH)
    # the baseline's newest files are loose in its root: put them where its Makefiles look
    old = os.path.join(SCRATCH, 'baseline')
    for part, makefile in (('renderer', 'Makefile (1)'), ('launcher', 'Makefile')):
        shutil.copytree(os.path.join(BASE, 'src', part), os.path.join(old, part))
        for f in os.listdir(BASE):
            newer = os.path.join(BASE, f)
            if os.path.isfile(newer) and (os.path.exists(os.path.join(old, part, f)) or f in ('computer.c', 'discord.c', 'gamemodes.c')):
                shutil.copy(newer, os.path.join(old, part, f))
        shutil.copy(os.path.join(BASE, makefile), os.path.join(old, part, 'Makefile'))
    new = os.path.join('build', 'scratch', 'identical', 'new')
    builds = [['make', '-C', os.path.join(old, p)] for p in ('renderer', 'launcher')] + [['make', '-j2', f'BUILD={new}', 'NAMES_IN=tests/legacy']]
    with concurrent.futures.ThreadPoolExecutor() as pool:
        list(pool.map(lambda cmd: run(cmd, ROOT), builds))

    bad = []
    pairs = (('EE2KDisplay.dll', 'renderer'), ('Re-Vision Launcher.exe', 'launcher'))
    for name, part in pairs:
        a, b = sections(os.path.join(old, part, name)), sections(os.path.join(ROOT, new, name))
        if set(a) != set(b):
            bad.append(f'{name}: sections {sorted(a)} / {sorted(b)}')
        for s in CODE:
            if s not in a:                      # the launcher exports nothing
                continue
            x, y = a[s][1], b[s][1]
            same = x == y
            print(f'{name} {s:7} {len(x):8} {len(y):8}  {"identical" if same else "DIFFERENT"}')
            if not same:
                at = next((i for i, (p, q) in enumerate(zip(x, y)) if p != q), min(len(x), len(y)))
                bad.append(f'{name} {s}: first difference at {at:#x}: {bytes(x[max(0, at - 16):at + 48])!r} / {bytes(y[max(0, at - 16):at + 48])!r}')
    bad += compare_resources(resources(os.path.join(old, 'launcher', pairs[1][0])), resources(os.path.join(ROOT, new, pairs[1][0])),
                             ico_pictures(os.path.join(ROOT, 'src', 'launcher', 'eeplus.ico')))
    if bad:
        print('\n'.join(bad))
        sys.exit('verify-identical: FAILED')
    print('verify-identical: the code and data are the same bytes')


if __name__ == '__main__':
    main()
