# Audit, modernise and rename to EE+ · what was checked

## Why

The mod's source was three versions mixed together that only built on its author's PC; it is now one tree called Empire Earth Plus (EE+) that builds, tests and checks itself with one command, so improvements can start from the ranked list in `docs/AUDIT.md`.

- New name everywhere: **EE+** on screen, **EE Plus** in file names, with new icons and Setup pictures.
- The game plays and looks as in 3.10.0: with the old names switched back, the program code and data are the same bytes.
- Setup finds the Steam copy of the game by itself, also in a second Steam library.
- Setup and the install scripts stop, before changing anything, when the original mod is still installed.
- The update check is off until EE+ has a download page.
- Not tested: installing on real Windows, a played match, multiplayer, and a package made from the game's real interface data.

## Code

<!-- ql:code -->
9 of 11 points pass · Security: nothing severe in the change, 1 low
<!-- /ql:code -->

<!-- optional section "Diagrams": write it whenever the change crosses parts of the system -->

## Interface

The launcher, with the new header:

![The EE+ launcher](evidence/screen-26cb1abe25a240bfdaaf3564.png)

Setup's first page:

![Setup's first page](evidence/screen-9b0c59e1795af1b44469b981.png)

Setup stopping because the original mod is still installed:

![Setup's refusal](evidence/screen-5bde91cab8450a789fd5be13.png)

The game's main menu with EE+, the same picture as with 3.10.0:

![The main menu with EE+](evidence/screen-f2e674a073effcdbf2b0901a.png)

## Done means

<!-- ql:acceptance -->
No run has passed yet.

### 1. Every file exists once, in its newest version
- A1 · `make tree-check` → Root lists only `README.md`, `CHANGELOG.md`, `BUILDING.md`, `LICENSE`, `Makefile`, `.gitignore`, `.editorconfig`; no file content is listed twice, except the entries in `tools/ci/allowed-duplicates.txt` (the icon that the launcher and Setup each read from their own folder) · `evidence/run-5.txt`
- A2 · `make tree-check` puts the old names back into a scratch copy and compares every file that is not C code with its 3.10.0 original in the baseline → Identical, except the lines listed in `tools/ci/expected-edits.txt` (version, paths, the Re-Vision stop, the update setting) and the four redrawn pictures. The C code is proven by A6 · `evidence/run-5.txt`

### 2. One command builds the programs from a fresh copy
- A3 · Fresh copy on Pierre, then `make` → `build/EEPlusDisplay.dll` and `build/EE Plus Launcher.exe` exist; no compiler warning that the baseline build does not have · `evidence/run-5.txt`
- A4 · `make setup` with the package from A29 → Setup is made and its version reads 3.10.0. This one holds made-up data, so it is called `build/package-test/EE Plus Test Setup.exe` and can not be mistaken for a real `EE Plus Setup.exe`
- A5 · `make paths-check` → No `/home/claude` or `/tmp/claude` anywhere; each script run without its path variable stops with one line naming the variable · `evidence/run-5.txt`

### 3. With the old names switched back, the programs are identical
- A6 · `make verify-identical`: builds the baseline with its own two Makefiles, and the new tree with the old names switched back, same compiler → The code and data sections (`.text`, `.data`, `.rdata`) of the DLL and the launcher are identical · `evidence/run-5.txt`
- A7 · Same run, launcher resources → Differ only in the file version (3.10.0 instead of 3.2), the icon, the program name in the manifest, and the family names inside the three fonts · `evidence/run-5.txt`

### 4. Tests guard the file formats, the version logic and the repair check
- A8 · `make test` (Python) → Texture file write then read gives the same picture; tech tree read then write gives the same bytes; the Engineer rules change exactly techs 10011, 10016 and 10019; Fast Start, Nomad and Regicide scripts come out as today · `evidence/run-5.txt`
- A9 · `make test` (C, run in Wine) → Version comparison ("v4.0.1" is newer than "3.10.0", equal is not newer), the update reply reader and the router address reader pass on good and malformed input · `evidence/run-5.txt`
- A10 · `make test` (C, run in Wine): the launcher's "is this our interface data?" check on three made-up folders → Data with `eepl_` textures counts as EE+; data with Re-Vision's `ee2k_` textures and the game's own data do not · `evidence/run-5.txt`
- A11 · Change one byte of a test's expected value, run `make test` → The run fails and names the test · `evidence/run-4.txt`

### 5. Lint finds only what is already known
- A12 · `make lint` → `ruff`, `shellcheck` and `cppcheck` exit clean against the recorded baseline in `tools/ci/` · `evidence/run-5.txt`
- A13 · Add an unused variable to a C file, run `make lint` → The run fails on that line · `evidence/run-4.txt`

### 6. The docs describe the code that is here
- A14 · `make docs-check` → Every path named in `BUILDING.md` exists; every picture linked from `README.md` and `docs/index.html` exists; the README's version equals `src/version.h` · `evidence/run-5.txt`
- A15 · You read the README at final review → It is titled EE+ 3.10.0, credits Empire Earth Re-Vision as the project it comes from, and says plainly that the CHANGELOG's later versions (up to 4.0) have no source here

### 7. The audit names what to improve next
- A16 · `make docs-check` on `docs/AUDIT.md` → Every `file:line` it cites exists; every finding has a severity and every improvement a size · `evidence/run-5.txt`
- A17 · You read `docs/AUDIT.md` at final review → Findings by area (renderer, launcher and updater, installer, build tools, docs) and a ranked list of next tasks you can start one by one

### 8. The game starts on EE+ as it did on Re-Vision
- A18 · `make game-smoke`, baseline: `EE2KDisplay.dll`, registered as "Re-Vision Renderer", 90 seconds → `ee2k_renderer.log` says the Direct3D 11 device was created and frames were drawn; the screenshot is not blank. Both are saved as the reference
- A19 · Same run with `EEPlusDisplay.dll`, `eeplus_renderer.ini`, registered as "EE+ Renderer" → `eeplus_renderer.log` shows the same Direct3D 11 lines and reaches the same last milestone as A18; the screenshot shows the same screen; no `ee2k_*` file appears in the game folder
- A20 · Start `EE Plus Launcher.exe` from the game folder in Wine, take a screenshot → The window opens; the header reads "EMPIRE EARTH" and "PLUS" as in the picture above; texts read "EE+"; the version reads 3.10.0

### 9. The old name is gone, in words and in pictures
- A21 · `make names-check` → No "Re-Vision", "ReVision", `EE2K`, `ee2k`, `rv_` or `RV_` in any file name or file content, except the exact places listed in `tools/ci/old-name-allowed.txt`: `LICENSE`, the CHANGELOG's past entries, `docs/upstream/`, the README's credit line, the audit, the code that detects a Re-Vision install, and the test files that hold the old names · `evidence/run-5.txt`
- A22 · `make names-check` cross-checks the names → Every file Setup and the install scripts copy, delete or look for exists under that exact name in the package list (A29); every texture name the renderer and the launcher ask for is one the build scripts write · `evidence/run-5.txt`
- A23 · Put the word "Re-Vision" back into one launcher text, run `make names-check` → The run fails on that line · `evidence/run-4.txt`
- A24 · Start `EE Plus Setup.exe` in Wine, screenshot its first and second page → The side banner and the page header are the new pictures; the title bar reads "EE+ 3.10.0"

### 10. Nothing installs on top of Re-Vision
- A25 · In Wine, run `EE Plus Setup.exe /S` on a folder that holds an `EE2K-backup` folder → Setup stops with exit code 2, writes nothing, and its log says to uninstall Re-Vision first
- A26 · Same, with two game folders registered, one clean and one with Re-Vision → Exit code 2; neither folder is changed
- A27 · `eeplus_install.ps1 -CheckOnly` and `eeplus_aoc.ps1 -CheckOnly` in PowerShell 7 on three made-up folders → Clean game: passes. Game with EE+ already installed: passes (an upgrade). Game with Re-Vision: stops with exit code 2 before writing anything · `evidence/run-3.txt`
- A28 · `make lint` parses every PowerShell script → No syntax error; the registry paths and folder names in them equal those in `src/product.h` · `evidence/run-5.txt`

### 11. The package is built from nothing, with every file accounted for
- A29 · `make package-test`: an empty folder and made-up game data in, package out → The package holds exactly the files in `tools/ci/package-manifest.txt`, each marked as built here or generated from the player's game; the game-mode folders (`EEPlus\modes\FastStart`, `Nomad`, `Regicide`) are there; no file of the game itself is in it · `evidence/run-5.txt`
- A30 · Remove one line from `tools/ci/package-manifest.txt`, run `make package-test` → The run fails and names the unlisted file · `evidence/run-4.txt`
<!-- /ql:acceptance -->

## Checks

<!-- ql:stages -->
1. Checks and security · waiting · 1 review area unverified, 1 check, no findings · 2 not needed
2. Independent review · 9 of 9 Done means · 2 yours to confirm · 1 screen not captured, 9 findings fixed
3. Fix round · 1 round
4. Recheck · 9 of 9 Done means proven
<!-- /ql:stages -->

## Changed from the Plan

<!-- ql:risk -->
- 2 amendments to the approved Plan
<!-- /ql:risk -->

## Ship

<!-- ql:ship -->
Not shipped yet. Branch `main`, to `main`.
<!-- /ql:ship -->
