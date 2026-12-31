"""The checks that read the whole tree: checks.py tree-check | paths-check | names-check | look-check | docs-check

The files that count are the ones git tracks or would add; docs/plans is left out. The copy on the build server has no
git: tools/ci/pierre.sh leaves the list in build/tree.txt (checks.py list writes it)."""
import fnmatch
import hashlib
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [HERE, os.path.join(ROOT, 'src')]
import product  # noqa: E402

ROOT_FILES = {'README.md', 'CHANGELOG.md', 'BUILDING.md', 'LICENSE', 'Makefile', '.gitignore', '.editorconfig'}
OLD_NAME = re.compile(r'Re-?Vision|RE-VISION|Re-vision|R E - V I S I O N|(?i:ee2k)|\brv_|\bRV_|_rv\b|RVReport|RV Report|EERV|\.rvt\b|RVT1|\.rv-|EmpireEarthReVision')
C_CODE = ('.c', '.h', '.inc')


def read(path, root=ROOT):
    with open(os.path.join(root, path), 'rb') as f:
        return f.read()


def text(path, root=ROOT):
    """the file as text, or None for a picture, a font or a program"""
    b = read(path, root)
    if b'\0' in b:
        return None
    try:
        return b.decode('utf-8')
    except UnicodeDecodeError:
        return b.decode('latin-1') if path.endswith(('.conf', '.bat', '.ps1', '.txt')) else None


def tree():
    if os.path.exists(os.path.join(ROOT, '.git')):
        out = subprocess.run(['git', 'ls-files', '-coz', '--exclude-standard'], cwd=ROOT, stdout=subprocess.PIPE, check=True).stdout
        names = sorted({p for p in out.decode('utf-8').split('\0') if p and not p.startswith('docs/plans/')})
    else:
        with open(os.path.join(ROOT, 'build', 'tree.txt'), encoding='utf-8') as f:
            names = f.read().splitlines()
    return [p for p in names if os.path.isfile(os.path.join(ROOT, p))]


def listed(name):
    """the lines of a list file in tools/ci"""
    with open(os.path.join(HERE, name), encoding='utf-8') as f:
        return [line.rstrip('\n') for line in f if line.strip() and not line.startswith('#')]


# ---------------------------------------------------------------- tree-check
def tree_check():
    bad = []
    files = tree()
    top = {p for p in files if '/' not in p}
    bad += [f'does not belong in the root: {p}' for p in sorted(top - ROOT_FILES)] + [f'missing from the root: {p}' for p in sorted(ROOT_FILES - top)]
    allowed = [set(line.split(' = ')) for line in listed('allowed-duplicates.txt')]
    same = {}
    for p in files:
        same.setdefault(hashlib.sha256(read(p)).hexdigest(), []).append(p)
    bad += ['the same file twice: ' + ' = '.join(ps) for ps in same.values() if len(ps) > 1 and set(ps) not in allowed]
    return bad


# ---------------------------------------------------------------- paths-check
NEEDS = [('src/build_mod.py', ['build/scratch/x']), ('src/hdtex.py', ['build/scratch/x']), ('src/tools/gen_hdicons.py', ['build/scratch/x', 'x']),
         ('src/tools/gen_techtree.py', ['x']), ('src/rules/rules_mod.py', ['README.md', 'build/scratch/x']), ('src/art.py', ['build/scratch/x']),
         ('tools/dev/eedis.py', ['401000']), ('tools/dev/neo.py', [])]


