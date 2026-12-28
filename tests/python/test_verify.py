"""the comparison with 3.10.0 must notice a change in the parts that are allowed to differ a little"""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, 'tools', 'ci'))
import verify_identical as v  # noqa: E402


def font():
    with open(os.path.join(ROOT, 'src', 'launcher', 'eeplus_ui.ttf'), 'rb') as f:
        return f.read()


def block(key, value=b'', text=False, children=b''):
    body = key.encode('utf-16-le') + b'\0\0'
    body += bytes(-(6 + len(body)) % 4) + value
    if children:
        body += bytes(-(6 + len(body)) % 4) + children
    return struct.pack('<HHH', 6 + len(body), len(value) // 2 if text else len(value), text) + body


def version(number, name):
    def string(k, s):
        b = block(k, (s + '\0').encode('utf-16-le'), True)
        return b + bytes(-len(b) % 4)
    a, b, c = number
    fixed = struct.pack('<13I', 0xfeef04bd, 0x10000, a << 16 | b, c << 16, a << 16 | b, c << 16, *[0] * 7)
    strings = string('ProductName', name) + string('FileVersion', '.'.join(map(str, number)).removesuffix('.0') if number[1] == 2 else '.'.join(map(str, number)))
    return block('VS_VERSION_INFO', fixed, children=block('StringFileInfo', children=block('040904b0', children=strings)))


def number():
    return tuple(int(x) for x in v.product.NAMES['EEP_VERSION'].split('.'))


def differences(**new):
    old = {'font 103': font(), 'version': version((3, 2, 0), 'a name'), 'icon': b'old', 'data 101': b'jpg'}
    return v.compare_resources(old, {**old, 'version': version(number(), 'a name'), 'icon': b'new', **new}, b'new')


def test_the_approved_changes_pass():
    assert differences() == []


def test_a_changed_letter_in_a_font_is_noticed():
    b = bytearray(font())
    at = next(struct.unpack_from('>I', b, 20 + 16 * i)[0] for i in range(b[5]) if b[12 + 16 * i:16 + 16 * i] in (b'glyf', b'CFF '))
    b[at + 200] ^= 1
    assert differences(**{'font 103': bytes(b)})


def test_another_text_or_number_in_the_version_is_noticed():
    assert differences(version=version(number(), 'another name'))
    assert differences(version=version((9, 9, 9), 'a name'))


def test_a_missing_resource_and_another_icon_are_noticed():
    assert v.compare_resources({'version': b'x'}, {}, b'')
    assert differences(icon=b'some other icon')
