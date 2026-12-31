"""make bench: what four jobs cost in 3.10.0 and now (milliseconds of CPU, smaller is better).

3.10.0 is built from the baseline, as in game_smoke.py. Fails when a job does not cost less than before
(draw calls: when they cost clearly more)."""
import concurrent.futures
import os
import subprocess
import sys

import game_smoke
from winebox import Box

ROOT = game_smoke.ROOT
OUT = os.path.join(ROOT, 'build', 'bench')
OLD = os.path.join(ROOT, 'build', 'scratch', 'old', 'renderer')
NEW = os.path.join(ROOT, 'src', 'renderer')
CC = ['i686-w64-mingw32-gcc', '-std=gnu11', '-O2', '-w', '-static-libgcc']
LIBS = ['-ld3d11', '-ldxguid', '-lgdi32', '-luser32', '-lwinmm', '-lws2_32', '-lole32']
# the program made from tools/ci/bench: the renderer's file it includes, the macro that names that file, its shaders
# (units needs memory at the game's addresses: see tests/c/no_shaders)
PROGRAMS = {'units': ('matchinfo.c', 'MATCHINFO', 'tests/c/no_shaders'), 'picture': ('dd_main.c', 'DD_MAIN', 'build/gen')}
# (program, its argument, what is measured, unit, at most this part of the earlier time)
JOBS = (
    ('units', '', 'walking the unit list, 400 units', 'ms per second of play', 1),
    ('picture', 'cursor', 'putting the picture under the cursor back', 'ms each time', 1),
    ('picture', 'minimap', 'a change of the minimap', 'ms each time', 1),
    ('picture', 'draws', 'a thousand draw calls', 'ms', 1.3),               # not made faster, only not slower
)


def build(program, which, folder):
    part, macro, shaders = PROGRAMS[program]
    exe = os.path.join(OUT, f'{program}-{which}.exe')
    others = [os.path.join(folder, f) for f in sorted(os.listdir(folder)) if f.endswith('.c') and f != part]
    subprocess.run([*CC, f'-D{macro}="{folder}/{part}"', '-I' + folder, '-I' + os.path.join(ROOT, 'src'), '-I' + os.path.join(ROOT, shaders), '-o', exe,
                    os.path.join(ROOT, 'tools', 'ci', 'bench', program + '.c'), *others, *LIBS], check=True)
    return exe


def measure(box, exe, argument):
    runs = []
    for _ in range(3):                                      # the best of three: another program only makes it slower
        p = subprocess.run(['wine', exe, *filter(None, [argument])], cwd=OUT, env=box.env, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, timeout=120)
        if p.returncode:
            sys.exit(f'bench: {os.path.basename(exe)} {argument} ended with {p.returncode}: {p.stdout.strip()}')
        runs.append(float(p.stdout.split()[-1]))
    return min(runs), p.stdout.partition(')')[0].lstrip('(') if argument else ''


def main():
    os.makedirs(OUT, exist_ok=True)
    game_smoke.old_programs()
    with concurrent.futures.ThreadPoolExecutor(4) as pool:      # built together, timed one after the other
        made = {(p, which): pool.submit(build, p, which, folder) for p in PROGRAMS for which, folder in (('old', OLD), ('new', NEW))}
        made = {key: job.result() for key, job in made.items()}
    slower = []
    with Box(os.path.join(ROOT, 'build', 'scratch', 'bench'), card=os.environ.get('EEP_CARD') == '1') as box:
        for program, argument, what, unit, limit in JOBS:
            (old, _), (new, card) = (measure(box, made[program, which], argument) for which in ('old', 'new'))
            print(f'{what}: {old:.3f} before, {new:.3f} now ({unit}){", " + card if card else ""}')
            if new >= old * limit:
                slower.append(what)
    if slower:
        sys.exit('bench: FAILED, too slow: ' + '; '.join(slower))
    print('bench: ok')


if __name__ == '__main__':
    main()
