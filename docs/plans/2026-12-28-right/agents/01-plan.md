# Audit, modernise and rename to EE+

## Your request

> Right. We need to audit this, bring it into a modern, maintainable codebase, and then see where we can improve further.

## Read first

- `BUILDING.md`: the layout the author intended (`src/version.h`, `tools/dev/`), which the tree does not yet match.
- `Makefile` (root) is the 3.10.0 launcher Makefile; `Makefile (1)` is the 3.10.0 renderer Makefile (17 sources, link order matters for step A6).
- `download` is the project's `.gitignore`; `Re-vision` is an old BUILDING.md + CHANGELOG (3.9.6) pasted together.

## Constraints

- Baseline is commit `e6aa9bf`. The root files (3.10.0) win over `src/` (3.9.6) wherever both exist.
- No behaviour change beyond names and Setup's Re-Vision guard: with the old names switched back (a test-only header that overrides `src/product.h`), `.text`, `.data`, `.rdata` of the DLL and the launcher must equal a baseline build made with the same compiler (A6); the launcher's `.rsrc` differs only by file version and icon (A7). Keep compiler flags and the source order of `Makefile (1)`.
- Order of work: consolidate, then centralise names in `src/product.h` with the old values and pass A6, then flip the values and rename files. Never rename and restructure in one step.
- The four DLL exports (`PIMGetName`, `PIMGetType`, `PIMIsValid`, `RPIMGetRasterizer`), `Software\SSSI\Empire Earth`, `Software\Neo\Empire Earth`, NeoEE and dgVoodoo names are not ours: do not rename.
- Texture names inside the game's data use `eepl_` / `eeplw_`: never longer than the `ee2k_` / `ee2kuw_` names they replace (fixed-length fields in the `dbui*.dat` files).
- Do not change line endings (`ee2k_aoc.ps1` is CRLF, the rest LF) and do not reformat C.
- `LICENSE` (MIT, Copyright 2026 Muatasim Al Zadjali) stays untouched.
- No game files in git. Game data lives only on Pierre under `/mnt/user/appdata/eeplus-build/game/`.
- Pierre is shared: other containers (`ollama`, `mam-hoi4-runner`, `cloudflared*`) and two VMs run there. Create only the image `eeplus-build`, containers named `eeplus-build-*` (always `--rm`), and the folder `/mnt/user/appdata/eeplus-build/`. Never stop, prune or restart anything else; no `docker system prune`.
- Pierre's `/root` is a RAM disk: keep nothing there.
- Never commit, push or switch branches unless the person asks.

## Findings

Three states in one repository:

| Where | Version | Evidence |
|---|---|---|
| `src/` | 3.9.6 | `src/launcher/update.inc:12` |
| root, loose | 3.10.0 | `update.inc:12`, `launcher.c:37`, `setup.nsi:17`, `report.inc:119` |
| docs | 4.0.0 | `CHANGELOG.md:5`, `README.md:3`, `RELEASE_NOTES_4.0.md` |

- Root files: 97; 68 byte-identical to a file under `src/` or `docs/`; 16 newer than their `src/` copy (`dd_main.c`, `ee2k_renderer.c`, `graphs.c`, `matchinfo.c`, `net.c`, `panel.c`, `text.c`, `launcher.c`, `report.inc`, `update.inc`, `setup.nsi`, `ee2k_install.ps1`, `ee2k_aoc.ps1`, `ee2k_uninstall.ps1`, `ee2k_renderer.ini`, `README.txt`); 13 root-only.
- Every root-vs-src diff only adds or edits lines consistent with a later version (for example `matchinfo.c` +295 −56, `launcher.c` +269 −24); no `src/` file carries a change the root lacks beyond those.
- No 4.0 code is present: no `RandomMapPage`, wiki, `Attack Move`, `Time Rift` or `version.h` anywhere. `README.md` links `docs/images/match.jpg`, `choose-map.jpg`, `loading.jpg`, which do not exist.
- `launcher.rc` still says `FILEVERSION 3,2,0,0`.
- Hardcoded paths (`/home/claude`, `/tmp/claude-0/...`) in 13 scripts: `assemble31.sh`, `build_mod.py`, `eedb.py`, `eedis.py`, `fake_igd.py`, `gen_hdicons.py`, `gen_techtree.py`, `hdtex.py`, `hudskin.py`, `neo.py`, `theme.py`, `widescreen.py`, `wizard_banner.py`.
- `make_modes.py` and `rules_mod.py` run at import (no `main()` guard); `techtree.py` reads the DB Editor format files at import through `eedb.DATS`.
- No `__FILE__`, `__LINE__`, `__DATE__` or `assert` in the C sources, so moving files cannot change the compiled code.

