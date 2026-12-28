"""tree-check, paths-check and docs-check notice what they are there for (make prove-checks breaks the code for the others)"""
import os

import pytest

import checks

AUDIT = '''### F1 a thing
**High** · `src/version.h:1`

| 1 | do it | F1 | it matters | S |
'''


def with_text(monkeypatch, path, change):
    """the check reads `path` as change(its text)"""
    real = checks.text
    monkeypatch.setattr(checks, 'text', lambda p, *root: change(real(p, *root)) if p == path and not root else real(p, *root))


def test_docs_check_accepts_a_small_audit(monkeypatch):
    with_text(monkeypatch, 'docs/AUDIT.md', lambda _: AUDIT)
    assert checks.docs_check() == []


@pytest.mark.parametrize('old, new, says', [
    ('**High**', '**Big**', 'F1 has no severity'),
    ('| S |', '| soon |', 'improvement 1 has no size'),
    ('version.h:1`', 'version.h:9999`', 'the file is shorter'),
    ('version.h:1`', 'nothing.h:1`', 'no such file'),
    ('| F1 |', '| F7 |', 'F7, which is not a finding'),
    ('| 1 | do it | F1 | it matters | S |', '', 'no ranked list'),
    ('### F1 a thing', '', 'no findings')])
def test_docs_check_names_what_is_wrong_with_the_audit(monkeypatch, old, new, says):
    assert old in AUDIT
    with_text(monkeypatch, 'docs/AUDIT.md', lambda _: AUDIT.replace(old, new))
    assert any(says in line for line in checks.docs_check())


@pytest.mark.parametrize('page, change, says', [
    ('README.md', lambda t: t.replace(checks.product.NAMES['EEP_VERSION'] + '</h1>', '4.0</h1>'), 'the title does not say'),
    ('README.md', lambda t: t + '\n<img src="docs/images/gone.jpg">', 'README.md links docs/images/gone.jpg'),
    ('docs/index.html', lambda t: t + '\n<img src="images/gone.jpg">', 'docs/index.html links images/gone.jpg'),
    ('BUILDING.md', lambda t: t + '\nsee `src/gone.py`\n', 'BUILDING.md names src/gone.py')])
def test_docs_check_names_a_wrong_page(monkeypatch, page, change, says):
    with_text(monkeypatch, page, change)
    assert any(says in line for line in checks.docs_check())


def test_tree_check_names_stray_missing_and_double_files(monkeypatch):
    files, read = checks.tree(), checks.read
    monkeypatch.setattr(checks, 'differences', lambda: [x for x in read('tools/ci/expected-edits.txt').decode().splitlines() if not x.startswith('# ')])
    assert checks.tree_check() == []
    monkeypatch.setattr(checks, 'tree', lambda: [f for f in files if f != 'LICENSE'] + ['stray.txt', 'src/copy.h'])
    monkeypatch.setattr(checks, 'read', lambda p, *root: {'stray.txt': b'x', 'src/copy.h': read('src/version.h')}.get(p) or read(p, *root))
    bad = '\n'.join(checks.tree_check())
    assert 'does not belong in the root: stray.txt' in bad
    assert 'missing from the root: LICENSE' in bad
    assert 'the same file twice: src/version.h = src/copy.h' in bad


@pytest.mark.skipif(not os.path.isdir(checks.BASE), reason='needs the 3.10.0 files (EEP_BASELINE)')
def test_tree_check_shows_a_line_that_differs_from_3_10_0(monkeypatch):
    with_text(monkeypatch, 'src/installer/eeplus_uninstall.ps1', lambda t: t + 'Remove-Item C:\\ -Recurse\n')
    bad = '\n'.join(checks.tree_check())
    assert 'expected-edits.txt does not list' in bad and 'Remove-Item C:' in bad


@pytest.mark.parametrize('line', ['/ho' + 'me/somebody/work', '/tm' + 'p/claude-0/x', 'C:\\Us' + 'ers\\somebody\\x'])
def test_paths_check_names_a_path_of_one_machine(monkeypatch, line):
    monkeypatch.setattr(checks, 'NEEDS', [])
    assert checks.paths_check() == []
    with_text(monkeypatch, 'src/sst.py', lambda t: t + line)
    assert ['src/sst.py' in x and 'a path of one machine' in x for x in checks.paths_check()] == [True]


def test_paths_check_names_a_script_that_does_not_ask_for_its_variable(monkeypatch):
    monkeypatch.setattr(checks, 'NEEDS', [('src/product.py', ['get', 'EEP_NAME'])])
    assert ['src/product.py without its variable' in x for x in checks.paths_check()] == [True]
