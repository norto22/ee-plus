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
| `make data` | `out/data`: the interface data from your own game (below) |
| `make package DATA=<folder>` | the package in `build/pkg/EE-Plus`: the programs, the scripts and the interface data from `DATA` |
| `make setup` | `build/EE Plus Setup.exe` from that package |
| `make test` | the tests: Python, and C programs run in Wine |
| `make shader-check` | every shader in `src/renderer/shaders/` compiles for each anti-aliasing level, is in the DLL, and draws what it should; part of `make test`. A shader that does not compile stops `make` |
| `make lint` | ruff, shellcheck, cppcheck, PowerShell's parser and new compiler warnings |
| `make prove-checks` | breaks a copy of the code on purpose, once for each case in `tools/ci/prove_checks.py`, and sees that the check for it fails and says where |
| `make names-check` | the old project's name is gone, and every file the installer looks for is in the package |
| `make look-check` | nothing that draws has a colour of the navy theme EE+ had up to 3.11.0 |
| `make tree-check` | no stray or double files |
| `make package-test` | the package holds exactly the files in `tools/ci/package-manifest.txt` |
| `make setup-check` | Setup and the install scripts refuse a folder with Empire Earth Re-Vision, and change nothing. Setup installs, updates and removes made-up Steam and GOG copies in Wine, and a step that fails can be tried again |
| `make install-test` | the install scripts on made-up game folders: install, break off at different moments, repeat, uninstall; every file must be as before. PowerShell 7 with stand-ins for what only Windows has. `ONLY=<test>` runs one of them |
| `make paths-check`, `make docs-check` | no path of one machine in a script; the files these pages name exist |
| `make game-smoke` | starts the game in Wine from the launcher, with 3.10.0's programs and with these, and compares: once drawn in software and once by the server's NVIDIA card, if it has one. It also reads in the log that EE+ can tell single player from a network game, with the game modes on and off. Needs an installed `Empire Earth` folder in `/mnt/user/appdata/eeplus-build/game/` on the build server (or in `EEP_GAME`); it is only read |
| `make match-smoke`, `make trial-onegame` | a real match, and one game from both, with pictures (below) |
| `make bench` | times the walk over the unit list, the picture under the cursor, the minimap and a thousand draw calls, in 3.10.0 and now, and fails if one of the first three is not faster, or draw calls are clearly slower |

