"""tools/release/sign_setup.py; what the launcher makes of a signature is in tests/c/test_launcher.c"""
import os
import re
import stat
import subprocess
import sys

import pytest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, 'tools', 'release'))
import sign_setup  # noqa: E402


@pytest.fixture
def key(tmp_path, monkeypatch):
    path = str(tmp_path / 'keys' / 'k.pem')
    monkeypatch.setenv('EEP_UPDATE_KEY', path)
    monkeypatch.setattr(sign_setup, 'HEADER', str(tmp_path / 'update_key.h'))
    monkeypatch.setattr(sign_setup, 'ROOT', str(tmp_path))
    assert sign_setup.main(['key']) == 0
    return path


def test_the_key_is_for_its_owner_only_and_never_replaced(key):
    assert stat.S_IMODE(os.stat(key).st_mode) == 0o600
    with open(key, 'rb') as f:
        before = f.read()
    sign_setup.main(['key'])
    with open(key, 'rb') as f:
        assert f.read() == before


def test_the_header_has_only_the_public_half(key, tmp_path):
    text = (tmp_path / 'update_key.h').read_text()
    assert bytes(int(x, 16) for x in re.findall(r'0x([0-9a-f]{2})', text)) == sign_setup.public_key(key)
    assert len(sign_setup.public_key(key)) == 64


def test_a_signature_is_right_for_its_file_and_version_only(key, tmp_path):
    exe = tmp_path / 'Setup.exe'
    exe.write_bytes(b'MZ made up')
    assert sign_setup.main(['sign', str(exe), '3.12.0']) == 0
    text = (tmp_path / 'Setup.exe.sig').read_text()
    assert sign_setup.main(['check', str(exe)]) == 0
    assert not sign_setup.check(str(exe), text.replace('3.12.0', '3.13.0'), key)
    exe.write_bytes(b'MZ made uq')
    assert sign_setup.main(['check', str(exe)]) == 1


def test_another_key_than_the_launchers_does_not_sign(key, tmp_path, monkeypatch):
    other = str(tmp_path / 'other.pem')
    sign_setup.make_key(other)
    monkeypatch.setenv('EEP_UPDATE_KEY', other)
    (tmp_path / 'Setup.exe').write_bytes(b'MZ')
    with pytest.raises(SystemExit, match='not the key'):
        sign_setup.main(['sign', str(tmp_path / 'Setup.exe'), '3.12.0'])
    assert not (tmp_path / 'Setup.exe.sig').exists()


def test_numbers_with_leading_zeros_survive_the_two_forms():
    for raw in (b'\0' * 31 + b'\1' + b'\xff' * 32, b'\x7f' * 32 + b'\0\x80' + b'\1' * 30):
        assert sign_setup.der_to_raw(sign_setup.raw_to_der(raw)) == raw


def test_no_private_key_is_in_the_repository():
    files = subprocess.run(['git', 'ls-files', '-co', '--exclude-standard'], cwd=ROOT, capture_output=True, text=True, check=False).stdout.split('\n')
    names = [f for f in files if f] or [os.path.join(d, f) for d, _, fs in os.walk(ROOT) for f in fs if '.git' not in d and 'build' not in d]
    for n in names:
        p = os.path.join(ROOT, n)
        if os.path.isfile(p) and os.path.getsize(p) < 1 << 20:
            with open(p, 'rb') as f:
                assert b'PRIVATE ' + b'KEY-----' not in f.read(), n


def test_verify_needs_no_private_key_and_wants_the_version(key, tmp_path):
    exe = tmp_path / 'Setup.exe'
    exe.write_bytes(b'MZ made up')
    sign_setup.main(['sign', str(exe), '3.12.0'])
    os.unlink(key)
    assert sign_setup.main(['verify', str(exe), '3.12.0']) == 0
    assert sign_setup.main(['verify', str(exe), '3.13.0']) == 1
    exe.write_bytes(b'MZ made uq')
    assert sign_setup.main(['verify', str(exe), '3.12.0']) == 1
