"""make lint: ruff (Python), shellcheck (shell), cppcheck (C) and PowerShell's own parser.

The 3.10.0 C code has cppcheck findings of its own: they are in cppcheck-baseline.txt, and only
findings that are not in it fail. `make lint-baseline` writes it again, into build/.
The compiler gives no warning for 3.10.0, so any warning fails."""
import collections
import concurrent.futures
import glob
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
CPP_BASE = os.path.join(HERE, 'cppcheck-baseline.txt')

PARSE = r'''
$bad = 0; $n = 0
foreach ($f in Get-ChildItem build/lint/*.ps1) {
    $e = $null; $t = $null; $n++
    $ast = [System.Management.Automation.Language.Parser]::ParseFile($f.FullName, [ref]$t, [ref]$e)
    foreach ($x in $e) { Write-Output "$($f.Name):$($x.Extent.StartLineNumber): $($x.Message)"; $bad = 1 }
    # players have Windows PowerShell 5.1: no syntax that only PowerShell 7 knows
    $new = @($t | Where-Object { $_.Kind -in 'AndAnd', 'OrOr', 'QuestionQuestion', 'QuestionQuestionEquals', 'QuestionDot', 'QuestionLBracket' })
    $new += @($ast.FindAll({ $args[0].GetType().Name -eq 'TernaryExpressionAst' }, $true))
    foreach ($x in $new) { Write-Output "$($f.Name):$($x.Extent.StartLineNumber): '$($x.Extent.Text)' needs PowerShell 7"; $bad = 1 }
}
if ($n -lt 5) { Write-Output "only $n scripts found"; $bad = 1 }
exit $bad'''


def run(*cmd):
    # a make in here is its own, not a part of the `make -j2` that may have started this
    env = {k: v for k, v in os.environ.items() if k not in ('MAKEFLAGS', 'MFLAGS', 'MAKELEVEL')}
    p = subprocess.run(cmd, cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    return p.returncode, p.stdout.strip()


def ruff():
    return run('ruff', 'check', '--no-cache', '--config', 'tools/ci/ruff.toml', 'src', 'tools', 'tests')


def shellcheck():
    return run('shellcheck', *sorted(glob.glob('tools/**/*.sh', recursive=True, root_dir=ROOT)))


GAME_KEYS = (r'Software\SSSI\Empire Earth', r'Software\SSSI\Art of Conquest', r'Software\Neo\Empire Earth', r'Software\Neo\Art of Conquest',
             r'Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers')


def script_names():
    """registry paths and folder names of EE+ in the install scripts come from product.h, never typed out"""
    bad = []
    typed = re.compile(r'EEPlus(?!\b)|EEPlus[\\-]|EE-Plus|EE Plus|eeplus_')
    for f in sorted(glob.glob('src/installer/*.ps1', root_dir=ROOT)):
        with open(os.path.join(ROOT, f), encoding='utf-8') as h:
            for i, line in enumerate(h.read().splitlines(), 1):
                for key in re.findall(r'(?:HK(?:CU|LM):|Registry::HKEY_\w+)\\([^\'"]*)', line):
                    if not re.match(r'@EEP_REG_KEY@(\\|$)', key) and key not in GAME_KEYS:
                        bad.append(f'{f}:{i}: registry path "{key}" is neither @EEP_REG_KEY@ (src/product.h) nor the game\'s')
                if typed.search(line):
                    bad.append(f'{f}:{i}: a name of src/product.h typed out: {line.strip()[:120]}')
    return (1 if bad else 0), '\n'.join(bad)


def powershell():
    sys.path.insert(0, os.path.join(ROOT, 'src'))
    from product import stamp_file
    for f in glob.glob(os.path.join(ROOT, 'src/installer/*.ps1')):
        stamp_file(f, os.path.join(ROOT, 'build/lint', os.path.basename(f)))
    return run('pwsh', '-NoProfile', '-NonInteractive', '-Command', PARSE)


def cpp_findings():
    """each finding as 'file: id: message | the source line' (no line numbers: code above it may move)"""
    out = collections.Counter()
    where = {}
    jobs = [sorted(glob.glob('src/renderer/*.c', root_dir=ROOT)), ['src/launcher/launcher.c']]
    for files in jobs:
        code, text = run('cppcheck', '-j', str(min(8, os.cpu_count() or 1)), '--quiet', '--std=c11', '--platform=win32W',
                      '--enable=warning,style,portability', '--inline-suppr', '--suppress=missingInclude', '--suppress=missingIncludeSystem',
                      '--suppress=normalCheckLevelMaxBranches', '--suppress=checkersReport', '-Isrc',
                      '--template={file}|{line}|{id}|{message}', *files)
        if code or not files:
            raise SystemExit(f'cppcheck failed (exit code {code}):\n{text[-2000:]}')
        for line in text.splitlines():
            m = re.match(r'([^|]+)\|(\d+)\|(\w+)\|(.*)', line)
            if not m:
                raise SystemExit(f'cppcheck said something that is not a finding: {line}')
            if not m[1].startswith('src/'):
                continue
            with open(os.path.join(ROOT, m[1]), encoding='utf-8') as f:
                source = f.read().splitlines()[int(m[2]) - 1].strip()
            key = f'{m[1]}: {m[3]}: {m[4]} | {source}'
            out[key] += 1
            where[key] = f'{m[1]}:{m[2]}: {m[3]}: {m[4]}'
    return out, where


def cppcheck():
    found, where = cpp_findings()
    with open(CPP_BASE, encoding='utf-8') as f:
        known = collections.Counter(line.rstrip('\n') for line in f if not line.startswith('#'))
    if known and not found & known:
        return 1, 'none of the findings in cppcheck-baseline.txt is found any more: does cppcheck still read the code?'
    new = found - known
    return (1 if new else 0), '\n'.join(where[k] for k in sorted(new))


def compiler():
    code, text = run('make', 'BUILD=build/scratch/lint', '-B', 'all')
    warnings = [line for line in text.splitlines() if 'warning:' in line]
    return (1 if code or warnings else 0), '\n'.join(warnings) or text[-3000:]


def main():
    if sys.argv[1:] == ['--baseline']:
        found, _ = cpp_findings()
        new = os.path.join(ROOT, 'build', 'cppcheck-baseline.txt')
        with open(new, 'w', encoding='utf-8') as f:
            f.write('# what cppcheck says about the 3.10.0 code; new code must not add to it (tools/ci/lint.py)\n')
            f.writelines(k + '\n' for k in sorted(found.elements()))
        print(f'{sum(found.values())} findings written to {new}: review it, then put it in tools/ci/')
        return
    checks = (ruff, shellcheck, powershell, script_names, cppcheck, compiler)
    failed = []
    with concurrent.futures.ThreadPoolExecutor() as pool:
        for check, (code, text) in zip(checks, pool.map(lambda c: c(), checks)):
            print(f'{check.__name__}: {"ok" if not code else "FAILED"}')
            if code:
                print(text)
                failed.append(check.__name__)
    if failed:
        sys.exit('lint: FAILED: ' + ', '.join(failed))


if __name__ == '__main__':
    main()
