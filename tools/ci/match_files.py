"""What match_smoke.py puts into the copy of the game: the project's own package or only the programs, and settings."""
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [HERE, os.path.join(ROOT, 'src')]
import package  # noqa: E402
import product  # noqa: E402

NAMES = product.NAMES
INI = NAMES['EEP_INI']


def data_ready(data):
    """is the interface data there and whole enough for a package?"""
    return all(os.path.isfile(os.path.join(data, 'screen', s, h, 'Data', 'db', 'dbuiforms.dat')) for s in package.SCREENS for h in package.HUDS) \
        and all(os.path.isdir(os.path.join(data, d)) for d in ('art', 'hd', 'buttons', 'modes', 'rules'))


def build_package(data, to):
    """the project's own package from the programs in build/ and the data"""
    package.assemble(os.path.join(ROOT, 'build'), data, to)
    return to


def install(pkg, folder, size, hud):
    """the project's own install script, run by PowerShell on Linux as Setup runs it"""
    script = os.path.join(pkg, NAMES['EEP_FILE_PREFIX'] + 'install.ps1')
    p = subprocess.run(['pwsh', '-NoProfile', '-NonInteractive', '-File', script, '-GameDir', folder, '-SkipRegistry', '-SkipDgVoodoo',
                        '-HudSize', str(hud), '-Screen', size], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=1200, check=False)
    if p.returncode not in (0, 7):
        raise RuntimeError(f'the install script ended with {p.returncode}:\n{p.stdout[-3000:]}')
    return p.stdout


def programs_only(folder):
    """without interface data: the renderer, the launcher and the settings file"""
    for n in (NAMES['EEP_DLL'], NAMES['EEP_LAUNCHER_EXE']):
        shutil.copy(os.path.join(ROOT, 'build', n), folder)
    with open(os.path.join(ROOT, 'src', 'renderer', 'eeplus_renderer.ini'), encoding='utf-8', newline='') as f:
        text = product.stamp(f.read())
    with open(os.path.join(folder, INI), 'w', encoding='utf-8', newline='') as f:
        f.write(text)


def set_ini(path, section, key, value):
    """one line of the settings file, added when it is not there"""
    with open(path, encoding='latin-1', newline='') as f:
        text = f.read()
    end = '\r\n' if '\r\n' in text else '\n'
    part = re.search(rf'(?ms)^\[{re.escape(section)}\][^\n]*\n.*?(?=^\[|\Z)', text)
    if not part:
        text += f'{end}[{section}]{end}{key}={value}{end}'
    else:
        new, n = re.subn(rf'(?m)^{re.escape(key)}=[^\r\n]*', lambda _: f'{key}={value}', part[0])
        if not n:
            head, rest = new.split('\n', 1)
            new = f'{head}\n{key}={value}{end}{rest}'
        text = text[:part.start()] + new + text[part.end():]
    with open(path, 'w', encoding='latin-1', newline='') as f:
        f.write(text)