Audit leads to confirm and write up in `docs/AUDIT.md` (not to fix):

- Updater: `update.inc:264` runs the downloaded Setup with `ShellExecuteW`; HTTPS only, no hash or signature check; the repository comes from the ini (`[Update] Repo`, `update.inc:142`).
- Installer: every `.bat` and `setup.nsi:640` run PowerShell with `-ExecutionPolicy Bypass`; `ee2k_install.ps1:226` downloads dgVoodoo2 with no hash check; Setup requests admin.
- C: about 70 calls to `strcpy`/`strcat`/`sprintf`/`wcscpy` family across 19 files; game memory patched at fixed addresses in 10 files; `net.c:523` hand-rolled URL and HTTP/SOAP parsing of router replies (UPnP).
- Size: `d3d_device.c` 2,886 lines, `dd_main.c` 2,353, `launcher.c` 1,850 plus four `.inc` files compiled into it.

## Contracts

Names, from the person's answers ("EVERYTHING."; "EE+ on screen, EE Plus in file names"):

| Kind | Old | New |
|---|---|---|
| On screen | Empire Earth Re-Vision, Re-Vision | EE+ |
| Programs | `Re-Vision Launcher.exe`, `Re-Vision Setup.exe`, `Uninstall Re-Vision.exe` | `EE Plus Launcher.exe`, `EE Plus Setup.exe`, `Uninstall EE Plus.exe` |
| Renderer | `EE2KDisplay.dll`, "Re-Vision Renderer", "Re-Vision Renderer (Direct3D 11)" | `EEPlusDisplay.dll`, "EE+ Renderer", "EE+ Renderer (Direct3D 11)" |
| Settings, log | `ee2k_renderer.ini`, `ee2k_renderer.default.ini`, `ee2k_renderer.log` | `eeplus_renderer.ini`, `eeplus_renderer.default.ini`, `eeplus_renderer.log` |
| Folders | `EE2K`, `EE2K-backup`, `Empire-Earth-Re-Vision` | `EEPlus`, `EEPlus-backup`, `EE-Plus` |
| Registry | `HKCU\Software\Re-Vision`, uninstall `EmpireEarthReVision` (and `...NeoEE`) | `HKCU\Software\EE Plus`, `EEPlus` (and `EEPlusNeoEE`) |
| Scripts | `ee2k_*.ps1`, `* Re-Vision*.bat`, `dgVoodoo.ee2k.conf` | `eeplus_*.ps1`, `* EE Plus*.bat`, `dgVoodoo.eeplus.conf` |
| Game-data textures | `ee2k_*`, `ee2kuw_*` | `eepl_*`, `eeplw_*` |
| Window classes, user agents, UPnP description | `ReVisionNotice`, `Empire-Earth-Re-Vision-Launcher/x`, `Re-Vision/3.4`, "Empire Earth Re-Vision" | `EEPlusNotice`, `EE-Plus-Launcher/x`, `EE-Plus/3.4`, "EE+" |
| Source | files `ee2k_*`, fonts `ee2k_*.ttf`, `RVReport*.ttf`; identifiers `ee2k_`, `rv_`, `RV_`, `EE2K_` | `eeplus_*`, `EEPlusReport*.ttf`; `eeplus_`, `eep_`, `EEP_`, `EEPLUS_` |
| Environment | (hardcoded paths) | `EEP_GAME`, `EEP_UNPACKED`, `EEP_DATS`, `EEP_SR_MODELS` |

