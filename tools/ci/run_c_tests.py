"""make test-c: compile tests/c/*.c for Windows and run them in Wine. make c-tests ONLY="match_info graphics_d3d" runs some of them, without
the shader check in front."""
import concurrent.futures
import glob
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, 'build', 'tests')
CC = ['i686-w64-mingw32-gcc', '-std=gnu11', '-O1', '-Wall', '-Wno-unused-function', '-Wno-unused-parameter', '-Isrc', '-static-libgcc']
RENDERER = sys.argv[1:]                 # the Makefile's list
ONLY = os.environ.get('ONLY', '').split()
NO_SHADERS, WITH_SHADERS = '-Itests/c/no_shaders', '-Ibuild/gen'
LIBS = ['-ld3d11', '-ldxguid', '-lgdi32', '-luser32', '-lwinmm', '-lws2_32', '-lole32']
LAUNCHER = ['src/third_party/blast.c', '-municode', '-lgdi32', '-luser32', '-lole32', '-loleaut32', '-luuid', '-lshell32', '-lwinhttp', '-lbcrypt', '-ladvapi32']
# the renderer's files a test includes as they are, to reach their static functions; it is linked with all the others
INCLUDES = {
    'build': ['build.c'],
    'net': ['net.c', 'limits.c'],
    'match_limits': ['limits.c'],
    'match_modes': ['gamemodes.c'],
    'match_music': ['music.c'],
    'match_army': ['army.c', 'army_game.c', 'army_orders.c', 'army_run.c', 'army_give.c', 'army_enemy.c', 'army_hold.c', 'army_hooks.c', 'army_keys.c', 'army_panel.c'],
    'match_engineer': ['engineer.c'],
    'match_resource': ['resource.c', 'resource_source.c', 'resource_tip.c'],
    'match_info': ['matchinfo.c'],
    'match_aoc_net': ['net.c', 'limits.c'],
    'match_aoc_modes': ['gamemodes.c'],
    'match_aoc_engineer': ['engineer.c'],
    'match_aoc_computer': ['computer.c'],
    'match_aoc_war': ['computer_war.c'],
    'match_aoc_limits': ['limits.c'], 'match_aoc_army': ['army_game.c', 'army_hooks.c'],
    'match_aoc_info': ['matchinfo.c'],
    'match_aoc_resource': ['resource.c', 'resource_source.c'],
    'match_aoc_report': ['graphs.c'],
    'match_aoc_hud': ['hud.c', 'rings.c', 'minimap.c'],
    'match_aoc_techtree': ['techtree.c'],
    'match_computer': ['computer.c'],
    'match_computer_war': ['computer_war.c'],
    'match_vanilla': ['vanilla.c'],
    'editor': ['editor.c', 'editor_draw.c', 'editor_form.c', 'editor_place.c'],
    'match_start': ['eeplus_renderer.c'],
    'match_panel': ['panel.c', 'lang.c'],
    'match_report': ['graphs.c'],
    'graphics_dd': ['dd_main.c'],
    'graphics_d3d': ['dd_main.c', 'd3d_device.c', 'hud.c', 'rings.c'],
    'graphics_text': ['text.c'],
    'graphics_post': ['post.c'],
    'page': ['page.c', 'page_forms.c', 'page_hide.c', 'page_engine.c', 'page_words.c', 'page_text.c', 'page_ground.c',
             'page_parts.c', 'page_field.c', 'page_list.c', 'page_pointer.c', 'page_keys.c', 'page_arrows.c', 'page_window.c'],
    'page_menu': ['page_menu.c'],
    'page_saves': ['page_saves.c', 'page_save_work.c'],
    'page_settings': ['page_settings.c', 'page_settings_rows.c'],
    'page_game': ['page_game.c', 'page_brief.c', 'page_loading.c'],
    'page_setup': ['page_setup.c', 'page_setup_map.c'],
    'page_civ': ['page_civ.c', 'page_civ_files.c', 'page_civ_look.c', 'civ_bonus.c'],
    'page_wiki': ['page_wiki.c'],
    'page_campaigns': ['page_campaigns.c'],
    'wiki': ['wiki_data.c', 'wiki_search.c', 'wiki_words.c'],
    'campaign_file': ['campaign_file.c'],
}


