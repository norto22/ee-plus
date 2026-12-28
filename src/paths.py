"""Where the game and the tools' data are. Nothing is guessed: a script that needs a folder names its variable.

EEP_GAME        an installed, unmodified Empire Earth (the folder with Empire Earth.exe)
EEP_NEO_GAME    NeoEE's copy of the game (tools/dev/neo.py only)
EEP_UNPACKED    its data.ssa, unpacked (the folder with db/ and textures/)
EEP_DATS        the DB Editor's structure files (EEEditorData/Vanilla)
EEP_SR_MODELS   the super-resolution models (EDSR_x2.pb, EDSR_x4.pb, FSRCNN_x2.pb, FSRCNN_x3.pb)"""
import os

ABOUT = {line.split()[0]: line.split(None, 1)[1] for line in __doc__.splitlines() if line.startswith('EEP_')}


def need(var):
    value = os.environ.get(var)
    if not value:
        raise SystemExit(f'set {var}: {ABOUT[var]}')
    return value
