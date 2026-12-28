"""make package-test: an empty folder and made-up game data in, exactly the files of package-manifest.txt out."""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [os.path.join(ROOT, 'src'), os.path.join(ROOT, 'tests', 'fixtures')]


def main():
    import make
    import package
    from product import NAMES
    work = os.path.join(ROOT, 'build', 'package-test')
    shutil.rmtree(work, ignore_errors=True)
    data, out = os.path.join(work, 'data'), os.path.join(work, NAMES['EEP_TOOLS_DIR'])
    make.package_data(data)
    package.assemble(os.path.join(ROOT, 'build'), data, out)
    files, bad = package.problems(out)
    if bad:
        print('\n'.join(bad))
        sys.exit('package-test: FAILED')
    # every line of the list is needed: without it the package must be refused
    pats = [p for _, p in package.manifest()]
    idle = [p for p in pats if not package.problems(out, [q for q in pats if q != p])[1]]
    if idle:
        sys.exit('package-test: FAILED: nobody would notice when these lines are missing: ' + ', '.join(idle))
    print(f'package-test: {len(files)} files, all in package-manifest.txt')


if __name__ == '__main__':
    main()
