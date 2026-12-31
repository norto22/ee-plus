"""make trial-onegame: can Steam's EE-AOC.exe play a mission of Empire Earth's Greek campaign? (#104, A30)

usage: trial_onegame.py [--no-card]

It makes the one game's folder by hand from the two clean copies (never written): both games under C:\\Games\\OneGame,
Empire Earth's Greek campaign beside The Art of Conquest's own, and the two registry values by which The Art of
Conquest finds Empire Earth's data. EE+'s renderer draws. Pictures and logs go to build/match/onegame/."""
import argparse
import os
import shutil
import struct
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(os.path.dirname(os.path.dirname(HERE)), 'src')]
from match_smoke import INI, NAMES, Match, set_ini  # noqa: E402
import product  # noqa: E402

GAMES = os.environ.get('EEP_GAMES', '/work/game')
EE, AOC = 'Empire Earth', 'Empire Earth - The Art of Conquest'
CAMPAIGN = 'EETheGreeks.ssa'
EE_KEY = r'HKCU\Software\SSSI\Empire Earth'
AOC_KEY = r'HKCU\Software\Mad Doc Software\EE-AOC'
INSTALL = r'\Games\OneGame'                                 # without the drive: the program puts "Installed From Volume" before it


# addresses in Steam's EE-AOC.exe, from matching it with Empire Earth.exe (the plan's aoc-map.json): the mouse (its
# cursor's x and y are the floats at +4 and +8)
MOUSE = 0x931924
# the menus' buttons at 1024x768, the size The Art of Conquest draws its own menus in
TO_MISSION = (('single-player', 510, 266), ('play-campaign', 748, 246), ('custom-campaign', 748, 513), ('the-greeks', 319, 493))
BRIEFING_DONE = (810, 690)
PAGES = ('MainMenu', 'SinglePlayer', 'SavedGames', 'Settings', 'GameMenu', 'Questions', 'Briefing', 'Loading', 'RandomMap', 'GameTools', 'Civilization', 'Campaigns', 'Wiki')
# in the first mission at 1920x1080: Hierakles where the mission puts him, and a place to send him
HERO, THERE = (959, 500), (1500, 750)


