"""make release (tools/release/stage.sh) and tools/ci/release.sh, in a made-up repository and with a made-up gh:
which pull requests may become a release, and that none goes out without the Setup made from its source"""
import hashlib
import os
import re
import shutil
import subprocess
import sys

import pytest

from product import NAMES

ROOT = os.path.join(os.path.dirname(__file__), '..', '..')
VERSION = 'v' + NAMES['EEP_VERSION']
ASSET = NAMES['EEP_SETUP_ASSET']
# keeps one release in the folder GH_STATE: its notes in "body", its files in "files"; every change is a line in "log"
GH = '''#!/usr/bin/env python3
import os, shutil, sys
a, state = sys.argv[1:], os.environ['GH_STATE']
body, files, log = (os.path.join(state, x) for x in ('body', 'files', 'log'))
if a[:2] == ['release', 'view']:
    if not os.path.exists(body):
        sys.exit('release not found')
    print(open(body).read())
elif a[:2] == ['release', 'download']:
    for name in (a[i + 1] for i, x in enumerate(a) if x == '--pattern'):
        shutil.copy(os.path.join(files, name), a[a.index('--dir') + 1])
elif a[0] == 'release':
    with open(log, 'a') as f:
        f.write(' '.join(x if os.sep not in x else os.path.basename(x) for x in a[1:]) + '\\n')
    if a[1] == 'upload':
        os.makedirs(files, exist_ok=True)
        for x in a[3:5]:
            shutil.copy(x, files)
    elif '--notes' in a or '--notes-file' in a:
        if os.path.exists(os.path.join(state, 'swap')):
            shutil.copy(os.path.join(state, 'swap'), os.path.join(files, sorted(os.listdir(files))[0]))
        with open(body, 'w') as f:
            f.write(a[a.index('--notes') + 1] if '--notes' in a else sys.stdin.read())
'''


class Repo:
    def __init__(self, tmp):
        self.dir, self.state = tmp / 'repo', tmp / 'state'
        self.state.mkdir()
        for f in ('src/product.py', 'src/product.h', 'src/version.h', 'tools/ci/release.sh', 'tools/release/stage.sh', 'tools/release/sign_setup.py'):
            (self.dir / f).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy(os.path.join(ROOT, f), self.dir / f)
        (self.dir / 'src/launcher').mkdir()
        (tmp / 'bin').mkdir()
        (tmp / 'bin/gh').write_text(GH)
        (tmp / 'bin/gh').chmod(0o755)
        self.env = {**os.environ, 'PATH': f'{tmp / "bin"}:{os.environ["PATH"]}', 'GH_STATE': str(self.state), 'EEP_UPDATE_KEY': str(tmp / 'key.pem'),
                    'PYTHONDONTWRITEBYTECODE': '1', 'GIT_CONFIG_GLOBAL': os.devnull, 'GIT_CONFIG_NOSYSTEM': '1'}
        self.env.pop('EEP_PRODUCT_H', None)
        self.run(sys.executable, 'tools/release/sign_setup.py', 'key')
        self.run('git', 'init', '-q', '--bare', str(tmp / 'origin'))
        self.run('git', 'init', '-q', '-b', 'work')
        self.run('git', 'remote', 'add', 'origin', str(tmp / 'origin'))
        self.commit()
        self.setup = tmp / 'EE Plus Setup.exe'
        self.make_setup()

    def run(self, *args, **env):
        p = subprocess.run(args, cwd=self.dir, env={**self.env, **env}, capture_output=True, text=True, check=False)
        return p.returncode, p.stdout + p.stderr

    def commit(self):
        self.run('git', 'add', '-A')
        code, said = self.run('git', '-c', 'user.name=t', '-c', 'user.email=t@example.invalid', 'commit', '-qm', 'x')
        assert code == 0, said

    def make_setup(self, version=VERSION[1:]):
        self.setup.write_bytes(b'MZ' + f'ProductVersion\0\0{version}\0'.encode('utf-16-le'))

    def stage(self):
        return self.run('bash', 'tools/release/stage.sh', str(self.setup))

    def release(self, step, title=VERSION, body='- Something new', clean=None):
        """clean: the checksum from Defender's look, by default that of the Setup that was staged"""
        (self.state / 'log').unlink(missing_ok=True)
        clean = hashlib.sha256(self.setup.read_bytes()).hexdigest() if clean is None else clean
        code, said = self.run('bash', 'tools/ci/release.sh', step, PR_TITLE=title, PR_BODY=body, MERGED_AS='abc123', CLEAN=clean)
        return code, said, (self.state / 'log').read_text() if (self.state / 'log').exists() else ''


@pytest.fixture
def repo(tmp_path):
    return Repo(tmp_path)


@pytest.fixture
def staged(repo):
    code, said = repo.stage()
    assert code == 0, said
    return repo


def test_check_passes_and_changes_nothing(staged):
    code, said, log = staged.release('check')
    assert (code, log) == (0, ''), said


