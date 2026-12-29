"""make test-c: compile tests/c/*.c for Windows and run them in Wine."""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, 'build', 'tests')
CC = ['i686-w64-mingw32-gcc', '-std=gnu11', '-O1', '-Wall', '-Wno-unused-function', '-Wno-unused-parameter', '-Isrc', '-static-libgcc']
RENDERER = sys.argv[1:]                 # the Makefile's list
LIBS = ['-ld3d11', '-ldxguid', '-lgdi32', '-luser32', '-lwinmm', '-lws2_32']
LAUNCHER = ['src/third_party/blast.c', '-municode', '-lgdi32', '-luser32', '-lole32', '-loleaut32', '-luuid', '-lshell32', '-lwinhttp', '-lbcrypt', '-ladvapi32']
# the renderer's files a test includes as they are, to reach their static functions; it is linked with all the others
INCLUDES = {
    'net': ['net.c'],
    'match_modes': ['gamemodes.c'],
    'match_info': ['matchinfo.c'],
    'match_computer': ['computer.c'],
    'match_vanilla': ['vanilla.c'],
    'match_start': ['eeplus_renderer.c'],
    'match_panel': ['panel.c', 'lang.c'],
    'match_report': ['graphs.c'],
    'graphics_dd': ['dd_main.c'],
    'graphics_d3d': ['dd_main.c', 'd3d_device.c', 'hud.c'],
    'graphics_text': ['text.c'],
    'graphics_post': ['post.c'],
}
TESTS = {
    'test_launcher': ['tests/c/test_launcher.c', *LAUNCHER],
    'test_archive': ['tests/c/test_archive.c', *LAUNCHER],
    **{f'test_{name}': ['-Itests/c/no_shaders' if name.startswith('match_') else '-Ibuild/gen', f'tests/c/test_{name}.c', *(f for f in RENDERER if os.path.basename(f) not in parts), *LIBS]
       for name, parts in INCLUDES.items()},
}


def main():
    if not RENDERER:
        sys.exit('run_c_tests.py: run it with "make test-c"')
    os.makedirs(OUT, exist_ok=True)
    builds = {n: subprocess.Popen([*CC, '-o', f'{OUT}/{n}.exe', *a], cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True) for n, a in TESTS.items()}
    failed = []
    for name, p in builds.items():
        text = p.communicate()[0]
        if p.returncode:
            print(text[-4000:])
            failed.append(f'{name} (does not compile)')
            continue
        r = subprocess.run(['wine', f'{OUT}/{name}.exe'], cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, timeout=300)
        lines = [line.rstrip() for line in r.stdout.splitlines()]
        good, bad = [x for x in lines if x.startswith('ok')], [x for x in lines if x.startswith('FAIL')]
        print(f'{name}: {len(good)} passed, {len(bad)} failed')
        print('\n'.join(bad), end='\n' if bad else '')
        if bad or r.returncode or not good:
            failed.append(f'{name} (exit code {r.returncode})')
    if failed:
        sys.exit('test-c: FAILED: ' + ', '.join(failed))


if __name__ == '__main__':
    main()
