"""src/ssa.py on made-up archives. The launcher's reader (src/launcher/archive.inc) has the same cases in tests/c/test_archive.c."""
import hashlib
import os
import struct

import pytest

import ssa

KNOWN = bytes([0, 4, 0x82, 0x24, 0x25, 0x8f, 0x80, 0x7f])               # the format's published example
STEAM = '/work/game/Empire Earth/Data/data.ssa'


def implode(data):
    """packed the simplest way the format allows: only single bytes, then the end mark"""
    bits = ''.join('0' + f'{b:08b}'[::-1] for b in data) + '1' + '0000000' + '11111111'
    bits += '0' * (-len(bits) % 8)
    return bytes([0, 4]) + bytes(int(bits[i:i + 8][::-1], 2) for i in range(0, len(bits), 8))


def packed(data, size=None):
    return b'PK01' + struct.pack('<II', len(data) if size is None else size, 0) + implode(data)


def archive(files, **wrong):
    """an archive of [(name, bytes)]; `wrong` changes numbers of the first entry or of the header"""
    n = sum(4 + len(name) + 1 + 12 for name, _ in files)
    at, entries, body = 16 + n, b'', b''
    for i, (name, data) in enumerate(files):
        w = wrong if i == 0 else {}
        first, size = w.get('first', at + len(body)), w.get('size', len(data))
        entries += struct.pack('<I', w.get('name', len(name) + 1)) + name.encode('latin-1') + b'\0'
        entries += struct.pack('<III', first, w.get('last', first + size - 1) & 0xffffffff, size)
        body += data
    return b'rass' + struct.pack('<III', wrong.get('version', 1), 0, wrong.get('directory', n)) + entries + body


@pytest.fixture
def put(tmp_path):
    def f(data):
        (tmp_path / 'data.ssa').write_bytes(data)
        return str(tmp_path / 'data.ssa')
    return f


def test_the_published_example_is_unpacked():
    assert ssa.explode(KNOWN, 13) == b'AIAIAIAIAIAIA'


@pytest.mark.parametrize('jobs', [1, 2])
def test_every_file_is_written_with_small_letters(put, tmp_path, jobs):
    text = bytes(range(256)) * 3
    path = put(archive([('DB\\DbThing.dat', packed(text)), ('textures\\A b.SST', b'as it is'), ('empty.txt', packed(b''))]))
    assert ssa.extract(path, str(tmp_path / 'out'), jobs) == (3, len(text) + 8)
    assert (tmp_path / 'out/db/dbthing.dat').read_bytes() == text
    assert (tmp_path / 'out/textures/a b.sst').read_bytes() == b'as it is'
    assert ssa.Archive(path).read('db\\dbTHING.dat') == text


@pytest.mark.parametrize('name', ['..\\evil.txt', 'a\\..\\..\\evil.txt', '\\evil.txt', '/evil.txt', 'C:\\evil.txt', 'a:b', 'a\\\\b', '. .\\x', 'aux', 'x\\NUL.txt'])
def test_a_name_that_leaves_the_folder_stops_it_before_anything_is_written(put, tmp_path, name):
    path = put(archive([('good.txt', b'x'), (name, b'evil')]))
    with pytest.raises(ssa.BadArchive, match='leaves the folder'):
        ssa.extract(path, str(tmp_path / 'out' / 'deep'))
    assert sorted(os.listdir(tmp_path)) == ['data.ssa']


@pytest.mark.parametrize('wrong', [
    {'directory': 0xfffffff0}, {'name': 0xffffffff}, {'name': 0}, {'name': 3}, {'first': 0}, {'first': 0xfffffff0}, {'size': 0x7fffffff},
    {'last': 5}, {'version': 2}])
def test_wrong_numbers_are_refused(put, wrong):
    path = put(archive([('db\\one.dat', b'12345'), ('two.dat', b'6')], **wrong))
    with pytest.raises(ssa.BadArchive):
        ssa.Archive(path)


@pytest.mark.parametrize('cut', [0, 3, 15, 20, 40, -1])
def test_a_cut_off_archive_is_refused(put, cut):
    with pytest.raises(ssa.BadArchive):
        ssa.Archive(put(archive([('db\\one.dat', b'12345'), ('two.dat', b'6')])[:cut]))


def test_the_same_name_twice_is_refused(put):
    with pytest.raises(ssa.BadArchive, match='twice'):
        ssa.Archive(put(archive([('A.dat', b'1'), ('a.DAT', b'2')])))


@pytest.mark.parametrize('data', [
    packed(b'hello', 4), packed(b'hello', 6), packed(b'hello' * 20)[:-30], b'PK01\5\0', packed(b'x', 0xffffffff),
    b'PK01' + struct.pack('<II', 5, 0) + b'\7\4aaaa',                          # not an implode stream
    b'PK01' + struct.pack('<II', 13, 0) + bytes([0, 4, 0xff, 0xff, 0xff])])    # points before its start, or ends
def test_wrong_packed_data_is_refused(data):
    with pytest.raises(ssa.BadArchive):
        ssa.unpack(data)


@pytest.mark.skipif(not os.path.exists(STEAM), reason='only where the build server lends the Steam copy')
def test_the_steam_copys_button_list():
    data = ssa.Archive(STEAM).read('db/dbbuttons.dat')
    assert hashlib.sha256(data).hexdigest() == '129055010318a8eb216bd95d595aa1666c18d18fa33b78d26755ddbcaa274aba'
