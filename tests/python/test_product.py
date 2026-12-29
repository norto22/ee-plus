import os
import re
import struct

import pytest

import product

SRC = os.path.dirname(os.path.abspath(product.__file__))


def header(name):
    with open(os.path.join(SRC, name), encoding='utf-8') as f:
        return f.read()


def test_stamp_fills_in_names_and_keeps_line_ends():
    assert product.stamp('a @EEP_DLL@\r\nb\n') == 'a EEPlusDisplay.dll\r\nb\n'


def test_stamp_stops_at_an_unknown_name():
    with pytest.raises(SystemExit, match='EEP_NOPE'):
        product.stamp('@EEP_NOPE@')


def test_texture_prefixes_fit_and_do_not_match_the_games_own_names():
    n = product.NAMES
    assert len(n['EEP_TEX_PREFIX']) <= 5 and len(n['EEP_TEX_WIDE_PREFIX']) <= 7
    assert n['EEP_TEX_PREFIX'].startswith(n['EEP_TEX_STEM'])
    assert n['EEP_TEX_PREFIX'] not in 'sheep_walk'


def test_picture_file_mark_is_the_one_the_renderer_reads():
    magic = int(re.search(r'EEP_HD_MAGIC\s+(0x[0-9a-f]+)', header('product.h'))[1], 16)
    assert struct.pack('<I', magic) == product.HD_MAGIC


def test_version_text_and_numbers_agree():
    t = header('version.h')
    text = re.search(r'EEP_VERSION\s+"([\d.]+)"', t)[1]
    numbers = re.search(r'EEP_VERSION_NUMBERS\s+([\d,]+)', t)[1]
    assert numbers == text.replace('.', ',') + ',0'


def test_the_new_header_has_every_name_of_the_old_one():
    old = product.load(os.path.join(SRC, '..', 'tests', 'legacy', 'product.h'))
    gone = {n for n in old if n.startswith('EEP_FONT_')}                       # the navy look's fonts, up to 3.11.0
    assert set(old) - gone <= set(product.NAMES)


def test_the_names_that_mark_a_re_vision_install_are_the_ones_it_really_used():
    """setup-check makes its folders from the EEP_FOREIGN names, so it can not notice a wrong one"""
    old = product.load(os.path.join(SRC, '..', 'tests', 'legacy', 'product.h'))
    n = product.NAMES
    assert (n['EEP_FOREIGN_BACKUP'], n['EEP_FOREIGN_DLL'], n['EEP_FOREIGN_TOOLS']) == (old['EEP_BACKUP_DIR'], old['EEP_DLL'], old['EEP_TOOLS_DIR'])


def test_the_update_check_ships_switched_on():
    """the repository is part of the program: no settings file can name another one"""
    assert re.findall(r'(?m)^#define EEP_UPDATE_ON (.*?)\r?$', header('launcher/update.inc')) == ['1']
    assert not re.search(r'(?m)^(Repo|Asset)=', header('renderer/eeplus_renderer.ini'))


def test_setup_gets_registry_paths_with_single_backslashes(tmp_path):
    """NSIS takes a backslash as it is: the doubled ones of the C header would name another key"""
    product.main(['nsh', str(tmp_path / 'product.nsh')])
    lines = (tmp_path / 'product.nsh').read_text(encoding='utf-8').splitlines()
    assert '!define EEP_REG_KEY "Software\\EE Plus"' in lines
    assert len(lines) == len(product.NAMES)


@pytest.mark.parametrize('value', [None, ''])
def test_a_folder_that_is_not_set_is_named(monkeypatch, value):
    """an empty variable is not a folder either: it would read from the root of the disk"""
    import paths
    monkeypatch.delenv('EEP_UNPACKED', raising=False)
    if value is not None:
        monkeypatch.setenv('EEP_UNPACKED', value)
    with pytest.raises(SystemExit, match='^set EEP_UNPACKED: '):
        paths.need('EEP_UNPACKED')
