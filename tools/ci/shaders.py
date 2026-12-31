"""The renderer's shaders: compiled during the build, in Wine, and put into the DLL as bytes.

shaders.py build <shaders.h>                         compile every shader for every anti-aliasing level (make)
shaders.py check <shaders.h> <dll> <renderer .c ...>  compile them again, create and draw with them, search the DLL (make shader-check)

The compiler is the d3dcompiler_47.dll of Wine. A shader that does not compile stops the build."""
import concurrent.futures
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
SRC = 'src/renderer/shaders'
CC = ['i686-w64-mingw32-gcc', '-std=gnu11', '-O1', '-Wall', '-static-libgcc']
LEVELS = (1, 2, 4, 8)                   # samples per pixel; 1 = no anti-aliasing (msaa.c uses no others)
# file: the entry points that are the same for every level, and those that read a multisampled picture
SHADERS = {
    'ffp': (['vs_main', 'ps_main', 'vs_quad', 'ps_quad', 'ps_minimap', 'vs_text', 'ps_text', 'ps_text_ct', 'ps_text_ac', 'ps_text_ct_ac'], ['ps_soft']),
    'shadow': (['vs_smap', 'ps_smap'], ['ps_apply', 'ps_ao']),
    'post': (['vs_post', 'ps_down', 'ps_blur'], ['ps_bright', 'ps_final']),
}
SPECIAL = {'ps_soft': ('ps_main', ['SOFT=1'])}      # name: the entry point it is made from, with these macros


def jobs():
    """(name, samples, source, entry point, macros) of every shader; samples 0 = for every level"""
    for file, (plain, levels) in SHADERS.items():
        for name, n in [(x, 0) for x in plain] + [(x, n) for x in levels for n in LEVELS]:
            entry, macros = SPECIAL.get(name, (name, []))
            yield name, n, f'{SRC}/{file}.hlsl', entry, [*macros, f'MSAA_N={n or 1}']


def compile_all(work):
    exe = os.path.join(work, 'compile.exe')
    subprocess.run([*CC, '-o', exe, f'{SRC}/compile.c'], cwd=ROOT, check=True)
    if not os.path.isdir(os.environ.get('WINEPREFIX', os.path.expanduser('~/.wine'))):
        subprocess.run(['wineboot', '-i'], check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=300)
    todo = [(j, os.path.join(work, f'{j[0]}_{j[1]}.dxbc')) for j in jobs()]
    todo.sort(key=lambda t: 'final' in t[0][0] or 'main' in t[0][3], reverse=True)         # the long ones first, spread out
    n = min(8, os.cpu_count() or 1)
    parts = [todo[i::n] for i in range(n)]

    def part(i):
        name = os.path.join(work, f'list{i}.txt')
        with open(name, 'w', encoding='ascii') as f:
            f.writelines('\t'.join([src, entry, entry[:2] + '_4_0', out, *macros]) + '\n' for (_, _, src, entry, macros), out in parts[i])
        r = subprocess.run(['wine', exe, name], cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, errors='replace', timeout=600)
        return r.returncode, r.stdout
    with concurrent.futures.ThreadPoolExecutor(len(parts)) as pool:
        done = list(pool.map(part, range(len(parts))))
    if any(code for code, _ in done):
        sys.exit('shaders: FAILED\n' + ''.join(text for _, text in done).strip())
    made = {}
    for (name, n, *_), out in todo:
        with open(out, 'rb') as f:
            code = f.read()
        if code[:4] != b'DXBC' or int.from_bytes(code[24:28], 'little') != len(code):
            sys.exit(f'shaders: FAILED: {name} (MSAA {n or "any"}) is not a compiled shader')
        made[name, n] = code
    return {k: made[k] for k in sorted(made)}


def header(made):
    out = ['/* made by tools/ci/shaders.py from src/renderer/shaders: do not edit */\n']
    for (name, n), code in made.items():
        rows = (','.join(map(str, code[i:i + 32])) for i in range(0, len(code), 32))
        out.append(f'static const unsigned char sh_{name}_{n}[] = {{\n' + ',\n'.join(rows) + '};\n')
    out.append('static const struct { const char *name; int samples; const unsigned char *code; unsigned size; } shader_code[] = {\n')
    out += [f'    {{ "{name}", {n}, sh_{name}_{n}, sizeof sh_{name}_{n} }},\n' for name, n in made]
    return ''.join([*out, '};\n'])


def build(path):
    with tempfile.TemporaryDirectory() as work:
        made = compile_all(work)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w', encoding='ascii') as f:
        f.write(header(made))
    print(f'shaders: {len(made)} compiled, {sum(map(len, made.values())) // 1024} KB')


def draw_test(renderer):
    """tests/c/test_graphics_draw.c with the whole renderer, on a real Direct3D 11 device (Wine's, in software)"""
    from winebox import Box
    exe = os.path.join(ROOT, 'build', 'tests', 'test_graphics_draw.exe')
    os.makedirs(os.path.dirname(exe), exist_ok=True)
    subprocess.run([*CC, '-Wno-unused-function', '-Ibuild/gen', '-Isrc', '-o', exe, 'tests/c/test_graphics_draw.c', *(f for f in renderer if not f.endswith('/dd_main.c')), '-ld3d11', '-ldxguid',
                    '-lgdi32', '-luser32', '-lwinmm', '-lws2_32', '-lole32'], cwd=ROOT, check=True)
    with Box(os.path.join(ROOT, 'build', 'scratch', 'shaders'), '800x600') as box:
        r = subprocess.run(['wine', exe], cwd=ROOT, env=box.env, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, timeout=600)
    lines = [x.rstrip() for x in r.stdout.splitlines()]
    good, bad = [x for x in lines if x.startswith('ok')], [x for x in lines if not x.startswith('ok')]
    print('\n'.join([f'test_graphics_draw: {len(good)} passed, {sum(x.startswith("FAIL") for x in bad)} failed', *bad]))
    if r.returncode or not good or any(x.startswith('FAIL') for x in bad):
        sys.exit(f'shader-check: FAILED: test_graphics_draw (exit code {r.returncode})')


def check(path, dll, renderer):
    with tempfile.TemporaryDirectory() as work:
        made = compile_all(work)
    with open(path, encoding='ascii') as f:
        if f.read() != header(made):
            sys.exit(f'shader-check: FAILED: {path} is not what the sources give: build again')
    for (name, n), code in made.items():
        print(f'ok    {name}{f", {n} samples" if n else ""}: {len(code)} bytes')
    with open(dll, 'rb') as f:
        program = f.read()
    missing = [f'{name} {n}' for (name, n), code in made.items() if code not in program]
    if missing:
        sys.exit('shader-check: FAILED: not in the DLL: ' + ', '.join(missing))
    if re.search(rb'D3DCompile|d3dcompiler', program, re.I):
        sys.exit('shader-check: FAILED: the DLL can still compile shaders while the game runs')
    print(f'ok    all {len(made)} are in the DLL, and it has no shader compiler')
    draw_test(renderer)


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == 'build':
        build(sys.argv[2])
    elif len(sys.argv) > 4 and sys.argv[1] == 'check':
        check(sys.argv[2], sys.argv[3], sys.argv[4:])
    else:
        sys.exit(__doc__)
