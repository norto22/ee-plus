"""The release key and the signature of a Setup: the launcher only runs an update that this key signed.

usage: sign_setup.py key                       make the key, unless there is one, and write src/launcher/update_key.h
       sign_setup.py sign <Setup.exe> <version>   writes <Setup.exe>.sig; put both files into the GitHub release
       sign_setup.py check <Setup.exe>         is <Setup.exe>.sig right for it?
       sign_setup.py verify <Setup.exe> <version>  the same for this version, with only the key in update_key.h

The key is ECDSA P-256 in ~/.config/eeplus/update-key.pem (or EEP_UPDATE_KEY), readable for its owner only. It never
goes into the repository: whoever has it can give every player an update. Lose it and no launcher that is out there
takes another update, so keep a copy in a safe place. Needs the openssl program."""
import hashlib
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HEADER = os.path.join(ROOT, 'src', 'launcher', 'update_key.h')
sys.path.insert(0, os.path.join(ROOT, 'src'))
from product import NAMES  # noqa: E402


def key_path():
    return os.environ.get('EEP_UPDATE_KEY') or os.path.expanduser('~/.config/eeplus/update-key.pem')


def openssl(*args, data=None):
    r = subprocess.run(['openssl', *args], input=data, capture_output=True, check=False)
    if r.returncode:
        raise SystemExit('openssl: ' + r.stderr.decode(errors='replace').strip())
    return r.stdout


def make_key(path):
    """a new key, or the one that is there: never written over"""
    if os.path.lexists(path):
        return False
    os.makedirs(os.path.dirname(path), mode=0o700, exist_ok=True)
    pem = openssl('genpkey', '-algorithm', 'EC', '-pkeyopt', 'ec_paramgen_curve:P-256')
    with os.fdopen(os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), 'wb') as f:
        f.write(pem)
    return True


def public_key(path):
    """its two 32-byte numbers"""
    der = openssl('pkey', '-in', path, '-pubout', '-outform', 'DER')
    if len(der) != 91 or der[26] != 4:
        raise SystemExit(f'{path}: not a P-256 key')
    return der[27:]


def header(public):
    rows = [', '.join(f'0x{b:02x}' for b in public[i:i + 16]) for i in range(0, 64, 16)]
    return ('/* the public half of the release key: made by tools/release/sign_setup.py key */\n'
            '#ifndef EEP_UPDATE_KEY\n#define EEP_UPDATE_KEY\n'
            'static const BYTE update_key[64] = {\n    ' + ',\n    '.join(rows) + '\n};\n#endif\n')


def message(version, sha):
    """what is signed (src/launcher/update.inc: update_allow)"""
    return f"{NAMES['EEP_FILE_NAME']} Setup\nversion={version}\nsha256={sha}\n".encode()


def file_sha(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''):
            h.update(block)
    return h.hexdigest()


def der_to_raw(der):
    """the DER list of two numbers as 2 x 32 bytes, and back (raw_to_der)"""
    out, o = b'', 2
    for _ in range(2):
        n = der[o + 1]
        out += der[o + 2:o + 2 + n].lstrip(b'\0').rjust(32, b'\0')
        o += 2 + n
    return out


def raw_to_der(raw):
    body = b''
    for v in (raw[:32], raw[32:]):
        v = v.lstrip(b'\0') or b'\0'
        v = b'\0' + v if v[0] & 128 else v
        body += bytes([2, len(v)]) + v
    return bytes([48, len(body)]) + body


def signature(path, key, version):
    if not re.fullmatch(r'\d{1,5}(\.\d{1,5}){1,3}', version):
        raise SystemExit(f'"{version}" is not a version like 3.12.0')
    sha = file_sha(path)
    raw = der_to_raw(openssl('dgst', '-sha256', '-sign', key, data=message(version, sha)))
    return f'version={version}\nsha256={sha}\nsignature={raw.hex()}\n'


def header_key():
    """the public key the launcher has, as a DER file's bytes"""
    with open(HEADER, encoding='utf-8') as f:
        raw = bytes(int(x, 16) for x in re.findall(r'0x([0-9a-f]{2})', f.read()))
    return bytes.fromhex('3059301306072a8648ce3d020106082a8648ce3d03010703420004') + raw


def check(path, text, key=None):
    """without a key: with the public one in update_key.h"""
    m = re.fullmatch(r'version=([0-9.]+)\nsha256=([0-9a-f]{64})\nsignature=([0-9a-f]{128})\n', text)
    if not m or m[2] != file_sha(path):
        return False
    with tempfile.TemporaryDirectory() as d:
        pub, sig = os.path.join(d, 'pub.pem'), os.path.join(d, 'sig.der')
        if key:
            openssl('pkey', '-in', key, '-pubout', '-out', pub)
        else:
            openssl('pkey', '-pubin', '-inform', 'DER', '-out', pub, data=header_key())
        with open(sig, 'wb') as f:
            f.write(raw_to_der(bytes.fromhex(m[3])))
        r = subprocess.run(['openssl', 'dgst', '-sha256', '-verify', pub, '-signature', sig], input=message(m[1], m[2]), capture_output=True, check=False)
    return r.returncode == 0


def main(args):
    key = key_path()
    if args == ['key']:
        print(('made ' if make_key(key) else 'kept ') + key)
        with open(HEADER, 'w', encoding='utf-8') as f:
            f.write(header(public_key(key)))
        print('wrote', os.path.relpath(HEADER, ROOT))
    elif len(args) == 3 and args[0] == 'sign':
        with open(HEADER, encoding='utf-8') as f:
            if f.read() != header(public_key(key)):
                raise SystemExit('this is not the key in src/launcher/update_key.h: no launcher would take the update')
        text = signature(args[1], key, args[2])
        if not check(args[1], text, key):
            raise SystemExit('the new signature does not check out')
        with open(args[1] + '.sig', 'w', encoding='ascii', newline='\n') as f:
            f.write(text)
        print('wrote', args[1] + '.sig')
    elif len(args) == 2 and args[0] == 'check':
        with open(args[1] + '.sig', encoding='ascii') as f:
            good = check(args[1], f.read(), key)
        print('the signature is right' if good else 'WRONG signature')
        return 0 if good else 1
    elif len(args) == 3 and args[0] == 'verify':
        with open(args[1] + '.sig', encoding='ascii') as f:
            text = f.read()
        good = text.startswith(f'version={args[2]}\n') and check(args[1], text)
        print('the signature is right' if good else 'WRONG signature')
        return 0 if good else 1
    else:
        raise SystemExit('\n'.join(__doc__.splitlines()[2:6]))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
