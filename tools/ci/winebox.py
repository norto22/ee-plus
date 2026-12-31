"""A throw-away Windows for the checks: a Wine folder of its own on a screen of its own."""
import os
import resource
import shutil
import subprocess
import tempfile
import threading
import time


class Box:
    fresh = None
    lock = threading.Lock()

    def __init__(self, work, size='1920x1200', card=False):
        """card: draw with the NVIDIA card (DXVK, Vulkan) instead of in software. Its driver does not draw on this
        screen: use the renderer's own picture then, not picture()"""
        # without a limit (Docker's default) a stray read above 2 GB makes the stack grow over all of the game's upper memory:
        # the next thing that asks for memory, mostly Direct3D, then crashes
        resource.setrlimit(resource.RLIMIT_STACK, (8 << 20, resource.getrlimit(resource.RLIMIT_STACK)[1]))
        self.work = work
        shutil.rmtree(work, ignore_errors=True)
        os.makedirs(work)
        self.screen = subprocess.Popen(['Xvfb', '-displayfd', '1', '-screen', '0', f'{size}x24', '-nolisten', 'tcp'],
                                       stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
        self.env = {**os.environ, 'DISPLAY': ':' + self.screen.stdout.readline().strip(), 'WINEPREFIX': os.path.join(work, 'wine'),
                    'WINEDEBUG': '-all', 'WINEDLLOVERRIDES': 'mscoree,mshtml=;winedbg.exe=d', 'LIBGL_ALWAYS_SOFTWARE': '1'}
        with Box.lock:                                      # a new Wine folder takes half a minute: the first one is copied
            if not Box.fresh:
                Box.fresh = os.path.join(tempfile.mkdtemp(), 'wine')
                env = {**self.env, 'WINEPREFIX': Box.fresh}
                subprocess.run(['wineboot', '-i'], env=env, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=300)
                subprocess.run(['wineserver', '-w'], env=env, check=False, timeout=120)
        shutil.copytree(Box.fresh, self.env['WINEPREFIX'], symlinks=True)
        if card:
            del self.env['LIBGL_ALWAYS_SOFTWARE']
            self.env['WINEDLLOVERRIDES'] += ';d3d11,dxgi=n'
            self.env.update(DXVK_LOG_LEVEL='info', DXVK_LOG_PATH='none')          # to the error output, see start()
            for dll in ('d3d11.dll', 'dxgi.dll'):
                shutil.copy(os.path.join('/opt/dxvk', dll), os.path.join(self.env['WINEPREFIX'], 'drive_c', 'windows', 'system32'))

    def __enter__(self):
        return self

    def __exit__(self, *_):
        subprocess.run(['wineserver', '-k'], env=self.env, check=False)
        self.screen.terminate()
        self.screen.wait()

    def settle(self):
        subprocess.run(['wineserver', '-w'], env=self.env, check=False, timeout=120)

    def reg(self, key, name, value, kind='REG_SZ', view=32):
        subprocess.run(['wine', 'reg', 'add', key, '/v', name, '/t', kind, '/d', str(value), '/f', f'/reg:{view}'],
                       env=self.env, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=60)

    def run(self, exe, *args, cwd=None, timeout=300):
        return subprocess.run(['wine', exe, *args], cwd=cwd, env=self.env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                              check=False, timeout=timeout).returncode

    def start(self, exe, *args, cwd=None, **env):
        return subprocess.Popen(['wine', exe, *args], cwd=cwd, env={**self.env, **env}, stdout=subprocess.DEVNULL,
                                stderr=open(os.path.join(self.work, 'stderr.txt'), 'ab'))

    def running(self, exe):
        """is this program running in this Wine folder?"""
        for pid in filter(str.isdigit, os.listdir('/proc')):
            try:
                with open(f'/proc/{pid}/cmdline', 'rb') as c, open(f'/proc/{pid}/environ', 'rb') as e:
                    if exe.encode() in c.read() and f'WINEPREFIX={self.env["WINEPREFIX"]}'.encode() in e.read().split(b'\0'):
                        return True
            except OSError:
                continue                                    # it ended while we looked
        return False

    def kill(self):
        subprocess.run(['wineserver', '-k'], env=self.env, check=False)
        time.sleep(1)

    def picture(self, path):
        """a screenshot; returns how many colours it has (a blank screen has 1)"""
        subprocess.run(['import', '-window', 'root', path], env=self.env, check=True, stderr=subprocess.DEVNULL, timeout=60)
        from PIL import Image
        with Image.open(path) as im:
            return len(im.convert('RGB').getcolors(1 << 24))

    def settled(self, path, unlike=None, limit=90):
        """wait for a picture that is drawn, stands still and is not `unlike`; returns its pixels (after `limit` seconds: as it is)"""
        from PIL import Image
        last, end = None, time.time() + limit
        while True:
            colours = self.picture(path)
            with Image.open(path) as im:
                now = im.convert('RGB').tobytes()
            if (now == last and now != unlike and colours >= 50) or time.time() > end:
                return now
            last = now
            time.sleep(1.5)

    def key(self, name):
        subprocess.run(['xdotool', 'key', name], env=self.env, check=False, stderr=subprocess.DEVNULL)

    def windows(self):
        return subprocess.run(['xwininfo', '-root', '-tree'], env=self.env, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, check=False).stdout