def test_merging_publishes_the_draft_with_the_title_and_the_description_as_they_are(staged):
    body = '## New\n\n- "quotes", `code`, $HOME and $(id)\n- ünïcode'
    code, said, log = staged.release('publish', body=body)
    assert code == 0, said
    assert log == f'edit {VERSION} --draft=false --latest --target abc123 --title {VERSION} --notes-file -\n'
    assert (staged.state / 'body').read_text() == body + '\n'
    assert sorted(os.listdir(staged.state / 'files')) == [ASSET, ASSET + '.sig']


def test_no_release_of_a_setup_defender_has_not_looked_at(staged):
    for clean in '', 'of another one', hashlib.sha256(b'').hexdigest():
        code, said, log = staged.release('publish', clean=clean)
        assert code == 1 and 'Defender has not looked at this Setup' in said and log == ''
    looked_at = hashlib.sha256(staged.setup.read_bytes()).hexdigest()
    staged.setup.write_bytes(staged.setup.read_bytes() + b'made again under the same version')
    assert staged.stage()[0] == 0
    code, said, log = staged.release('publish', clean=looked_at)
    assert code == 1 and 'Defender has not looked at this Setup' in said and log == ''
    assert staged.release('publish')[0] == 0


def test_a_setup_replaced_while_it_is_published_is_taken_back(staged):
    (staged.state / 'swap').write_bytes(b'MZ another one')
    code, said, log = staged.release('publish')
    assert code == 1 and 'was replaced while it was published' in said
    assert log.splitlines()[-1] == f'edit {VERSION} --draft'


def test_the_workflow_publishes_only_after_defenders_look():
    with open(os.path.join(ROOT, '.github/workflows/release.yml'), encoding='utf-8') as f:
        jobs = dict(re.findall(r'(?ms)^  (\w+):\n(.*?)(?=^  \w+:\n|\Z)', f.read().split('\njobs:\n')[1]))
    assert set(jobs) == {'check', 'defender', 'publish'}
    assert 'needs: defender' in jobs['publish'] and 'CLEAN: ${{ needs.defender.outputs.clean }}' in jobs['publish']
    assert 'needs: check' in jobs['defender'] and 'windows_trial.ps1' in jobs['defender']
    assert not re.search(r'always\(\)|failure\(\)|cancelled\(\)|continue-on-error', ''.join(jobs.values()))


@pytest.mark.parametrize('step', ['check', 'publish'])
def test_no_release_without_setup(repo, step):
    code, said, log = repo.release(step)
    assert code == 1 and 'has no Setup yet' in said and log == ''


def test_no_release_with_the_setup_of_other_source(staged):
    with open(staged.dir / 'src/product.h', 'a', encoding='utf-8') as f:
        f.write('/* changed */\n')
    staged.commit()
    code, said, log = staged.release('publish')
    assert code == 1 and 'made from other source' in said and log == ''


@pytest.mark.parametrize('name, content', [(ASSET, b'MZ something else'), (ASSET + '.sig', b'version=1\n'), (ASSET, None), (ASSET + '.sig', None)])
def test_no_release_with_a_changed_or_missing_file(staged, name, content):
    f = staged.state / 'files' / name
    f.unlink()
    if content:
        f.write_bytes(content)
    code, said, log = staged.release('publish')
    assert code == 1 and 'not whole or not signed' in said and log == ''


@pytest.mark.parametrize('title', ['1.0.0', 'v1.0', 'v1.0.0.0', 'v01.0.0', 'V1.0.0', 'v1.0.0-beta', 'v1.0.0 ', 'Release v1.0.0', 'v1.0.0\nx', '', '$(touch x)'])
def test_a_title_that_is_not_a_version_is_refused(staged, title):
    code, said, log = staged.release('publish', title)
    assert code == 1 and 'must be a version' in said and log == ''


@pytest.mark.parametrize('change, why', [({'title': 'v999.0.0'}, 'src/version.h says'), ({'body': ''}, 'description is empty'), ({'body': ' \r\n\t'}, 'description is empty')])
def test_other_reasons_to_refuse(staged, change, why):
    code, said, log = staged.release('publish', **change)
    assert code == 1 and why in said and log == ''


def test_a_version_that_is_out_is_not_released_or_staged_again(staged):
    staged.run('git', 'tag', VERSION)
    staged.run('git', 'push', '-q', 'origin', VERSION)
    code, said, log = staged.release('publish')
    assert code == 1 and 'used already' in said and log == ''
    code, said = staged.stage()
    assert code == 1 and 'is out already' in said


def test_only_a_setup_of_this_version_and_the_committed_source_is_staged(repo):
    repo.make_setup('0.0.1')
    code, said = repo.stage()
    assert code == 1 and 'not version' in said
    repo.make_setup()
    header = repo.dir / 'src/product.h'
    header.write_text(header.read_text() + '/* changed */\n')
    code, said = repo.stage()
    assert code == 1 and 'not committed' in said
    repo.commit()
    os.utime(repo.setup, (1, 1))
    code, said = repo.stage()
    assert code == 1 and 'newer than Setup' in said
    assert not (repo.state / 'log').exists()


def test_staging_again_replaces_the_setup(staged):
    staged.setup.write_bytes(staged.setup.read_bytes() + b'second')
    code, said = staged.stage()
    assert code == 0, said
    assert (staged.state / 'files' / ASSET).read_bytes().endswith(b'second')
    assert staged.release('check')[0] == 0
