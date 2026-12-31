"""The keyboard and the mouse of a match check (match_smoke.py), by xdotool."""
import subprocess
import time

from match_files import NAMES


class Hands:
    """what needs the game's Wine folder (box), its files (path) and its screen (width, height, tag) from Match"""

    def xdo(self, *args):
        subprocess.run(['xdotool', *map(str, args)], env=self.box.env, check=False, stderr=subprocess.DEVNULL, timeout=30)

    def key(self, name, times=1, pause=0.4):
        for _ in range(times):
            self.xdo('keydown', name)
            time.sleep(0.15)                                # the game looks at its keys once a frame
            self.xdo('keyup', name)
            time.sleep(pause)

    def cursor(self):
        """where the game says its cursor is (MatchProbe=2), or None"""
        try:
            with open(self.path(NAMES['EEP_FILE_PREFIX'] + 'cursor.txt'), encoding='ascii') as f:
                x, y = f.read().split()
            return int(x), int(y)
        except (OSError, ValueError):
            return None

    def pointer(self, x, y):
        self.xdo('mousemove', x, y)
        time.sleep(0.4)                                     # the game's cursor thread has to see it

    def nudge(self, x, y, wait):
        """move the pointer by what the game's cursor is short of x, y; True when the cursor got there"""
        at = self.cursor()
        if at is None:
            self.pointer(x, y)
            return True
        if abs(at[0] - x) > 3 or abs(at[1] - y) > 3:
            self.xdo('mousemove_relative', '--', x - at[0], y - at[1])
        end = time.time() + wait
        while time.time() < end:
            now = self.cursor()
            if abs(now[0] - x) <= 3 and abs(now[1] - y) <= 3:
                return True
            time.sleep(0.2)
        return False

    def move(self, x, y):
        """put the game's cursor at a place. The game counts the pointer's movements and keeps a cursor of its own.
        When the pointer has no room left to move, both are pushed into corners, where they agree again (in a match
        that scrolls the map a little)"""
        x, y = max(0, min(x, self.width - 1)), max(0, min(y, self.height - 1))
        for attempt in range(6):
            if self.nudge(x, y, 2 + attempt):
                return self.cursor()
            if attempt % 2:
                self.pointer(self.width - 1, self.height - 1)
                self.pointer(0, 0)
                self.pointer(x, y)
            else:
                self.pointer(self.width // 2, self.height // 2)
        raise RuntimeError(f'{self.tag}: the cursor is at {self.cursor()}, not at {x},{y}')

    def press(self, button=1):
        self.xdo('mousedown', button)
        time.sleep(0.2)
        self.xdo('mouseup', button)

    def click(self, x, y, button=1, wait=1.0):
        self.move(x, y)
        self.press(button)
        time.sleep(wait)

    def drag(self, x0, y0, x1, y1, wait=1.0):
        """a box, pressed at the first place and let go at the second"""
        self.move(x0, y0)
        self.xdo('mousedown', 1)
        time.sleep(0.4)
        for i in range(1, 5):
            self.move(x0 + (x1 - x0) * i // 4, y0 + (y1 - y0) * i // 4)
        time.sleep(0.4)
        self.xdo('mouseup', 1)
        time.sleep(wait)
