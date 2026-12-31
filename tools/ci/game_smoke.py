"""make game-smoke: start Empire Earth in Wine with 3.10.0's renderer and with this one, and compare.

Needs the game in /work/game/Empire Earth (EEP_GAME names another folder); it is only read. Pictures and logs
go to build/smoke/. Both runs must create the Direct3D 11 device, draw frames and show the same screen."""
import concurrent.futures
import glob
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [HERE, os.path.join(ROOT, 'src')]
import product  # noqa: E402
from winebox import Box  # noqa: E402

GAME = os.environ.get('EEP_GAME', '/work/game/Empire Earth')
BASE = os.environ.get('EEP_BASELINE', '/work/baseline')
OUT = os.path.join(ROOT, 'build', 'smoke')
STARTED = 'HKCU\\' + product.NAMES['EEP_REG_KEY'] + r'\Started'
SECONDS = int(os.environ.get('EEP_SMOKE_SECONDS', '90'))
KEY = r'HKCU\Software\SSSI\Empire Earth'
OLD = product.load(os.path.join(ROOT, 'tests', 'legacy', 'product.h'))
NEW = product.NAMES
WATCHED = 'network: single player, host and join are watched'
MENU_DRAWN = 'frames/s at 1024x768'                          # the films before it are drawn at 640x480
MILESTONES = ('Direct3D 11 backend ready', 'game resolution', 'swap chain', 'frames/s at')


