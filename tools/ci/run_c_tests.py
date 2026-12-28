"""make test-c: compile tests/c/*.c for Windows and run them in Wine."""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, 'build', 'tests')
CC = ['i686-w64-mingw32-gcc', '-std=gnu11', '-O1', '-Wall', '-Wno-unused-function', '-Wno-unused-parameter', '-Isrc', '-static-libgcc']
RENDERER = sys.argv[1:]                 # the Makefile's list, without net.c: the test includes that one
TESTS = {
    'test_launcher': ['tests/c/test_launcher.c', '-municode', '-lgdi32', '-luser32', '-lole32', '-loleaut32', '-luuid', '-lshell32', '-lwinhttp'],
    'test_net': ['tests/c/test_net.c', *RENDERER, '-ld3d11', '-ldxguid', '-lgdi32', '-luser32', '-lwinmm', '-lws2_32'],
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
