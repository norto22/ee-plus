import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
os.environ['EEP_DATS'] = os.path.join(ROOT, 'tests', 'fixtures', 'dats')
for p in ('src', 'src/rules', 'src/tools', 'tests/fixtures', 'tools/ci'):
    sys.path.insert(0, os.path.join(ROOT, p))
