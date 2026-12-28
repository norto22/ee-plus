"""The names in product.h and the version in version.h, for everything that is not C.

Python tools:   from product import NAMES;  NAMES['EEP_DIR']
Text files:     product.py stamp <in> <out>   fills in @EEP_NAME@ (line endings stay as they are)
Setup:          product.py nsh <out>          the same names as !define lines for setup.nsi
Makefile:       product.py get EEP_DLL

EEP_PRODUCT_H names another product.h (the tests use one that holds the old names)."""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOKEN = re.compile(r'@(EEP_[A-Z_]+)@')


def load(path=None):
    """{name: value} of every string #define in product.h and version.h"""
    names = {}
    for p in (path or os.environ.get('EEP_PRODUCT_H') or os.path.join(HERE, 'product.h'), os.path.join(HERE, 'version.h')):
        with open(p, encoding='utf-8') as f:
            for line in f:
                m = re.match(r'#define\s+(EEP_[A-Z_]+)\s+"((?:[^"\\]|\\.)*)"', line)
                if m:
                    names[m[1]] = m[2].replace('\\\\', '\\')
    return names


NAMES = load()
HD_MAGIC = b'EEP1'                              # EEP_HD_MAGIC in product.h; tests/python checks they agree


def stamp(text, names=None):
    names = names or NAMES
    missing = sorted({t for t in TOKEN.findall(text) if t not in names})
    if missing:
        raise SystemExit('product.py: not in product.h: ' + ', '.join(missing))
    return TOKEN.sub(lambda m: names[m[1]], text)


def stamp_file(src, dst, names=None):
    with open(src, encoding='utf-8', newline='') as f:
        text = f.read()
    if os.path.dirname(dst):
        os.makedirs(os.path.dirname(dst), exist_ok=True)
    with open(dst, 'w', encoding='utf-8', newline='') as f:
        f.write(stamp(text, names))


def main(a):
    if len(a) == 3 and a[0] == 'stamp':
        stamp_file(a[1], a[2])
    elif len(a) == 2 and a[0] == 'nsh':
        with open(a[1], 'w', encoding='utf-8') as f:
            f.writelines(f'!define {k} "{v}"\n' for k, v in NAMES.items())
    elif len(a) == 2 and a[0] == 'get':
        print(NAMES[a[1]])
    else:
        raise SystemExit(__doc__)


if __name__ == '__main__':
    main(sys.argv[1:])
