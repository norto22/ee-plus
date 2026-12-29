"""tools/ci/release.sh: which pull requests may become a release, and what is sent to GitHub"""
import os
import subprocess

import pytest

from product import NAMES

SCRIPT = os.path.join(os.path.dirname(__file__), '..', '..', 'tools', 'ci', 'release.sh')
VERSION = 'v' + NAMES['EEP_VERSION']


@pytest.fixture
def release(tmp_path):
    """run release.sh with a made-up git (`tags` is its answer) and gh: (exit code, output, gh's arguments, gh's input)"""
    for name, text in (('git', 'printf %s "$TAGS"'), ('gh', 'printf "%s\\n" "$@" > "$0.args"; cat > "$0.input"')):
        (tmp_path / name).write_text(f'#!/bin/bash\n{text}\n')
        (tmp_path / name).chmod(0o755)

    def run(step, title, body='- Something new', tags=''):
        p = subprocess.run(['bash', SCRIPT, step], capture_output=True, text=True, check=False,
                           env={**os.environ, 'PATH': f'{tmp_path}:{os.environ["PATH"]}', 'TAGS': tags, 'PR_TITLE': title, 'PR_BODY': body, 'MERGED_AS': 'abc123'})
        sent = [(tmp_path / f'gh.{x}').read_text() if (tmp_path / f'gh.{x}').exists() else '' for x in ('args', 'input')]
        return p.returncode, p.stdout + p.stderr, *sent
    return run


def test_a_good_pull_request_passes_and_check_sends_nothing(release):
    assert release('check', VERSION) == (0, '', '', '')


@pytest.mark.parametrize('title', ['1.0.0', 'v1.0', 'v1.0.0.0', 'v01.0.0', 'V1.0.0', 'v1.0.0-beta', 'v1.0.0 ', 'Release v1.0.0', 'v1.0.0\nx', '', '$(touch x)'])
@pytest.mark.parametrize('step', ['check', 'publish'])
def test_a_title_that_is_not_a_version_is_refused(release, step, title):
    code, said, args, _ = release(step, title)
    assert code == 1 and 'must be a version' in said and args == ''


@pytest.mark.parametrize('change, why', [({'title': 'v999.0.0'}, 'src/version.h says'), ({'tags': 'abc refs/tags/x'}, 'used already'),
                                         ({'body': ''}, 'description is empty'), ({'body': ' \r\n\t'}, 'description is empty')])
def test_other_reasons_to_refuse(release, change, why):
    code, said, args, _ = release('publish', **{'title': VERSION, **change})
    assert code == 1 and why in said and args == ''


def test_the_release_gets_the_title_and_the_description_as_they_are(release):
    body = '## New\n\n- "quotes", `code`, $HOME and $(id)\n- ünïcode'
    code, _, args, sent = release('publish', VERSION, body)
    assert code == 0 and sent == body + '\n'
    assert args.splitlines() == ['release', 'create', VERSION, '--target', 'abc123', '--title', VERSION, '--notes-file', '-']
