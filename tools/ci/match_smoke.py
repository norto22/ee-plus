"""make match-smoke: start Steam's Empire Earth from the EE+ launcher in Wine, start a random map and take pictures.

usage: match_smoke.py [--size 3440x1440] [--hud 100] [--set Section.Key=value ...] [--tag name] [--no-card]

It is also the small library other match checks use:

    with Match(size='3440x1440', hud=100, settings=['Debug.RingTest=2']) as m:
        m.main_menu()
        m.start_random_map()
        m.click(1700, 600)
        m.picture('one-unit')

Pictures and logs go to build/match/<tag>/. Each Match has its own Wine folder and screen, so runs side by side
do not disturb each other. With the interface data (--data, /work/data on the build server) the game is set up by
the project's own package and install script, as a player has it; without, only the programs are copied in."""
import argparse
import os
import re
import shutil
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [HERE, os.path.join(ROOT, 'src')]
from game_smoke import copy_game, own_picture  # noqa: E402
from match_files import INI, NAMES, build_package, data_ready, install, programs_only, set_ini  # noqa: E402
from match_hands import Hands  # noqa: E402
from winebox import Box  # noqa: E402

GAME = os.environ.get('EEP_GAME', '/work/game/Empire Earth')
DATA = os.environ.get('EEP_DATA', '/work/data')
OUT = os.path.join(ROOT, 'build', 'match')
KEY = r'HKCU\Software\SSSI\Empire Earth'
# the menus' buttons as (x from the middle, y) in thousandths of the screen's height: the menus keep their shape
# and stay in the middle on every screen
MENU = {'single player': (0, 346), 'random map': (310, 186), 'start': (172, 950)}
# without the interface data the game stretches its own menus over a wide screen
STRETCHED = {'random map': (555, 186), 'start': (310, 950)}
RUNNING = re.compile(r'probe: ok 1 time (\d+)')
# EE+'s own menu pages are turned off: the way to a match goes over the game's menus, whose places are known
PLAIN_MENUS = ['Pages.MainMenu=0', 'Pages.SinglePlayer=0', 'Pages.RandomMap=0', 'Pages.Loading=0']


