# Audit, modernise and rename to EE+ · the build

## Task cards

### Slice 1: Every file has one place, and the programs are the same bytes as 3.10.0

The newer files from the repository's root are in `src/`, the duplicates are gone, and one command builds the renderer and the launcher. A build with the old names put back is identical to 3.10.0.

- [x] T1 One copy of every file, with the newest version in `src/`
- [x] T2 One top-level build with the version and every name in one file each

**Validation:** automated: `tools/ci/pierre.sh tree-check`, `tools/ci/pierre.sh verify-identical` · manual: none

### Slice 2: The product is EE+ everywhere, and it will not install over Re-Vision

Every text, file, folder, registry key and picture carries the new name. Setup and both install scripts stop before writing anything when they find Empire Earth Re-Vision, and Setup finds the Steam copy.

- [x] T3 New names and pictures in every file
- [x] T4 Setup and the install scripts refuse a Re-Vision folder; Setup finds Steam

**Validation:** automated: `tools/ci/pierre.sh names-check`, `tools/ci/pierre.sh setup-check` · manual: look at `build/smoke/setup-1.png` and `build/smoke/setup-2.png`

### Slice 3: One command tests, lints and packages it

The scripts run from any folder, the package is put together from an empty folder and compared with a list, and tests and linters guard the code from here on.

- [x] T5 Scripts without machine paths, and a package compared with its list
- [x] T6 Tests for the data tools, the launcher and the network parsing, and the linters

**Validation:** automated: `tools/ci/pierre.sh check` · manual: none

### Slice 4: It runs in the real game, and the documents say what is true

The Steam game starts in Wine with the old and the new renderer and shows the same screen. The README, build guide and web page describe 3.10.0 as EE+, and `docs/AUDIT.md` lists what to improve next.

- [x] T7 Side-by-side run of the Steam game, and the launcher
- [x] T8 README, BUILDING, web page and changelog
- [x] T9 The audit

**Validation:** automated: `tools/ci/pierre.sh game-smoke`, `tools/ci/pierre.sh docs-check` · manual: the person reads `README.md` and `docs/AUDIT.md`

#### T1
- **Objective:** The 3.10.0 files that lay loose in the root replace their older copies in `src/`, and 68 duplicates go, so there is one copy to edit.
- **Files:** `src/`, `tools/dev/`, `docs/upstream/`, `.gitignore`, `.editorconfig`, `tools/ci/checks.py`, `tools/ci/expected-edits.txt`, `tools/ci/allowed-duplicates.txt`
- **Notes:** `tools/ci/checks.py` holds the map from old to new paths; `expected-edits.txt` is written by `checks.py tree-check --write` and has to be read when it changes.
- **Test first:** `tree-check` fails on the baseline tree: it has files in the root that do not belong there and the same file twice.
- **Done when:**
  - verify: `tools/ci/pierre.sh tree-check`

#### T2
- **Objective:** `src/version.h` and `src/product.h` hold the version and every name; one Makefile builds both programs.
- **Files:** `Makefile`, `src/version.h`, `src/product.h`, `src/product.py`, `tests/legacy/product.h`, `tools/ci/verify_identical.py`, `tools/ci/Dockerfile`, `tools/ci/pierre.sh`, `src/renderer/`, `src/launcher/`
- **Notes:** The order of the C files in the Makefile is the order of the code in the DLL.
- **Test first:** `verify-identical` fails when any text, name or line of code differs once the old names are back.
- **Done when:**
  - verify: `tools/ci/pierre.sh verify-identical`

#### T3
- **Objective:** Rename texts, files, folders, registry keys, textures, fonts and pictures from Re-Vision to EE+.
- **Files:** `src/`, `tools/ci/old-name-allowed.txt`, `src/setup/wizard.bmp`, `src/setup/header.bmp`, `src/launcher/icon.png`, `src/launcher/eeplus.ico`, `src/setup/eeplus.ico`
- **Notes:** Textures use `eepl_`: `eep_` occurs in the game's own `sheep_` names, and the launcher's repair check looks for the prefix anywhere in the file.
- **Test first:** `names-check` fails on any old name outside the allowed list, and on any file a program or script asks for that the package does not have.
- **Done when:**
  - verify: `tools/ci/pierre.sh names-check`

#### T4
- **Objective:** Setup and both install scripts stop with exit code 2, before writing anything, when a chosen folder holds Empire Earth Re-Vision. Setup finds the Steam copy (app 254760).
- **Files:** `src/setup/setup.nsi`, `src/installer/eeplus_install.ps1`, `src/installer/eeplus_aoc.ps1`, `tools/ci/setup_check.py`, `tools/ci/winebox.py`
- **Notes:** A silent Setup writes its reason to `%TEMP%\EE Plus Setup.log`.
- **Test first:** `setup-check` runs Setup and the scripts on clean, EE+ and Re-Vision folders and compares every file before and after.
- **Done when:**
  - verify: `tools/ci/pierre.sh setup-check`

