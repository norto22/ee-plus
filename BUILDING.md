# Building EE+

The Windows programs are cross-compiled on Linux and tested in Wine. Everything needed is in one Docker image, `tools/ci/Dockerfile`.

```sh
make check                      # build everything and run every check that needs no game
tools/ci/pierre.sh <target>     # the same for one target, for example: tools/ci/pierre.sh lint
```

Both run in that image on a build server: any machine with Docker that you reach over SSH. Name it in `EEP_CI_HOST` or in a file `host.txt` in `tools/ci/` (`user@host`; git ignores it). With the tools installed on your own PC, `make` works directly, and `EEP_IN_IMAGE=1 make check` runs the checks there (`EEP_BASELINE` names a folder with commit `e6aa9bf`, the 3.10.0 files).

| Command | What it makes or checks |
|---|---|
| `make` | `build/EEPlusDisplay.dll` (the renderer) and `build/EE Plus Launcher.exe` |
| `make package DATA=<folder>` | the package in `build/pkg/EE-Plus`: the programs, the scripts and the interface data from `DATA` |
| `make setup` | `build/EE Plus Setup.exe` from that package |
| `make test` | the tests: Python, and C programs run in Wine |
| `make lint` | ruff, shellcheck, cppcheck, PowerShell's parser and new compiler warnings |
| `make prove-checks` | breaks a copy of the code on purpose, nine times, and sees that the check for it fails and says where |
| `make names-check` | the old project's name is gone, and every file the installer looks for is in the package |
| `make tree-check` | no stray or double files; what differs from 3.10.0 is listed in `tools/ci/expected-edits.txt` |
| `make verify-identical` | with the old names put back, the programs have the same code and data, byte for byte, as 3.10.0 |
| `make package-test` | the package holds exactly the files in `tools/ci/package-manifest.txt` |
| `make setup-check` | Setup and the install scripts refuse a folder with Empire Earth Re-Vision, and change nothing |
| `make paths-check`, `make docs-check` | no path of one machine in a script; the files these pages name exist |
| `make game-smoke` | starts the game in Wine from the launcher, with 3.10.0's programs and with these, and compares: once drawn in software and once by the server's NVIDIA card, if it has one. Needs an installed `Empire Earth` folder in `/mnt/user/appdata/eeplus-build/game/` on the build server (or in `EEP_GAME`); it is only read |

`make verify-identical` and `make tree-check` prove that the move from 3.10.0 changed nothing but names. The first change to how the programs behave ends that: remove both then.

## What is where

| Path | What it is |
|---|---|
| `src/version.h` | The version. The one place. |
| `src/product.h` | Every name EE+ shows, writes or looks for. The one place. C code includes it; the scripts, the settings file and `README.txt` hold `@EEP_NAME@` marks that `src/product.py` fills in. |
| `src/renderer/` | **EEPlusDisplay.dll**: a renderer plugin for the game that implements DirectDraw 7 / Direct3D 7 on Direct3D 11, plus the in-game parts (F12 panel, match information, match report, game modes, computer players, multiplayer helpers). C. |
| `src/launcher/` | **EE Plus Launcher.exe**: settings before the game, repair, update check, hotkeys. C, plain GDI. |
| `src/setup/` | **EE Plus Setup.exe**: the NSIS script; it runs the PowerShell installer. |
| `src/installer/` | The PowerShell install, uninstall and HUD-size scripts and their `.bat` starters. |
| `src/build_mod.py` | Builds the interface tables and textures from your own copy of the game, with `src/theme/` (the interface art) and `src/hdtex.py` (the Ultra HD textures). |
| `src/rules/`, `src/tools/` | The Engineer rules, the game modes' map scripts, the tech tree, the sharp button pictures. |
| `src/package.py` | Puts the package together. |
| `src/paths.py` | The variables that say where the game and the tools' data are. |
| `tests/` | The tests. `tests/fixtures/` is made-up data; nothing in it comes from the game. |
| `tools/ci/` | The checks and the build image. |
| `tools/dev/` | Development helpers: a small disassembler, a NeoEE probe, a fake UPnP router. |
| `docs/upstream/` | Release notes of Empire Earth Re-Vision, whose source is not here. |

## The interface data

It is made from the game's own files, which are not in this repository, so `make check` does not cover it. It needs Python 3.11 or newer with Pillow, NumPy, OpenCV (with `dnn_superres`), Playwright (Chromium), fontTools and pefile.

1. Unpack `Data\data.ssa` of Empire Earth Gold Edition, for example with the EE-modders' *Empire Earth Studio II*.
2. Say where things are:

```sh
export EEP_GAME="/path/to/Empire Earth"          # the folder with Empire Earth.exe
export EEP_UNPACKED=/path/to/unpacked            # the folder with db/ and textures/
export EEP_DATS=/path/to/EEEditorData/Vanilla    # from the EE-modders' DB Editor
export EEP_SR_MODELS=/path/to/models             # EDSR_x2.pb, EDSR_x4.pb, FSRCNN_x2.pb, FSRCNN_x3.pb
```

3. Make the parts into one folder:

```sh
D=out/data
for s in 1920x1080 2560x1440 3440x1440 3840x2160; do for h in 100 115 130; do
  python3 src/build_mod.py $D/screen/$s/$h --theme epoch --screen $s --hud $(echo "$h/100" | bc -l)
done; done
EEP_CIV_LIGHT=1 python3 src/build_mod.py $D/civ-light --theme epoch
python3 src/hdtex.py $D/hd
python3 src/rules/rules_mod.py $EEP_UNPACKED/db/dbtechtree.dat $D/rules/dbtechtree.dat
python3 src/tools/make_modes.py $D/modes "$EEP_GAME/Data/Random Map Scripts/Common"
python3 src/tools/gen_hdicons.py $D/buttons $D/hd
```

4. `make package setup DATA=out/data`, or without the tools: `tools/ci/pierre.sh package setup DATA=out/data`. The result is `build/EE Plus Setup.exe`.

## Changing the version or a name

The version: `src/version.h` and the README's title (`make docs-check` compares them). A name: its value in `src/product.h`, and the files that carry it in their own name.

## Releases

Every pull request into `main` is a release:

1. Set the new version in `src/version.h` and in the README's title.
2. Open the pull request with the version as its title, `v` and three numbers and nothing else: `v1.0.0`. Its description is the release's description, so write it for players.
3. Merge it. GitHub then makes the tag and the release from the title and the description.

`tools/ci/release.sh` checks the title and the description while the pull request is open, and again before it releases. GitHub adds the source to a release; `EE Plus Setup.exe` has to be added by hand, because building it needs the game's own files.

## Testing with the game

The renderer writes everything it does to `eeplus_renderer.log` next to the game. `tools/dev/fake_igd.py` is a small UPnP router for testing the automatic port opening without a real one.