- `[Update] Repo` ships empty (today: `Muatasim2272/Empire-Earth-Re-Vision-Support-NeoEE-`, `ee2k_renderer.ini:239`); `ee2k_install.ps1:83` keeps a player's own value on upgrade, leave that logic.
- Re-Vision guard, in `setup.nsi`, `eeplus_install.ps1` and `eeplus_aoc.ps1` (the `.bat` starters bypass Setup): a folder counts as Re-Vision if it holds `EE2K-backup`, `EE2KDisplay.dll` or `Empire-Earth-Re-Vision`. Preflight every selected folder before the first write; any hit -> message "Uninstall Re-Vision first", exit code 2, nothing written anywhere. `/CHECK` (Setup) and `-CheckOnly` (scripts) stop after the preflight with 0 or 2. The scripts' preflight must run before any registry or Windows-only call so PowerShell 7 on Linux can run it.
- Repair detection (`repair.inc:83`): replace the literal `"ee2k_", 5` with the texture prefix from `product.h` and its `sizeof - 1`; with the old names switched back this must compile to the same code (A6).
- Package (`make package`): three classes, recorded per file in `tools/ci/package-manifest.txt`: built here (DLL, launcher, ini and its default copy, scripts and starters, fonts, README.txt), generated from the player's game (interface data per screen and HUD size, `dbtechtree.dat`, the three mode folders from `make_modes.py` under `EEPlus\modes\`, which `gamemodes.c:29` reads and `assemble31.sh` never made), and game-owned (never packaged). `package-test` assembles from an empty staging folder with synthetic inputs.
- Tests are self-contained: `tests/fixtures/dats/` (synthetic `common.dats`, `dbtechtree.dats`), synthetic tech tree records, two synthetic `.rmv` map scripts; `EEP_DATS` points at the fixtures; `make_modes.py` and `rules_mod.py` get `main()` guards so importing them reads nothing.
- Pictures: redraw `wizard.bmp` and `header.bmp` ("PLUS" for "RE·VISION"), `icon.png` and the `.ico` ("EE+" inside the ring: drop the "RV" line, set a teal "+" beside the "EE"; the person asked for the plus alongside the EE), update `wizard_banner.py`, and the launcher header text at `launcher.c:491` (`L"R E - V I S I O N"` -> `L"P L U S"`). Approved look: `artifacts/brand-marks.html`.

## Start and test

- Local machine (`bsl-server`) has `python3`, `pytest`, Pillow, NumPy, `gcc`, `make`; no MinGW, NSIS, Wine, cppcheck, shellcheck, ruff or Docker.
- Pierre: `ssh the build server` (key-based, paired in QualityLayer as `pierre`). Unraid 7.4, Docker 29.8.2, 12 cores, 94 GB RAM, RTX 3060 Ti (`nvidia-smi` works on the host), `/mnt/user` 217 GB free. No `make` or `python3` on the host: everything runs in the image.
- `tools/ci/pierre.sh <target>`: write `build/manifest.txt` from `git ls-files -co --exclude-standard` (tracked plus new files; ignored files and `docs/plans/` left out) and `rsync --files-from` it to `/mnt/user/appdata/eeplus-build/src/`; send `git archive e6aa9bf` unpacked to `/mnt/user/appdata/eeplus-build/baseline/`. `tree-check`, `names-check` and `verify-identical` read the manifest and the baseline folder, never `git`. Then `docker run --rm --name eeplus-build-<target> -v ...:/work eeplus-build make <target>`; copies `build/` logs back. `make check` on `bsl-server` calls it; inside the image `make check` runs the steps directly (detect with an `EEP_IN_IMAGE` variable).
- `game-smoke`: `Rasterizer Name` under `HKCU\Software\SSSI\Empire Earth` holds the renderer's display name, not the DLL name (`ee2k_install.ps1:251-253`: "Re-Vision Renderer"; new: "EE+ Renderer"). The launcher must sit next to `Empire Earth.exe` (`launcher.c:1770-1775`). Require positive Direct3D 11 evidence in the log of both runs (device created, frames presented) and a non-blank screenshot; a log that merely exists is not a pass. Work on a scratch copy, never on the folder the person installed.
- Setup pages and the launcher are screenshotted in Wine under Xvfb for A20 and A24.

