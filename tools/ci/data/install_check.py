"""Install "EE Plus Setup.exe" into a copy of the Steam game in Wine and start the game from the launcher, as a player
does: tools/ci/data/run.sh try. usage: install_check.py <the game> <Setup.exe> <folder for pictures and logs>

Needs the real game and the real package, so it is not part of make check. The pictures are to be looked at.
Wine has no PowerShell: a small powershell.exe hands Setup's calls to the image's PowerShell 7. That one sees no
registry, so what the game has in it afterwards comes from the launcher's first start alone."""
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.dirname(HERE), os.path.join(HERE, '..', '..', '..', 'src')]
from product import NAMES  # noqa: E402
from winebox import Box  # noqa: E402

# powershell.exe for Wine: leaves its command line in a file, starts the shell script below and waits for the exit code
SHIM = r'''
#include <stdio.h>
#include <windows.h>
int wmain(int argc, wchar_t **argv)
{
    STARTUPINFOW si = { .cb = sizeof si };
    PROCESS_INFORMATION pi;
    int code = 1;
    FILE *f = _wfopen(L"C:\\ps-args.new", L"wb");
    if (!f) return 1;
    for (int i = 1; i < argc; i++) { char t[2000]; WideCharToMultiByte(CP_UTF8, 0, argv[i], -1, t, sizeof t, 0, 0); fprintf(f, "%s\n", t); }
    fclose(f);
    DeleteFileW(L"C:\\ps-code");
    MoveFileExW(L"C:\\ps-args.new", L"C:\\ps-args", MOVEFILE_REPLACE_EXISTING);
    wchar_t line[] = L"Z:\\bin\\bash @SCRIPT@";
    if (!CreateProcessW(NULL, line, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return 1;
    for (int i = 0; i < 6000 && !(f = _wfopen(L"C:\\ps-code", L"rb")); i++) Sleep(200);
    if (f) { fscanf(f, "%d", &code); fclose(f); }
    return code;
}
'''
SCRIPT = '''#!/bin/bash
cd "$WINEPREFIX/drive_c"
args=()
while IFS= read -r a; do
    case $a in [A-Za-z]:*) a=$(winepath -u "$a" 2>/dev/null) ;; esac
    [ "$a" = -ExecutionPolicy ] || [ "$a" = Bypass ] || args+=("$a")
done < ps-args
unset OS                             # Wine says Windows_NT, but this PowerShell has none of its tools
pwsh "${args[@]}" >> ps-log 2>&1
echo $? > ps-code.new
mv ps-code.new ps-code
'''


def powershell(box):
    c = os.path.join(box.env['WINEPREFIX'], 'drive_c')
    script, source, exe = (os.path.join(box.work, n) for n in ('ps.sh', 'ps.c', 'ps.exe'))
    with open(script, 'w', encoding='utf-8') as f:
        f.write(SCRIPT)
    with open(source, 'w', encoding='utf-8') as f:
        f.write(SHIM.replace('@SCRIPT@', script))
    subprocess.run(['i686-w64-mingw32-gcc', '-municode', '-o', exe, source], check=True)
    for d in ('system32', 'syswow64'):
        if os.path.isdir(os.path.join(c, 'windows', d)):
            to = os.path.join(c, 'windows', d, 'WindowsPowerShell', 'v1.0')
            os.makedirs(to, exist_ok=True)
            shutil.copy(exe, os.path.join(to, 'powershell.exe'))
            shutil.copy(exe, os.path.join(c, 'windows', d, 'powershell.exe'))
    box.env['WINEDLLOVERRIDES'] += ';powershell.exe=n'              # not Wine's own, which does nothing
    return os.path.join(c, 'ps-log')


def values(box):
    """the game's settings in the registry, from Wine's own file"""
    with open(os.path.join(box.env['WINEPREFIX'], 'user.reg'), encoding='latin-1') as f:
        part = re.search(r'^\[Software\\\\SSSI\\\\Empire Earth\].*?(?=^\[|\Z)', f.read(), re.S | re.M)
    return dict(re.findall(r'^"([^"]+)"=(.*)$', part[0], re.M)) if part else {}


def files(folder):
    return {os.path.relpath(os.path.join(d, x), folder) for d, _, fs in os.walk(folder) for x in fs}


def install(box, setup, folder, out):
    """Setup, silent: its exit code"""
    before = files(folder)
    log = powershell(box)
    code = box.run(setup, '/S', timeout=1800)
    if os.path.exists(log):
        shutil.copy(log, os.path.join(out, 'install.log'))
    time.sleep(10)
    print(f'Setup ended with {code}, {len(files(folder) - before)} new files')
    return code


def open_launcher(box, folder, picture):
    if box.running(NAMES['EEP_LAUNCHER_EXE']):
        print('Setup started the launcher')
    else:
        box.start(NAMES['EEP_LAUNCHER_EXE'], '--here', cwd=folder)
    start = time.time()
    while box.picture(picture) < 200 and time.time() < start + 180:
        time.sleep(1)
    print(f'the launcher drew its window after {time.time() - start:.0f} s')
    time.sleep(3)
    box.picture(picture)


def main_menu(box, folder, picture):
    """Play, then past the films: (is the game running, how many colours it shows)"""
    for _ in range(20):
        box.key('Return')
        time.sleep(3)
        if box.running('Empire Earth.exe'):
            break
    log = os.path.join(folder, NAMES['EEP_LOG'])
    end = time.time() + 400                             # a busy server needs minutes to start it
    while time.time() < end and not (os.path.exists(log) and 'MainMenu opens' in open(log, encoding='latin-1').read()):
        time.sleep(4)
        box.key('Escape')
    time.sleep(10)
    return box.running('Empire Earth.exe'), box.picture(picture)


def show(box, folder, out):
    for f in (NAMES['EEP_LOG'], NAMES['EEP_BACKUP_DIR'] + '/screen.txt', NAMES['EEP_BACKUP_DIR'] + '/manifest.txt'):
        if os.path.exists(os.path.join(folder, f)):
            shutil.copy(os.path.join(folder, f), out)
    time.sleep(3)                                       # Wine writes its registry
    for k, v in values(box).items():
        if k.startswith(('Game ', 'Texture Bit', 'Rasterizer Name')):
            print(f'  {k} = {v}')


def main(game, setup, out):
    os.makedirs(out, exist_ok=True)
    with Box(os.path.join(out, 'box'), '1920x1080') as box:
        top = os.path.join(box.work, 'Steam', 'steamapps', 'common', 'Empire Earth')
        folder = os.path.join(top, 'Empire Earth')
        shutil.copytree(game, folder)
        box.reg(r'HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Steam App 254760', 'InstallLocation', 'Z:' + top.replace('/', '\\'), view=64)
        code = install(box, setup, folder, out)
        open_launcher(box, folder, os.path.join(out, 'launcher.png'))
        alive, colours = main_menu(box, folder, os.path.join(out, 'main-menu.png'))
        box.kill()
        show(box, folder, out)
        print(f'the game is {"still running" if alive else "NOT running"}, the picture has {colours} colours')
        shutil.rmtree(os.path.join(box.work, 'Steam'), ignore_errors=True)
        return 0 if code == 0 and alive and colours > 500 else 1


if __name__ == '__main__':
    sys.exit(main(*sys.argv[1:]))