class Match(Hands):
    """one Steam game in a Wine folder of its own, driven by xdotool"""
    data, game = DATA, GAME                                 # the package's data and the game to copy

    def __init__(self, size='3440x1440', hud=100, settings=(), tag=None, card=None):
        self.size, self.hud = size, int(hud)
        self.width, self.height = map(int, size.split('x'))
        self.card = os.environ.get('EEP_CARD') == '1' if card is None else card
        self.tag = tag or f'{size}-{hud}'
        self.out = os.path.join(OUT, self.tag)
        # in /tmp, which is memory in the containers: the renderer writes its log line by line, and on the build
        # server's disks a frame that is logged then takes seconds
        self.work = os.path.join(tempfile.gettempdir(), f'eeplus-match-{os.getpid()}-{self.tag}')
        self.settings = ['Debug.TraceCalls=1', 'Debug.MatchProbe=2', 'Update.Check=0', *PLAIN_MENUS, *settings]
        self.box = None

    # ---------------------------------------------------------------- setting up
    def __enter__(self):
        shutil.rmtree(self.out, ignore_errors=True)
        os.makedirs(self.out)
        self.box = Box(self.work, self.size, card=self.card)
        self.folder = os.path.join(self.box.work, 'game')
        self.prepare()
        return self

    def __exit__(self, *_):
        self.keep_log()
        self.box.__exit__()
        shutil.rmtree(self.work, ignore_errors=True)

    def prepare(self):
        copy_game(self.folder) if self.game == GAME else shutil.copytree(self.game, self.folder, symlinks=True)
        if data_ready(self.data):
            text = install(build_package(self.data, os.path.join(self.box.work, 'pkg')), self.folder, self.size, self.hud)
            with open(os.path.join(self.out, 'install.log'), 'w', encoding='utf-8') as f:
                f.write(text)
        else:
            print(f'{self.tag}: no interface data in {self.data}: the game keeps its own menus and HUD')
            programs_only(self.folder)
        for line in self.settings:
            self.setting(line, reload=False)
        self.box.reg(KEY, 'Rasterizer Name', NAMES['EEP_RENDERER_NAME'])
        # sensitivity 50: the game's cursor moves one pixel for one pixel of the screen's pointer (vanilla.c)
        for name, value in (('Game Bit Depth', 32), ('Texture Bit Depth', 32), ('Game Window Width', self.width), ('Game Window Height', self.height),
                            ('Mouse Sensitivity', 50)):
            self.box.reg(KEY, name, value, 'REG_DWORD')

    # ---------------------------------------------------------------- the log and the settings
    def path(self, name):
        return os.path.join(self.folder, name)

    def log(self):
        try:
            with open(self.path(NAMES['EEP_LOG']), encoding='latin-1') as f:
                return f.read()
        except OSError:
            return ''

    def keep_log(self):
        with open(os.path.join(self.out, NAMES['EEP_LOG']), 'w', encoding='latin-1') as f:
            f.write(self.log())

    def wait_log(self, pattern, limit=120, after=0):
        """the first match of `pattern` in the log after character `after`; RuntimeError after `limit` seconds"""
        end = time.time() + limit
        while time.time() < end:
            found = re.compile(pattern).search(self.log(), after)
            if found:
                return found
            time.sleep(1)
        raise RuntimeError(f'{self.tag}: the log never said "{pattern}"')

    def setting(self, line, reload=True):
        """'Section.Key=value' into the settings file; reload: the running game reads it again (what it reads once stays)"""
        name, value = line.split('=', 1)
        section, key = name.split('.', 1)
        set_ini(self.path(INI), section, key, value)
        if reload:
            open(self.path(NAMES['EEP_FILE_PREFIX'] + 'reload'), 'wb').close()
            time.sleep(2)

    # ---------------------------------------------------------------- pictures
    def picture(self, name):
        """the screen as build/match/<tag>/<name>.png; returns the path"""
        png = os.path.join(self.out, name + '.png')
        if self.card:                                       # the card does not draw on the virtual screen
            for f in os.listdir(self.folder):
                if f.startswith('dump_tb_'):
                    os.remove(self.path(f))
            own_picture(self.folder, NAMES, png)
        else:
            self.box.picture(png)
        return png

    def trace(self, name, act=None):
        """log every draw of the next 12 frames into build/match/<tag>/<name>/; act() is run right after the trigger"""
        to = os.path.join(self.out, name)
        os.makedirs(to, exist_ok=True)
        for f in os.listdir(self.folder):
            if f.startswith('dump_tb_'):
                os.remove(self.path(f))
        open(self.path(NAMES['EEP_FILE_PREFIX'] + 'trace_now'), 'wb').close()
        if act:
            act()
        time.sleep(10)
        text = self.log()                                   # the renderer cuts the front off a log that grew large
        with open(os.path.join(to, 'trace.log'), 'w', encoding='latin-1') as f:
            f.write(text[max(0, text.rfind('trace from frame')):])
        from PIL import Image
        for f in sorted(os.listdir(self.folder)):
            if f.startswith('dump_tb_'):
                with Image.open(self.path(f)) as im:
                    im.convert('RGB').save(os.path.join(to, f[:-4] + '.png'))
        return to

    # ---------------------------------------------------------------- into a match
    def running(self):
        return self.box.running('Empire Earth.exe')

    def start_game(self):
        """the launcher, then Enter for its Play button"""
        self.box.start(NAMES['EEP_LAUNCHER_EXE'], cwd=self.folder)
        for _ in range(40):
            time.sleep(3)
            self.box.key('Return')
            if self.running():
                return
        raise RuntimeError(f'{self.tag}: the launcher did not start the game')

    def main_menu(self):
        """start the game and pass the films; Escape does nothing in the main menu"""
        self.start_game()
        self.wait_log('frames/s at', limit=240)
        for _ in range(40):                                 # the menus are up when the game draws at the screen's size
            self.key('Escape', pause=6)
            if f'game resolution {self.size}' in self.log():
                break
        time.sleep(10)
        if not self.running():
            raise RuntimeError(f'{self.tag}: the game ended before the main menu')

    def menu_place(self, button):
        dx, dy = MENU[button] if data_ready(self.data) else STRETCHED.get(button, MENU[button])
        return self.width // 2 + dx * self.height // 1000, dy * self.height // 1000

    def start_random_map(self):
        """Single Player, Random Map, Start; then wait until the log says the match runs"""
        for button in ('single player', 'random map', 'start'):
            self.click(*self.menu_place(button), wait=10)
        self.wait_match()

    def match_time(self):
        """the game time of the renderer's last probe line (one every 10 s), in ms; 0 before there is one"""
        found = RUNNING.findall(self.log())
        return int(found[-1]) if found else 0

    def wait_match(self, limit=600):
        """until the probe's game time is past zero and goes on"""
        end = time.time() + limit
        first = 0
        while time.time() < end:
            now = self.match_time()
            if first and now > first:
                return
            first = first or now
            time.sleep(3)
        raise RuntimeError(f'{self.tag}: no match is running (game time {self.match_time()})')


def arguments(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--size', default=os.environ.get('EEP_MATCH_SIZE', '3440x1440'))
    ap.add_argument('--hud', default=os.environ.get('EEP_MATCH_HUD', '100'), choices=('100', '115', '130'))
    ap.add_argument('--set', action='append', default=os.environ.get('EEP_MATCH_SET', '').split(), metavar='Section.Key=value')
    ap.add_argument('--tag', default=os.environ.get('EEP_MATCH_TAG'))
    ap.add_argument('--data', default=DATA)
    ap.add_argument('--no-card', action='store_true')
    return ap.parse_args(argv)


def main(argv=None):
    a = arguments(argv)
    if not os.path.exists(os.path.join(GAME, 'Empire Earth.exe')):
        sys.exit(f'match-smoke: no "Empire Earth.exe" in {GAME}')
    Match.data = a.data
    with Match(a.size, a.hud, a.set, a.tag, False if a.no_card else None) as m:
        m.main_menu()
        m.picture('main-menu')
        m.start_random_map()
        m.picture('match')
        alive = m.running()
    if not alive:
        sys.exit('match-smoke: FAILED, the game closed by itself')
    print(f'match-smoke: ok (look at {m.out})')


if __name__ == '__main__':
    main()