def paths_check():
    bad = []
    machine = re.compile(r'/(home|Users)/(?!name\b)[a-z]\w*/|/tmp/' + r'claude|[A-Z]:\\{1,2}Users\\{1,2}(?!name\b)[a-z]\w*', re.I)
    for p in tree():
        t = text(p)
        if t:
            bad += [f'{p}:{i}: a path of one machine: {line.strip()[:120]}' for i, line in enumerate(t.split('\n'), 1) if machine.search(line)]
    env = {k: v for k, v in os.environ.items() if k not in ('EEP_GAME', 'EEP_NEO_GAME', 'EEP_UNPACKED', 'EEP_DATS', 'EEP_SR_MODELS')}
    env['PYTHONPATH'] = os.path.join(ROOT, 'tests', 'fixtures', 'stubs')       # cv2, playwright: not in the image, not used before the check
    for script, args in NEEDS:
        r = subprocess.run([sys.executable, script, *args], cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        said = r.stderr.strip().splitlines()
        if r.returncode == 0 or len(said) != 1 or not re.match(r'set EEP_\w+: ', said[0]):
            bad.append(f'{script} without its variable should stop with one line naming it, said: {said[-1:] or "nothing"}')
    return bad


# ---------------------------------------------------------------- names-check
def c_literals(source):
    """the string literals of C code, with the names of product.h filled in and neighbours joined"""
    source = re.sub(r'/\*.*?\*/', ' ', source, flags=re.S)
    token = r'(?:EEP_W\(EEP_[A-Z_]+\)|EEP_[A-Z_]+|L?"(?:[^"\\\n]|\\.)*")'
    for m in re.finditer(token + r'(?:\s*' + token + ')*', source):
        out = ''
        for t in re.findall(token, m[0]):
            n = re.search(r'EEP_(?!W\()[A-Z_]+', t) if '"' not in t else None        # EEP_W(EEP_DIR) is L"EEPlus"
            out += product.NAMES.get(n[0], '') if n else t[t.index('"') + 1:-1].replace('\\\\', '\\')
        yield out


# made on the player's PC, so not in the package: the installer's copy of the game's own renderer, the launcher's hotkeys,
# the list of open router ports, why larger limits had no effect
MADE_THERE = ('EEPlus/eeplus_tnl_base.dll', 'EEPlus/hotkeys/active.txt', 'EEPlus/open_ports.txt*', 'EEPlus/limits_off.txt', 'EEPlus/hotkeys/dbbuttons.base.dat', 'EEPlus/hotkeys', 'EEPlus/hud/*')
# the game's own button list: the package must not hold it (docs/AUDIT.md, packaging)
GAME_OWNED = ('EEPlus/hotkeys/dbbuttons.original.dat',)


def made_textures():
    """the names, without prefix and tile numbers, of the textures the build scripts write"""
    screens = re.search(r'^SCREENS = \{(.*?)^\}', text('src/art.py'), re.S | re.M)
    larger = re.search(r'^CONTROL_ART = \{(.*?)^\}', text('src/art.py'), re.S | re.M)
    made = {k.replace(' ', '_') for k in re.findall(r"^    'textures\\\\([\w ]+)',", screens[1], re.M)}
    made |= set(re.findall(r"^    '[\w ]+': '(\w+)',", larger[1], re.M))
    made |= set(re.findall(r"\{TEX\}(\w+)\.sst'", text('src/build_mod.py')))
    if len(made) < 12:
        raise SystemExit(f'names-check: only {len(made)} texture names found in the build scripts: the patterns in checks.py no longer match')
    return made


def texture(name):
    """eepl_civbuilder_back_1_2.sst, eepl_civbuilder_back_*.sst -> civbuilder_back"""
    n = product.NAMES
    name = name.removeprefix(n['EEP_TEX_PREFIX']).removeprefix(n['EEP_TEX_WIDE_PREFIX']).removesuffix('.sst')
    return re.sub(r'(_\d+_\d+|_?\*)$', '', name)


def program_strings():
    """(file, string) for every string of the renderer and the launcher"""
    for d in ('src/renderer', 'src/launcher'):
        for f in sorted(os.listdir(os.path.join(ROOT, d))):
            if f.endswith(C_CODE):
                for s in c_literals(text(f'{d}/{f}')):
                    yield f'{d}/{f}', s


def asked_by_scripts():
    """(file, path in the package) for what Setup, the starters and the install scripts look for"""
    nsi = re.sub(r'\$\{(EEP_[A-Z_]+)\}', lambda m: product.NAMES[m[1]], text('src/setup/setup.nsi'))
    asked = [('src/setup/setup.nsi', p) for p in re.findall(r'\$PLUGINSDIR\\pkg\\([^"]+)"', nsi)]
    for f in sorted(os.listdir(os.path.join(ROOT, 'src', 'installer'))):
        t = product.stamp(text(f'src/installer/{f}'))
        if f.endswith('.bat'):
            asked += [(f, p) for p in re.findall(r'%~dp0([^"]+)"', t)]
        if f.endswith('.ps1'):
            asked += [(f, p) for p in re.findall(r"Join-Path \$(?:here|pkg|PSScriptRoot) '([^']+)'", t)]
            asked += [(f, 'files/' + p) for p in re.findall(r"""Join-Path \$GameDir ['"]((?:EEPlus\\|EEPlus Display|EE Plus|eeplus_)[^'"]+)['"]""", t)]
    return asked


def missing_files(patterns):
    """files somebody looks for that the package does not have"""
    dirs = {'/'.join(p.split('/')[:i]) for p in patterns for i in range(1, p.count('/') + 1)}

    def known(p):
        p = re.sub(r'%\d*\w*|\$\w+|\$\(.*?\)', '*', p.replace('\\', '/').strip('/'))
        glob = re.compile(re.escape(p).replace(r'\*', '[^/]*') + '$')
        return p in dirs or any(fnmatch.fnmatchcase(p, q) or glob.match(q) for q in patterns) or any(glob.match(d) for d in dirs)
    asked = asked_by_scripts()
    for where, s in program_strings():
        m = re.search(r'(?:^|\\)(EEPlus\\.+)$', s)
        if m:
            asked.append((where, 'files/' + m[1]))
    bad = [] if asked else ['nothing was cross-checked: the patterns in checks.py no longer match']
    for where, p in asked:
        shown = re.sub(r'%\d*\w+', '*', p.replace('\\', '/').removeprefix('files/'))
        if shown.endswith('.log') or any(fnmatch.fnmatchcase(shown, x) for x in MADE_THERE + GAME_OWNED):
            continue
        second = (where, 'files\\' + p) in asked                  # the script's second choice, after the package's files folder
        if not (known(p) or known(p.replace('files/', '', 1)) or second):
            bad.append(f'{where} looks for "{p}": not in the package (tools/ci/package-manifest.txt)')
    return bad


def missing_textures(patterns):
    """textures of ours that a program or the package list names and the build scripts do not make"""
    made, ours = made_textures(), (product.NAMES['EEP_TEX_PREFIX'], product.NAMES['EEP_TEX_WIDE_PREFIX'])
    asked = [(f'{where} asks for', s) for where, s in program_strings() if s.startswith(ours) and len(s) > 7]
    asked += [('package-manifest.txt lists', p.split('/')[-1]) for p in patterns if p.split('/')[-1].startswith(ours)]
    if not any(texture(s) for _, s in asked):
        return ['no texture was cross-checked: the patterns in checks.py no longer match']
    return [f'{who} the texture "{s}", which the build scripts do not make' for who, s in asked if texture(s) and texture(s) not in made]


def cross_check():
    """every file and texture that Setup, the scripts and the programs look for is one the package has"""
    from package import manifest
    patterns = [p for _, p in manifest()]
    return missing_files(patterns) + missing_textures(patterns)


def names_check():
    allowed = []
    for line in listed('old-name-allowed.txt'):
        path, _, pattern = line.partition(' :: ')
        allowed.append([path, re.compile(pattern) if pattern else None, 0])
    bad = []
    for p in tree():
        if OLD_NAME.search(p) and not any(fnmatch.fnmatchcase(p, a[0]) for a in allowed):
            bad.append(f'{p}: the old name is in the file name')
        b = read(p)
        t = text(p)
        lines = t.split('\n') if t is not None else [x.decode('latin-1') for x in re.findall(rb'(?:[ -~]\0?){6,}', b)]
        for i, line in enumerate(lines, 1):
            plain = line.replace('\0', '')
            if not OLD_NAME.search(plain):
                continue
            hit = next((a for a in allowed if fnmatch.fnmatchcase(p, a[0]) and (a[1] is None or a[1].search(plain))), None)
            if hit:
                hit[2] += 1
            else:
                bad.append(f'{p}:{i}: {plain.strip()[:150]}')
    bad += [f'old-name-allowed.txt: nothing matches "{a[0]}{" :: " + a[1].pattern if a[1] else ""}" any more: remove the line' for a in allowed if not a[2]]
    return bad + cross_check()


# ---------------------------------------------------------------- look-check
# the colours of the navy and cyan theme EE+ had up to 3.11.0; the look of the original game has none of them
OLD_COLOURS = set("""5dc8d2 4a9aa6 3f8f99 9fe6ec 9fc4ff 58d4c4 7fb6d6 1c4a6e 183a5c 1d3350 21405f 22384f 2a4560 13263f 1a2b42 14243a 0e1c30 0e1a30
0c1729 0c1628 0b1424 0b1526 0a1424 0a1322 0a1222 08111f 070d18 3a4a5c 4a5a6c 52627a 6a7a8e 7d8ea6 8a9ab0 8fa3b8 9aaac0 9fb0c8 a9b8cc b8c7dc
d5deea dfe8ff e2e8f2 e6f4ff""".split())
DRAWN = ('src/*.py', 'src/*.h', 'src/renderer/*', 'src/renderer/shaders/*', 'src/launcher/*', 'src/setup/*.nsi', 'src/tools/*', 'docs/index.html')
COLOUR = re.compile(r'(?:0x|#)(?:[0-9a-f]{2})?([0-9a-f]{6})(?![0-9a-f])|\bRGB\((\d+), ?(\d+), ?(\d+)\)', re.I)


def look_check():
    """no colour of the old theme in anything that draws: the file, the line and the value"""
    bad, seen = [], 0
    for p in tree():
        t = text(p) if any(fnmatch.fnmatchcase(p, d) for d in DRAWN) else None
        for i, line in enumerate((t or '').split('\n'), 1):
            for m in COLOUR.finditer(line):
                seen += 1
                value = (m[1] or '%02x%02x%02x' % tuple(int(m[k]) & 255 for k in (2, 3, 4))).lower()
                if value in OLD_COLOURS:
                    bad.append(f'{p}:{i}: {m[0]} is a colour of the old navy theme')
    return bad if seen > 100 else bad + ['look-check: hardly any colour was found: the patterns in checks.py no longer match']


# ---------------------------------------------------------------- docs-check
GONE = 'src/theme/'                       # what 3.12.0 took out; the audit is about 3.10.0


def audit_problems(files):
    """docs/AUDIT.md: what it refers to exists, and every finding and improvement is complete"""
    bad = []
    audit = text('docs/AUDIT.md')
    known = set(re.findall(r'^### (F\d+) ', audit, re.M))
    bad += [f'docs/AUDIT.md refers to {r}, which is not a finding' for r in sorted(set(re.findall(r'(?<![\w`./-])[A-HL-N]\d{1,2}(?![\w`.-]*`)\b', audit)) - known)]
    cited = re.findall(r'`([\w./ -]+\.\w+):(\d+)(?:-(\d+))?`', audit)
    bad += [f'docs/AUDIT.md cites {p}:{a}: no such file' for p, a, _ in cited if p not in files and not p.startswith(GONE)]        # the lines are those of 3.10.0
    findings = re.findall(r'^#+ (F\d+)\b.*', audit, re.M)
    if not findings or not cited:
        bad.append('docs/AUDIT.md: no findings (### F1 ...) or no file:line')
    for f, body in re.findall(r'^#+ (F\d+)\b(.*?)(?=^#+ |\Z)', audit, re.M | re.S):
        if not re.search(r'\b(High|Medium|Low)\b', body):
            bad.append(f'docs/AUDIT.md: {f} has no severity')
    tasks = re.findall(r'^\| *(\d+) *\|(.*)\|$', audit, re.M)
    if not tasks:
        bad.append('docs/AUDIT.md: no ranked list of improvements')
    bad += [f'docs/AUDIT.md: improvement {n} has no size' for n, row in tasks if not re.search(r'\| *(S|M|L) *(\||$)', row)]
    return bad


def docs_check():
    bad = []
    files = set(tree())
    exists = files | {'/'.join(f.split('/')[:i]) for f in files for i in range(1, f.count('/') + 1)}
    building = text('BUILDING.md')
    for p in re.findall(r'`((?:src|tools|docs|tests)/[^`\s*<>]*)`', building) + re.findall(r'(?<![\w/])((?:src|tools|tests)/[\w./-]+\.(?:py|sh|nsi|txt|h|c))', building):
        if p.rstrip('/') not in exists:
            bad.append(f'BUILDING.md names {p}, which does not exist')
    for page in ('README.md', 'docs/index.html', 'BUILDING.md'):
        for link in re.findall(r'<img[^>]*?src="([^"]+)"|!\[[^\]]*\]\(([^)]+)\)|og:image" content="([^"]+)"|\]\((?!http|#)([^)#]+)\)', text(page)):
            link = next(x for x in link if x)
            if link.startswith(('http', '../../')):
                continue
            path = os.path.normpath(os.path.join(os.path.dirname(page), link))
            if path not in exists:
                bad.append(f'{page} links {link}, which does not exist')
    version = product.NAMES['EEP_VERSION']
    title = re.search(r'<h1[^>]*>(.*?)</h1>|^# (.*)', text('README.md'), re.M)
    if version not in (title[1] or title[2]):
        bad.append(f'README.md: the title does not say {version} (src/version.h)')
    return bad + audit_problems(files)


def main():
    name = sys.argv[1]
    if name == 'list':
        with open(os.path.join(ROOT, 'build', 'tree.txt'), 'w', encoding='utf-8') as f:
            f.writelines(p + '\n' for p in tree())
        return
    bad = {'tree-check': tree_check, 'paths-check': paths_check, 'names-check': names_check, 'look-check': look_check, 'docs-check': docs_check}[name]()
    if bad:
        print('\n'.join(bad))
        sys.exit(f'{name}: FAILED ({len(bad)})')
    print(f'{name}: ok')


if __name__ == '__main__':
    main()
