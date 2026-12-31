"""make prove-checks: break the code on purpose, once for each check, and see that the check fails and says where.

Works on copies of the tree in build/scratch; the tree itself is not touched."""
import concurrent.futures
import os
import re
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BUILD = os.path.join(ROOT, 'build')
SCRATCH = os.path.join(BUILD, 'scratch', 'broken')
# (what is broken, file, text, replacement, make target and its variables, what the check must say)
CASES = (
    ('one expected value in a test', 'tests/python/test_product.py', "== 'a EEPlusDisplay.dll", "== 'b EEPlusDisplay.dll", 'test-python', r'FAILED tests/python/test_product\.py::\w+'),
    ('an unused variable in the C code', 'src/launcher/launcher.c', 'int WINAPI wWinMain(', 'static void broken(void) { int never_used = 1; }\nint WINAPI wWinMain(', 'lint', r'launcher\.c:\d+.*never_used'),
    ('an unused import in a script', 'src/package.py', 'import argparse\n', 'import argparse\nimport json\n', 'lint', r'src/package\.py:\d+.*json'),
    ('the old name in a launcher text', 'src/launcher/launcher.c', 'L"Open the launcher when the game starts"', 'L"Open Re-Vision when the game starts"', 'names-check',
     r'src/launcher/launcher\.c:\d+: .*Open Re-Vision'),
    ('a file missing from the package list', 'tools/ci/package-manifest.txt', 'built      files/EEPlusDisplay.dll\n', '', 'package-test', r'not in package-manifest\.txt: files/EEPlusDisplay\.dll'),
    ('the ultrawide textures missing from the package list', 'tools/ci/package-manifest.txt', 'generated  files/Data/Textures/eeplw_*.sst\n', '', 'package-test',
     r'not in package-manifest\.txt: files/Data/Textures/eeplw_'),
    ('a misspelled texture in the package list', 'tools/ci/package-manifest.txt', 'eepl_civbuilder_back_*.sst', 'eepl_civbilder_back_*.sst', 'names-check',
     r'package-manifest\.txt lists the texture "eepl_civbilder'),
    ('a colour of the old theme', 'src/look.h', 'LOOK_INK = 0x1f1e18', 'LOOK_INK = 0x0c1729', 'look-check', r'src/look\.h:\d+: 0x0c1729 is a colour of the old navy theme'),
    ('a misspelled folder in an install script', 'src/installer/eeplus_install.ps1', "$here 'files-hd'", "$here 'file-hd'", 'names-check', r'eeplus_install\.ps1 looks for "file-hd"'),
    ('a mistake in a shader', 'src/renderer/shaders/ffp.hlsl', 'float4 ps_minimap(QO i) : SV_Target {', 'float4 ps_minimap(QO i) : SV_Target { return not_there;', 'all',
     r'ffp\.hlsl.*not_there'),
    ('a router reply that names another address', 'src/renderer/net.c', 'else if (!OWN(b.host))', 'else if (0)', 'test-c ONLY=net', r'FAIL  URLBase with another address is refused'),
    ('an update that is not signed by EE+', 'src/launcher/update.inc', '|| !signature_ok(key, mh, sb)', '', 'test-c ONLY=launcher', r"FAIL  another key's signature: refused"),
    ('an archive name that leaves the folder', 'src/ssa.py', "p.strip(' .') == ''", "p == ''", 'test-python', r'FAILED tests/python/test_ssa\.py::test_a_name_that_leaves_the_folder'),
    ('an uninstaller that leaves the exe patched', 'src/installer/eeplus_uninstall.ps1', 'if ($Undo) { $from = $p[2]; $to = $p[1] }', 'if ($Undo) { $from = $p[1] }', 'install-test ONLY=round_trip',
     r'round_trip.*Empire Earth\.exe is changed'),
    ('another registry path in an install script', 'src/installer/eeplus_uninstall.ps1', r'HKCU:\@EEP_REG_KEY@', r'HKCU:\Software\Other', 'lint', r'eeplus_uninstall\.ps1:\d+: registry path "Software.Other'),
)


def not_needed(folder, names):
    """what no case uses: 4 GB with a few finished Setups and other sessions' copies of the tree in .claude"""
    if folder == ROOT:
        return [n for n in names if n in ('.git', '.claude', 'out')]
    if folder == BUILD:
        return [n for n in names if n in ('scratch', 'smoke', 'data', 'package-test', 'try', 'pkg', 'release', 'bench', 'match') or 'Setup' in n]
    if folder == os.path.join(BUILD, 'tests'):
        return [n for n in names if n.endswith('.bmp')]     # the pages' pictures, up to 20 MB each
    return []


def broken(case):
    what, path, text, replacement, target, says = case
    copy = os.path.join(SCRATCH, re.sub(r'\W+', '-', what))
    shutil.copytree(ROOT, copy, ignore=not_needed)
    with open(os.path.join(copy, path), encoding='utf-8', newline='') as f:
        source = f.read()
    if text not in source:
        return f'{what}: "{text.strip()}" is no longer in {path}: change the case in prove_checks.py'
    with open(os.path.join(copy, path), 'w', encoding='utf-8', newline='') as f:
        f.write(source.replace(text, replacement, 1))
    p = subprocess.run(['make', *target.split()], cwd=copy, env={**os.environ, 'MAKEFLAGS': '', 'WINEPREFIX': copy + ' wine'}, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    for used in (copy, copy + ' wine'):                    # the build server has them in memory
        shutil.rmtree(used, ignore_errors=True)
    line = next((x for x in p.stdout.splitlines() if re.search(says, x)), None)
    if p.returncode == 0 or not line:
        return f'{what}: make {target} ended with {p.returncode} and did not name it:\n{p.stdout[-1500:]}'
    print(f'ok   {what}: make {target} fails: {line.strip()[:170]}')
    return None


def main():
    shutil.rmtree(os.path.dirname(SCRATCH), ignore_errors=True)     # with what the other checks left: the build server has it in memory
    if os.path.exists(os.path.join(ROOT, '.git')):         # the copies have no git: they read this list of the tree's files
        subprocess.run([sys.executable, 'tools/ci/checks.py', 'list'], cwd=ROOT, check=True)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        bad = [b for b in pool.map(broken, CASES) if b]
    if bad:
        print('\n'.join(bad))
        sys.exit(f'prove-checks: FAILED ({len(bad)})')
    print('prove-checks: ok')


if __name__ == '__main__':
    main()