#### T5
- **Objective:** Environment variables replace the paths of the author's machine, and `src/package.py` replaces `assemble31.sh`.
- **Files:** `src/paths.py`, `src/package.py`, `src/build_mod.py`, `src/hdtex.py`, `src/tools/`, `src/rules/`, `src/theme/`, `tools/dev/`, `tools/ci/package_test.py`, `tools/ci/package-manifest.txt`
- **Notes:** The game's own button list is no longer packaged (game files stay out), so the launcher's Hotkeys page needs an audit entry.
- **Test first:** `package-test` fails when the package has a file more or less than the list.
- **Done when:**
  - verify: `tools/ci/pierre.sh package-test`

#### T6
- **Objective:** Tests for the data formats, the game modes, the names, the launcher's repair check and the router-reply parsing; linters for Python, shell, C and PowerShell.
- **Files:** `tests/`, `tools/ci/run_c_tests.py`, `tools/ci/lint.py`, `tools/ci/ruff.toml`, `tools/ci/cppcheck-baseline.txt`, `tools/ci/prove_checks.py`
- **Notes:** The 3.10.0 code's own cppcheck and compiler findings are recorded, and only new ones fail.
- **Test first:** a changed expected value fails `make test` and names the test (A11).
- **Done when:**
  - verify: `tools/ci/pierre.sh test lint`

#### T7
- **Objective:** Start the Steam game in Wine with 3.10.0's renderer and with EE+'s, and compare log and screen; start the launcher.
- **Files:** `tools/ci/game_smoke.py`, `docs/images/launcher.png`
- **Notes:** The container has no network. The game folder is mounted read-only and copied.
- **Test first:** the 3.10.0 run is the reference: if it does not draw, the check is red.
- **Done when:**
  - verify: `tools/ci/pierre.sh game-smoke`

#### T8
- **Objective:** The documents describe EE+ 3.10.0 and nothing the source does not have.
- **Files:** `README.md`, `BUILDING.md`, `CHANGELOG.md`, `docs/index.html`, `.github/ISSUE_TEMPLATE/bug_report.md`, `src/installer/README.txt`, `docs/images/`
- **Notes:** The changelog's versions after 3.10.0 have no source here; the README says so.
- **Test first:** `docs-check` fails on a named file or picture that does not exist and on a version that is not `src/version.h`'s.
- **Done when:**
  - verify: `tools/ci/pierre.sh docs-check`

#### T9
- **Objective:** Read all the source and write down defects, risks and a ranked list of next tasks.
- **Files:** `docs/AUDIT.md`
- **Notes:** Nothing it lists is fixed in this task, except defects in code this task adds.
- **Test first:** `docs-check` fails when a cited line does not exist, a finding has no severity or an improvement no size.
- **Done when:**
  - verify: `tools/ci/pierre.sh docs-check`

## Proof order

- A1 · after slice 1
- A2 · after slice 1
- A3 · after slice 1
- A6 · after slice 1
- A7 · after slice 1
- A21 · after slice 2
- A22 · after slice 2
- A23 · after slice 2
- A4 · after slice 2
- A24 · after slice 2
- A25 · after slice 2
- A26 · after slice 2
- A27 · after slice 2
- A5 · after slice 3
- A8 · after slice 3
- A9 · after slice 3
- A10 · after slice 3
- A11 · after slice 3
- A12 · after slice 3
- A13 · after slice 3
- A28 · after slice 3
- A29 · after slice 3
- A30 · after slice 3
- A14 · after slice 4
- A15 · after slice 4
- A16 · after slice 4
- A17 · after slice 4
- A18 · after slice 4
- A19 · after slice 4
- A20 · after slice 4

## Notes

- Plan (agreed): Steam is the edition EE+ is developed and tested on; Setup also finds it. In the same edit, from the agent: the texture prefix is eepl_ (eep_ also occurs in the game's own sheep_ names), and A7 names the renamed fonts and manifest
- Plan (amended): The Setup made from made-up test data has its own name (EE Plus Test Setup.exe); texture name eepl_ corrected in one more place

- The Setup from A29's package is made of made-up test data. It is called `EE Plus Test Setup.exe` and stays in `build/package-test/`, so nobody hands it out as the real one.
- The game closes at start-up when Windows has no sound device, with or without the mod. The image has a silent one (`/etc/asound.conf`).
- Plan (amended): The build server's login address is replaced by the words 'the build server' in the agent notes (agents/01-plan.md); nothing else changed
- verification round 1 was recorded while 6 files changed, 6 of them code the run exercised; rerun it or keep it and say why here; nothing you approved changes

## For Verify

- Nothing is committed: the whole change is in the working tree, against `e6aa9bf`.
- Steps that share a run read that run's log: A2 (A1), A7 (A6), A9 and A10 (A8), A13, A23 and A30 (A11), A16 (A14), A19 and A20 (A18), A22 (A21), A28 (A12), A4, A24, A26 and A27 (A25). The logs are in `build/logs/`.
- A15 and A17 are read by the person at final review.
- Findings in `docs/AUDIT.md` are 3.10.0's own and are not fixed here, by the Plan.
- Not covered: a real install of EE+ into the game (it needs the interface data, row 3 of the audit's task list), a match, and multiplayer. The game check starts from the launcher and goes as far as the main menu, in software and on Pierre's graphics card.