def shaders(test):
    return NO_SHADERS if test.startswith('match_') else WITH_SHADERS


def obj(file, include):
    return f'{OUT}/{os.path.basename(file)[:-2]}{"" if include == WITH_SHADERS else "_ns"}.o'


TESTS = {
    'test_launcher': ['tests/c/test_launcher.c', *LAUNCHER],
    'test_archive': ['tests/c/test_archive.c', *LAUNCHER],
    'test_bigmemory': ['tests/c/test_bigmemory.c'],
    **{f'test_{name}': [shaders(name), f'tests/c/test_{name}.c', *(obj(f, shaders(name)) for f in RENDERER if os.path.basename(f) not in parts), *LIBS]
       for name, parts in INCLUDES.items()},
}
if ONLY:
    TESTS = {f'test_{n}': TESTS[f'test_{n}'] for n in ONLY}


def compile_one(args):
    """what the compiler said when it failed, else nothing"""
    p = subprocess.run([*CC, *args], cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    return p.stdout or 'the compiler failed' if p.returncode else None


def renew(x):
    """an object made new; what was there stays when the file does not compile"""
    made = obj(*x)
    said = compile_one([x[1], '-c', '-o', made + '.new', x[0]])
    if not said:
        os.replace(made + '.new', made)
    return said


def old(made, sources):
    """made before one of these changed, or not there (a kept build folder: what did not change is not compiled again)"""
    return not os.path.exists(made) or os.path.getmtime(made) <= max(map(os.path.getmtime, sources))


def build(pool):
    """the renderer's files once for all tests, then the tests; {test: what the compiler said}"""
    wanted = {a for parts in TESTS.values() for a in parts}
    headers = [h for d in ('src', 'src/renderer', 'build/gen', 'tests/c', 'tests/c/no_shaders') for h in glob.glob(f'{ROOT}/{d}/*.h')]
    files = [(f, s) for f in RENDERER for s in (NO_SHADERS, WITH_SHADERS) if obj(f, s) in wanted and old(obj(f, s), [f'{ROOT}/{f}', *headers])]
    said = [(obj(*x), e) for x, e in zip(files, pool.map(renew, files)) if e]
    # single tests while somebody else is writing a file: its last version that compiled will do. All tests: never
    gone = [e for made, e in said if not ONLY or not os.path.exists(made)]
    if gone:
        sys.exit('\n'.join(gone)[-4000:])
    for made, _ in said:
        print(f'NOTE: {os.path.basename(made)} is of an earlier version, the file does not compile now', flush=True)
    return dict(zip(TESTS, pool.map(lambda n: compile_one(['-o', exe(n), *TESTS[n]]), TESTS)))


def exe(name):
    return f'{OUT}/{name}/{name}.exe'                      # a folder each: the renderer writes its log beside the program


def run(name):
    """what to print, and what is wrong with it"""
    try:
        r = subprocess.run(['wine', exe(name)], cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, timeout=120)
    except subprocess.TimeoutExpired as e:
        return f'{name}: no end after 120 s\n' + (e.stdout or b'').decode(errors='replace')[-1500:], 'does not end'
    lines = [line.rstrip() for line in r.stdout.splitlines()]
    good, bad = [x for x in lines if x.startswith('ok')], [x for x in lines if x.startswith('FAIL')]
    text = '\n'.join([f'{name}: {len(good)} passed, {len(bad)} failed', *bad])
    return text, f'exit code {r.returncode}' if bad or r.returncode or not good else None


def main():
    if not RENDERER:
        sys.exit('run_c_tests.py: run it with "make test-c"')
    for n in TESTS:
        os.makedirs(f'{OUT}/{n}', exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        errors = build(pool)
    # else Wine's services keep the first test's output open
    subprocess.run(['wineboot', '-i'], check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=300)
    failed = []
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        for name, (text, bad) in zip(errors, pool.map(lambda n: errors[n] and (errors[n][-4000:], 'does not compile') or run(n), errors)):
            print(text, flush=True)
            if bad:
                failed.append(f'{name} ({bad})')
    if failed:
        sys.exit('test-c: FAILED: ' + ', '.join(failed))


if __name__ == '__main__':
    main()