Two checks play the real game on the build server, on one of its graphics cards, and take pictures to look at (`build/match/`). `tools/ci/pierre.sh match-smoke` starts Steam's Empire Earth from the launcher, goes to Single Player, Random Map, Start, and waits until the match's time runs; it takes about five minutes. `EEP_MATCH_SIZE` (3440x1440), `EEP_MATCH_HUD` (100, 115 or 130), `EEP_MATCH_SET` (`Section.Key=value` lines for the settings file, separated by spaces) and `EEP_MATCH_TAG` (the folder's name, for runs side by side) change it. It installs with the project's package and install script when the server has finished interface data (`data-work/out/data` or `match-data/out/data`), else it copies in the programs alone. EE+'s own menu pages are off on the way there. `tools/ci/match_smoke.py` is also a small library for other scripts: `Match` starts a match, presses keys, clicks, drags, takes pictures, traces frames, reads the log and changes settings. `tools/ci/pierre.sh trial-onegame` puts copies of both games in one folder and starts the first mission of Empire Earth's Greek campaign with Steam's The Art of Conquest (issue #104), with a picture before and after a unit is given an order; it takes about 20 minutes.

## What is where

| Path | What it is |
|---|---|
| `src/version.h` | The version. The one place. |
| `src/product.h` | Every name EE+ shows, writes or looks for. The one place. C code includes it; the scripts, the settings file and `README.txt` hold `@EEP_NAME@` marks that `src/product.py` fills in. |
| `src/renderer/` | **EEPlusDisplay.dll**: a renderer plugin for the game that implements DirectDraw 7 / Direct3D 7 on Direct3D 11, plus the in-game parts (F12 panel, match information, match report, game modes, computer players, multiplayer helpers). C. |
| `src/launcher/` | **EE Plus Launcher.exe**: settings before the game, repair, update check, hotkeys. C, plain GDI. |
| `src/setup/` | **EE Plus Setup.exe**: the NSIS script; it runs the PowerShell installer. |
| `src/installer/` | The PowerShell install, uninstall and HUD-size scripts and their `.bat` starters. |
| `src/build_mod.py` | Builds the interface tables and textures from your own copy of the game, with `src/art.py` (the game's interface art, twice as large) and `src/hdtex.py` (the Ultra HD textures). |
| `src/rules/`, `src/tools/` | The Engineer rules, the game modes' map scripts, the tech tree, the sharp button pictures. |
| `src/package.py` | Puts the package together. |
| `src/paths.py` | The variables that say where the game and the tools' data are. |
| `tests/` | The tests. `tests/fixtures/` is made-up data; nothing in it comes from the game. |
| `tools/ci/` | The checks and the build image. |
| `tools/release/` | `sign_setup.py`: the release key, and the signature an update needs. `stage.sh`: `make release`. |
| `src/third_party/` | `blast.c` from zlib (unpacks the game's archive). |
| `tools/dev/` | Development helpers: a small disassembler, a NeoEE probe, a fake UPnP router. |
| `docs/upstream/` | Release notes of Empire Earth Re-Vision, whose source is not here. |

## The interface data

It is made from the game's own files, which are not in this repository, so `make check` does not cover it. It needs Python 3.11 or newer with Pillow, NumPy, OpenCV (with `dnn_superres`) and pefile.

1. Say where things are:

```sh
export EEP_GAME="/path/to/Empire Earth"          # the folder with Empire Earth.exe
export EEP_DATS=/path/to/EEEditorData/Vanilla    # from the EE-modders' DB Editor
export EEP_SR_MODELS=/path/to/models             # EDSR_x2.pb, EDSR_x4.pb, FSRCNN_x2.pb, FSRCNN_x3.pb
```

   For The Art of Conquest's menus, HUD and textures, also set `EEP_AOC` to the folder with `EE-AOC.exe`. Without it the package has nothing of The Art of Conquest's data.

2. `make -j8 data`. It unpacks the game's `Data\data.ssa` first (`src/ssa.py`; set `EEP_UNPACKED` if you have a folder with `db/` and `textures/` already) and makes the parts side by side into `out/data`. A finished part is not made again, so it can be stopped and started.

   On the build server: `tools/ci/data/run.sh` starts it there, from the copy of the game on that server, and gets the tools by itself. `tools/ci/data/run.sh fetch` shows how far it is, and brings `out/data` back when it is done.

3. `make package setup DATA=out/data`, or without the tools: `tools/ci/pierre.sh package setup DATA=out/data`. The result is `build/EE Plus Setup.exe`. It holds pictures made from the game's files: keep it to yourself unless you may share them.

4. `tools/ci/data/run.sh try` installs it on the build server into a copy of the game, starts the game from the launcher and brings pictures of both to `build/try/`.

## Updates

The launcher only starts a downloaded Setup that is signed with the release key. It looks at this repository's latest release without a login, so players only get updates while the repository is public. `tools/release/sign_setup.py key` makes the key in `~/.config/eeplus/`, outside this repository; keep a copy in a safe place, because no launcher that is out there takes an update signed with another key. `make release` signs Setup and sends it (see Releases). A release marked as a pre-release is not offered to players.

## Changing the version or a name

The version: `src/version.h` and the README's title (`make docs-check` compares them). A name: its value in `src/product.h`, and the files that carry it in their own name.

## Releases

Every pull request into `main` is a release:

1. Set the new version in `src/version.h` and in the README's title.
2. Open the pull request with the version as its title, `v` and three numbers and nothing else: `v1.0.0`. Its description is the release's description, so write it for players.
3. Commit, make Setup from that source, and run `make release` (`SETUP=<file>` when it is not `build/EE Plus Setup.exe`). It signs Setup and puts it into a draft release that players do not see. Run it again after every new Setup.
4. Wait for the check named `defender`: it installs that Setup three times on a Windows of GitHub's with Microsoft Defender on, with every edition of the game made up (`tools/ci/windows_trial.ps1`). When Defender objects, nothing can be released. Report the file to Microsoft as a [false alarm](https://www.microsoft.com/wdsi/filesubmission) and run the check again after their answer. Do not build until one happens to pass.
5. Merge the pull request. The same check runs once more, and GitHub then publishes the draft with the title and the description, and the launcher offers it to players.

GitHub cannot make Setup itself, because that needs the game's own files. `tools/ci/release.sh` therefore checks while the pull request is open, and again before it releases, that the title and the description are right and that the draft holds a signed Setup made from the same `src/`. Before it releases, it also checks that this is the very Setup Defender left alone (by its SHA-256). Without one the check fails and nothing is released: run `make release`, which also starts the failed check again.

## Testing with the game

The renderer writes everything it does to `eeplus_renderer.log` next to the game. `tools/dev/fake_igd.py` is a small UPnP router for testing the automatic port opening without a real one.