## Checks

**Project checks:** `make check`

Run from the repository root, in this order:

```
make tree-check
make paths-check
make names-check
make
make setup
make package-test
make verify-identical
make test
make lint
make docs-check
make game-smoke
```

`make check` runs all but `game-smoke`, which needs prerequisite P2.

## Rejected approaches

- Installing packages on Pierre's host: Unraid has no package manager and its root is a RAM disk.
- Building on GitHub Actions: the person chose Pierre for all checks.
- Extracting the pure C functions into shared headers for testing: it reorders the object code and breaks the identical-build proof; a later task can do it once tests exist.
- Keeping `src/` (3.9.6) as the base and porting root changes by hand: the root files are complete and newer, so whole-file replacement is exact.

## Risks

- Install and uninstall on real Windows are not run: the renamed registry keys and folders in the PowerShell scripts are checked statically only (A22, A27, A28). Say so in the final report; `marks-pc` (Windows, on the tailnet) could close this if the person offers it.
- The interface-data scripts are renamed but not run; an `eepl_` texture name that the game rejects would show only in a full package build.

- Wine cannot start the game with the D3D11 renderer in a container: A18 goes red; report it, do not skip.
- MinGW output not reproducible between two builds: build the baseline twice first; if sections differ between two baseline builds, compare disassembly with addresses normalised and say so.
- `cppcheck` on 17,000 lines of Win32 C is noisy: record the baseline once, fail only on new findings.

## Pitfalls

- Old-name allowlist for `names-check` must be exact paths and line patterns, not whole-file wildcards, except `LICENSE`, `CHANGELOG.md` past entries and `docs/upstream/`.
- 791 occurrences of the old names across the 3.10.0 files; `setup.nsi` (62), `README.txt` (65) and `launcher.c` (40) carry most.
- `launcher.c:37` builds the version string after a `\x00b7` escape: keep the version in a separate string literal so the escape does not swallow the next digit.
- `setup.nsi` holds the version twice (`VERSION` and `VIProductVersion`, which needs four parts).
- `git mv` the root file onto the `src/` path (delete the old copy first) so history follows the 3.10.0 file.
- `ee2k.ico` exists in `src/launcher/` and `src/setup/` on purpose (each build reads its own folder); `tree-check` must allow listed, intended duplicates or the Makefiles must point at one copy.

## Proven before the gate

- 2026-12-28, `ssh -o BatchMode=yes the build server`: `os: Unraid OS 7.4 x86_64`, `cpu: 12 mem: 94G`, `docker 29.8.2`, `NVIDIA GeForce RTX 3060 Ti, 8192 MiB`, `/mnt/user 699G, 217G free`.
- `qualitylayer machines list`: `pierre  the build server  connected`.

## Evidence behind the choices

<!-- ql:evidence -->
**Q1 · The repository holds three versions at once. Which source do we modernise?**

- **I have the 4.0 source: I will add it first:** `CHANGELOG.md:5 (v4.0.0) vs update.inc:12 (RV_VERSION 3.10.0)`, `BUILDING.md: names src/version.h, tools/dev/, src/tools/maps/ - none exist`, `README.md: links docs/images/match.jpg, choose-map.jpg, loading.jpg - none exist`
- **3.10.0 is all there is: use the files in the root:** `launcher.c:37 (3.10.0) vs src/launcher/update.inc:12 (3.9.6)`, `Makefile (1): lists discord.c, gamemodes.c, computer.c; src/renderer/Makefile does not`
<!-- /ql:evidence -->