def old_programs():
    """3.10.0's renderer and launcher, built with their own two Makefiles: the picture to compare with"""
    old = os.path.join(ROOT, 'build', 'scratch', 'old')
    shutil.rmtree(old, ignore_errors=True)
    # the newest files are loose in that commit's root: put them where its Makefiles look
    for part, makefile in (('renderer', 'Makefile (1)'), ('launcher', 'Makefile')):
        shutil.copytree(os.path.join(BASE, 'src', part), os.path.join(old, part))
        for f in os.listdir(BASE):
            newer = os.path.join(BASE, f)
            if os.path.isfile(newer) and (os.path.exists(os.path.join(old, part, f)) or f in ('computer.c', 'discord.c', 'gamemodes.c')):
                shutil.copy(newer, os.path.join(old, part, f))
        shutil.copy(os.path.join(BASE, makefile), os.path.join(old, part, 'Makefile'))
        p = subprocess.run(['make', '-j4', '-C', os.path.join(old, part)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if p.returncode:
            sys.exit(f'game-smoke: 3.10.0 does not build ({part}):\n{p.stdout[-3000:]}')
    return [os.path.join(old, 'renderer', OLD['EEP_DLL']), os.path.join(old, 'launcher', OLD['EEP_LAUNCHER_EXE'])]


def copy_game(to):
    """the game's own files; the big ones that are only read are links"""
    shutil.copytree(GAME, to, ignore=shutil.ignore_patterns('Data'))
    os.makedirs(os.path.join(to, 'Data'))
    for name in os.listdir(os.path.join(GAME, 'Data')):
        src, dst = os.path.join(GAME, 'Data', name), os.path.join(to, 'Data', name)
        if name in ('data.ssa', 'Movies', 'Music', 'Campaigns', 'WONLobby Resources'):
            os.symlink(src, dst)
        else:
            shutil.copytree(src, dst) if os.path.isdir(src) else shutil.copy(src, dst)


def play(names, programs, ini, card, tag=''):
    """one run, started from the launcher: (log text, colours in the picture, files the run added, still running)"""
    label = names['EEP_ID'] + ('-card' if card else '') + tag
    with Box(os.path.join(ROOT, 'build', 'scratch', 'smoke', 'run-' + label), card=card) as box:
        folder = os.path.join(box.work, 'game')
        copy_game(folder)
        for p in programs:
            shutil.copy(p, folder)
        with open(os.path.join(folder, names['EEP_INI']), 'w', encoding='utf-8', newline='') as f:
            f.write(ini)
        before = files(folder)
        box.reg(KEY, 'Rasterizer Name', names['EEP_RENDERER_NAME'])
        for name, value in (('Game Bit Depth', 32), ('Texture Bit Depth', 32), ('Game Window Width', 1024), ('Game Window Height', 768)):
            box.reg(KEY, name, value, 'REG_DWORD')
        # not this copy's first start, at which EE+'s launcher takes the monitor's size: both draw at the same one
        box.reg(STARTED, 'Z:' + folder.replace('/', '\\'), '-')
        box.start(names['EEP_LAUNCHER_EXE'], cwd=folder)
        for _ in range(40):                                 # Enter is the launcher's Play
            time.sleep(3)
            box.key('Return')
            if box.running('Empire Earth.exe'):
                break
        end = time.time() + SECONDS
        latest = end + 180                                  # a busy server starts the game slowly
        while time.time() < end:
            time.sleep(5)
            if time.time() > end - 10 and end < latest and MENU_DRAWN not in read_log(folder, names):
                end = min(end + 60, latest)
            if time.time() > end - 50:
                box.key('Escape')                           # past the films, to the main menu; it does nothing there
        alive = box.running('Empire Earth.exe')
        png = os.path.join(OUT, f'game-{label}.png')
        if card:
            colours = own_picture(folder, names, png)
        else:
            colours = box.picture(png)
        box.kill()
        path = os.path.join(folder, names['EEP_LOG'])
        log = read_log(folder, names)
        if log:
            shutil.copy(path, os.path.join(OUT, f'game-{label}.log'))
        with open(os.path.join(box.work, 'stderr.txt'), encoding='utf-8', errors='replace') as f:
            log += ''.join('DXVK ' + line for line in f if 'Found device: NVIDIA' in line)
        return log, colours, sorted(files(folder) - before), alive


def read_log(folder, names):
    path = os.path.join(folder, names['EEP_LOG'])
    if not os.path.exists(path):
        return ''
    with open(path, encoding='latin-1') as f:
        return f.read()


def files(folder):
    return {os.path.relpath(os.path.join(d, x), folder) for d, _, fs in os.walk(folder) for x in fs}


def own_picture(folder, names, png):
    """the frame as the card drew it: the renderer saves it when it finds this file"""
    from PIL import Image
    open(os.path.join(folder, names['EEP_FILE_PREFIX'] + 'trace_now'), 'wb').close()
    end, found = time.time() + 90, []                       # a busy server draws less than one frame a second
    while not found and time.time() < end:
        time.sleep(2)
        found = glob.glob(os.path.join(folder, 'dump_tb_*.bmp'))
    if not found:
        return 0
    time.sleep(6)                                           # the file is whole, and the next one is there
    found = sorted(glob.glob(os.path.join(folder, 'dump_tb_*.bmp')), key=os.path.getmtime)
    with Image.open(found[-1]) as im:
        im.convert('RGB').save(png)
        return len(im.convert('RGB').getcolors(1 << 24))


def same_screen(a, b, card):
    """how much of the picture differs, 0 to 1 (moving water and the cursor differ a little)"""
    from PIL import Image, ImageChops
    pictures = (Image.open(os.path.join(OUT, f'game-{n["EEP_ID"]}{"-card" if card else ""}.png')).convert('L') for n in (a, b))
    # without the black bars beside a 4:3 menu: 3.10.0 saves its frame without them
    x, y = (im.crop(im.point(lambda v: 255 * (v > 16)).getbbox()).resize((320, 200)) for im in pictures)
    d = ImageChops.difference(x, y).histogram()
    return sum(d[24:]) / (320 * 200)


def launcher():
    with Box(os.path.join(ROOT, 'build', 'scratch', 'smoke', 'launcher'), '1280x960') as box:
        return launcher_in(box)


def launcher_in(box):
    folder = os.path.join(box.work, 'game')
    copy_game(folder)
    with open(os.path.join(folder, NEW['EEP_INI']), 'w', encoding='utf-8', newline='') as f:
        f.write(product.stamp(open(os.path.join(ROOT, 'src', 'renderer', 'eeplus_renderer.ini'), encoding='utf-8', newline='').read()))
    shutil.copy(os.path.join(ROOT, 'build', NEW['EEP_DLL']), folder)
    shutil.copy(os.path.join(ROOT, 'build', NEW['EEP_LAUNCHER_EXE']), folder)
    p = box.start(NEW['EEP_LAUNCHER_EXE'], cwd=folder)
    time.sleep(12)
    alive = p.poll() is None
    colours = box.picture(os.path.join(OUT, 'launcher.png'))
    titles = box.windows()
    box.kill()
    bad = []
    if not alive:
        bad.append('the launcher closed by itself')
    if colours < 200:
        bad.append(f'the launcher\'s picture is blank ({colours} colours)')
    if NEW['EEP_TITLE'] not in titles:
        bad.append(f'no window named "{NEW["EEP_TITLE"]}"')
    return bad


def with_line(ini, section, key, value):
    """the settings file with this value in a line that it has already"""
    new, n = re.subn(rf'(?ms)(^\[{section}\].*?^{key}=)\d', rf'\g<1>{value}', ini, count=1)
    if not n:
        sys.exit(f'game-smoke: the settings file has no [{section}] {key}')
    return new


def settings():
    """the settings files of 3.10.0 and of this one, and this one's with the game modes off"""
    with open(os.path.join(BASE, 'ee2k_renderer.ini'), encoding='utf-8', newline='') as f:
        old = with_line(f.read(), 'Debug', 'TraceCalls', 1)                 # the log says the frame rate
    with open(os.path.join(ROOT, 'src', 'renderer', 'eeplus_renderer.ini'), encoding='utf-8', newline='') as f:
        new = with_line(product.stamp(f.read()), 'Debug', 'TraceCalls', 1)
    new = with_line(new, 'Pages', 'MainMenu', 0)                            # the game's own main menu, to compare with 3.10.0's
    return old, new, with_line(new, 'Modes', 'Enabled', 0)


def play_all(ways):
    """every run at the same time: ({what: result of play}, what is wrong with the launcher)"""
    old = old_programs()
    new = [os.path.join(ROOT, 'build', NEW['EEP_DLL']), os.path.join(ROOT, 'build', NEW['EEP_LAUNCHER_EXE'])]
    old_ini, new_ini, modes_off = settings()
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        jobs = {}
        for card in ways:
            how = 'on the card' if card else 'in software'
            jobs[f'3.10.0 {how}'] = pool.submit(play, OLD, old, old_ini, card)
            jobs[f'EE+ {how}'] = pool.submit(play, NEW, new, new_ini, card)
        jobs['EE+ with game modes off'] = pool.submit(play, NEW, new, modes_off, False, '-modes-off')
        window = pool.submit(launcher)
        return {what: job.result() for what, job in jobs.items()}, window.result()


def judge(what, log, colours, added, alive):
    """prints what one run did; what is wrong with it"""
    reached = [m for m in MILESTONES if m in log]
    print(f'{what}: started from the launcher; running at the end: {alive}; reached: {", ".join(reached) or "nothing"}; {colours} colours; new files: {", ".join(added)}')
    print('\n'.join('    ' + line for line in log.splitlines() if re.search('|'.join(MILESTONES + ('Found device',)), line))[:1700])
    bad = [] if alive else ['the game closed by itself']
    bad += [f'the log has no "{m}"' for m in MILESTONES if m not in log]
    bad += ['the picture is blank'] * (colours < 200)
    bad += ['not drawn by the NVIDIA card'] * ('on the card' in what and 'DXVK' not in log)
    if what.startswith('EE+'):                              # which kind of match is played: features that change the game depend on it
        bad += [f'the log has no "{WATCHED}"'] * (WATCHED not in log)
        bad += [f'it wrote {f}' for f in added if 'ee2k' in f.lower()]
    return [f'{what}: {b}' for b in bad]


def main():
    if not os.path.exists(os.path.join(GAME, 'Empire Earth.exe')):
        sys.exit(f'game-smoke: no "Empire Earth.exe" in {GAME}')
    shutil.rmtree(OUT, ignore_errors=True)
    os.makedirs(OUT)
    ways = [False] + [True] * (os.environ.get('EEP_CARD') == '1')
    if len(ways) == 1:
        print('no NVIDIA card passed on: drawn in software only')
    runs, bad = play_all(ways)
    for what, run in runs.items():
        bad += judge(what, *run)
    for card in ways if not bad else []:
        differs = same_screen(OLD, NEW, card)
        print(f'the two pictures {"on the card" if card else "in software"} differ in {differs:.1%} of the screen')
        bad += ['the two pictures show different screens'] * (differs > 0.15)
    if bad:
        print('\n'.join(bad))
        sys.exit(f'game-smoke: FAILED ({len(bad)})')
    print('game-smoke: ok (look at build/smoke/*.png)')


if __name__ == '__main__':
    main()