class OneGame(Match):
    """The Art of Conquest in the hand-made folder"""
    EXE = 'EE-AOC.exe'

    def __init__(self, card=None, size='1920x1080'):
        super().__init__(size, tag='onegame', card=card)

    def prepare(self):
        top = os.path.join(self.box.env['WINEPREFIX'], 'drive_c', 'Games', 'OneGame')
        for name in (EE, AOC):
            shutil.copytree(os.path.join(GAMES, name), os.path.join(top, name))
        self.folder = os.path.join(top, AOC)
        shutil.copy(os.path.join(top, EE, 'Data', 'Campaigns', CAMPAIGN), os.path.join(self.folder, 'Data', 'Campaigns'))
        shutil.copy(os.path.join(os.path.dirname(os.path.dirname(HERE)), 'build', NAMES['EEP_DLL']), self.folder)
        with open(os.path.join(os.path.dirname(os.path.dirname(HERE)), 'src', 'renderer', 'eeplus_renderer.ini'), encoding='utf-8', newline='') as f:
            text = product.stamp(f.read())
        with open(os.path.join(self.folder, INI), 'w', encoding='utf-8', newline='') as f:
            f.write(text)
        # EE+'s own pages are off: the way to the mission goes over the game's menus, whose places are known
        pages = [('Pages', key, 0) for key in PAGES]
        for section, key, value in [('Debug', 'TraceCalls', 1), ('Launcher', 'OpenWithGame', 0), ('Update', 'Check', 0), *pages]:
            set_ini(os.path.join(self.folder, INI), section, key, value)
        self.box.reg(EE_KEY, 'Installed From Volume', 'C:')
        self.box.reg(EE_KEY, 'Installed From Directory', f'{INSTALL}\\{EE}\\')
        self.box.reg(AOC_KEY, 'Rasterizer Name', NAMES['EEP_RENDERER_NAME'])
        for name, value in (('Game Bit Depth', 32), ('Texture Bit Depth', 32), ('Game Window Width', self.width),
                            ('Game Window Height', self.height), ('Mouse Sensitivity', 50)):
            self.box.reg(AOC_KEY, name, value, 'REG_DWORD')

    # ---------------------------------------------------------------- the game's memory, read only
    def peek(self, address, form):
        """the values at `address` in the running EE-AOC.exe, or None: the renderer's MatchProbe knows only Empire Earth"""
        prefix = f'WINEPREFIX={self.box.env["WINEPREFIX"]}'.encode()
        for pid in filter(str.isdigit, os.listdir('/proc')):
            try:
                with open(f'/proc/{pid}/cmdline', 'rb') as c, open(f'/proc/{pid}/environ', 'rb') as e:
                    if self.EXE.encode() not in c.read() or prefix not in e.read().split(b'\0'):
                        continue
                with open(f'/proc/{pid}/mem', 'rb', 0) as mem:
                    mem.seek(address)
                    return struct.unpack(form, mem.read(struct.calcsize(form)))
            except (OSError, ValueError, struct.error):
                continue
        return None

    def pointed(self, at, form):
        base = self.peek(at, '<I')
        return self.peek(base[0], form) if base and base[0] else None

    def cursor(self):
        got = self.pointed(MOUSE, '<4x2f')
        return (round(got[0]), round(got[1])) if got else None

    def move(self, x, y):
        """The Art of Conquest moves its cursor more than the pointer, so go there in several shrinking steps"""
        for step in range(30):
            at = self.cursor()
            if at is None:
                raise RuntimeError(f'{self.tag}: the game\'s cursor cannot be read')
            if abs(at[0] - x) <= 4 and abs(at[1] - y) <= 4:
                return at
            if step % 10 == 9:                              # the pointer has no room left: both into a corner
                self.pointer(self.width - 1, self.height - 1)
                self.pointer(0, 0)
                continue
            dx, dy = x - at[0], y - at[1]
            self.xdo('mousemove_relative', '--', int(dx / 1.5) or (dx > 0) - (dx < 0), int(dy / 1.5) or (dy > 0) - (dy < 0))
            time.sleep(0.8)
        raise RuntimeError(f'{self.tag}: the cursor is at {self.cursor()}, not at {x},{y}')

    def running(self):
        return self.box.running(self.EXE)

    def start_game(self):
        self.box.start(self.EXE, cwd=self.folder)


    # ---------------------------------------------------------------- the way to the mission
    def main_menu(self):
        self.start_game()
        self.wait_log('frames/s at', limit=300)
        for _ in range(20):
            self.key('Escape', pause=10)
            if 'game resolution 1024x768' in self.log():
                break
        time.sleep(20)
        self.xdo('mousemove_relative', '--', 1, 0)          # the game measures the mouse by its smallest movement
        if not self.running():
            raise RuntimeError(f'{self.tag}: EE-AOC.exe stopped at start (see {self.out})')

    def cutscene(self):
        """are the black bars of a cutscene there?"""
        from PIL import Image
        png = self.picture('now')
        if not os.path.exists(png):
            return None
        with Image.open(png) as im:
            return im.size == (self.width, self.height) and im.convert('L').crop((0, self.height * 9 // 10, self.width, self.height)).getextrema()[1] < 16

    def wait_cutscene(self, there, limit=900):
        end = time.time() + limit
        while self.cutscene() is not there:
            if time.time() > end or not self.running():
                raise RuntimeError(f'{self.tag}: the mission\'s cutscene never {"began" if there else "ended"}')
            time.sleep(20)

    def mission(self):
        """the Greeks' first mission, to the moment the player has control"""
        for name, x, y in TO_MISSION:
            self.click(x, y, wait=25)
            self.picture(name)
        self.click(251, 718, wait=120)                      # Start
        self.picture('briefing')
        self.click(*BRIEFING_DONE, wait=30)
        self.wait_cutscene(True)
        self.wait_cutscene(False)
        time.sleep(10)

    def order(self):
        """select Hierakles and send him somewhere: the two pictures the trial is judged by"""
        self.click(*HERO, wait=5)
        self.picture('order-before')
        self.click(*THERE, button=3, wait=12)
        self.picture('order-after')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--no-card', action='store_true')
    a = ap.parse_args()
    with OneGame(card=False if a.no_card else None) as m:
        m.main_menu()
        m.mission()
        m.order()
        if not m.running():
            sys.exit(f'trial-onegame: FAILED, EE-AOC.exe closed (see {m.out})')
    print(f'trial-onegame: the mission ran; look at order-before.png and order-after.png in {m.out}')


if __name__ == '__main__':
    main()
