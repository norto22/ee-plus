"""package.py refuses a package that is not complete, not ours to replace, or holds something it must not"""
import os
import sys

import pytest

import make
import package
from product import NAMES


@pytest.fixture(scope='module')
def parts(tmp_path_factory):
    """(build folder, data folder) of made-up files"""
    top = tmp_path_factory.mktemp('parts')
    for exe in (NAMES['EEP_DLL'], NAMES['EEP_LAUNCHER_EXE']):
        make.write(str(top / 'build' / exe), b'made up')
    make.package_data(str(top / 'data'))
    return str(top / 'build'), str(top / 'data')


@pytest.fixture
def out(parts, tmp_path):
    folder = str(tmp_path / 'out')
    package.assemble(*parts, folder)
    assert package.problems(folder)[1] == []
    return folder


def run(monkeypatch, parts, folder):
    monkeypatch.setattr(sys, 'argv', ['package.py', '--build', parts[0], '--data', parts[1], '--out', str(folder)])
    package.main()


def test_a_folder_with_files_in_it_is_not_added_to(parts, tmp_path):
    (tmp_path / 'old.txt').write_text('x')
    with pytest.raises(SystemExit, match='is not empty'):
        package.assemble(*parts, str(tmp_path))


def test_missing_data_is_named(parts, tmp_path):
    with pytest.raises(SystemExit, match='(?s)missing:.*dbtechtree.dat'):
        package.assemble(parts[0], str(tmp_path / 'nothing'), str(tmp_path / 'out'))


def test_a_folder_that_is_not_a_package_is_not_replaced(monkeypatch, parts, tmp_path):
    folder = tmp_path / 'photos'
    folder.mkdir()
    (folder / 'mine.jpg').write_text('x')
    with pytest.raises(SystemExit, match='not a package'):
        run(monkeypatch, parts, folder)
    assert os.listdir(folder) == ['mine.jpg']


def test_an_older_package_is_replaced(monkeypatch, parts, out):
    make.write(os.path.join(out, 'left over.txt'), b'x')
    run(monkeypatch, parts, out)
    assert not os.path.exists(os.path.join(out, 'left over.txt')) and package.problems(out)[1] == []


def test_a_file_of_the_game_is_refused(out):
    make.write(os.path.join(out, 'files', 'Empire Earth.exe'), b'MZ')
    assert any('a file of the game itself' in b for b in package.problems(out)[1])


def test_a_name_that_was_not_filled_in_is_refused(out):
    with open(os.path.join(out, 'README.txt'), 'ab') as f:
        f.write(b'@EEP_' + b'NAME@')
    assert 'a name was not filled in: README.txt' in package.problems(out)[1]
