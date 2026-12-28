---
answers: app
answers_changed_at: 1798458470356
answers_changed_from: null
answers_changed_to: app
answers_changed_via: initial
answers_changed_by: claude-code
title: "Audit, modernise and rename to EE+"
request: "Right. We need to audit this, bring it into a modern, maintainable codebase, and then see where we can improve further."
type: feature
ui: true
overrides: []
stage: verify
iterations: 2
gate: final
created: 1798458470349
startup_owner: d74cf7387b846c65
gate_mode: two-gates
layout: three
profile: small
status: approved
approved: true
review_digest: 488c560a6b02581a029c50562f47d64beafc3df018706ebfff9e9ea3441ec636
review_basis: e25db66599c07752f3b91489ea2979980fe70ad9e600594b1c629e26b1b4d0e1
branch: main
base: e6aa9bf37ac00976f1b883afc857e84642c3fae0
base_ref: main
---

# Audit, modernise and rename to EE+

## Summary

You get one clean source tree, renamed from Re-Vision to **EE+** everywhere, that builds, tests and checks itself with one command (`make check`), plus a written audit with a ranked list of improvements. Apart from the new names, the game behaves exactly as before.

**Size:** about 8 slices and 32 tasks
**Trust boundary:** Setup and its PowerShell scripts run as administrator and now write new registry keys and folders; the launcher's update check is switched off. The build runs commands on Pierre over SSH and builds one Docker image there.
**Risk:** installing and uninstalling on real Windows is not run (Pierre has no Windows) — a renamed key or folder the scripts get wrong would show first on a player's PC; Done means 9 to 11 check it as far as Wine, PowerShell 7 and made-up data can.
**Integrations:** Pierre (Docker), Wine

## Problem

Anyone who wants to build or change Re-Vision hits four walls today:

| What is wrong | Evidence |
|---|---|
| Three versions in one repository | `src/` is 3.9.6, the loose root files are 3.10.0, the README and CHANGELOG describe 4.0 |
| Most files exist twice | 68 of the 97 root files are byte-identical copies of files under `src/` or `docs/`; 16 more differ (the root is newer) |
| The build only works on its author's machine | 13 scripts hold `/home/claude/...` paths; BUILDING.md names `src/version.h` and `tools/dev/`, which do not exist |
| Nothing checks a change | no tests, no lint, no CI; the version is typed by hand in 5 places (one still says 3.2) |
| The old name is everywhere | "Re-Vision", `EE2K` and `ee2k` appear about 790 times in 57 files, typed out each time |

## Diagrams

### Where every file ends up

```mermaid
flowchart TD
  subgraph before["Before"]
    r["root: 97 loose files<br/>3.10.0, mostly duplicates"]:::removed
    s["src/<br/>3.9.6, organised"]:::changed
    d["README, CHANGELOG<br/>describe 4.0"]:::changed
  end
  subgraph after["After"]
    root["root: README, CHANGELOG, BUILDING,<br/>LICENSE, Makefile only"]:::changed
    src["src/<br/>3.10.0 as EE+, one copy of each file"]:::focal
    ver["src/version.h, src/product.h<br/>the version and every name, once"]:::new
    tests["tests/<br/>Python and C tests"]:::new
    tools["tools/dev, tools/ci<br/>helpers, Docker image, checks"]:::new
    audit["docs/AUDIT.md<br/>findings and next improvements"]:::new
  end
  r -->|"newer files win"| src
  s --> src
  d -->|"corrected to EE+ 3.10.0"| root
```

### What each name becomes

| Today | After |
|---|---|
| "Empire Earth Re-Vision", "Re-Vision" on screen | "EE+" |
| `Re-Vision Launcher.exe`, `Re-Vision Setup.exe` | `EE Plus Launcher.exe`, `EE Plus Setup.exe` |
| `EE2KDisplay.dll`, renderer name "Re-Vision Renderer" | `EEPlusDisplay.dll`, "EE+ Renderer" |
| `ee2k_renderer.ini`, `ee2k_renderer.log` | `eeplus_renderer.ini`, `eeplus_renderer.log` |
| Folders `EE2K`, `EE2K-backup`, `Empire-Earth-Re-Vision` | `EEPlus`, `EEPlus-backup`, `EE-Plus` |
| Registry `Software\Re-Vision`, uninstall entry `EmpireEarthReVision` | `Software\EE Plus`, `EEPlus` |
| Scripts `ee2k_*.ps1`, "Install Re-Vision.bat" and the other starters | `eeplus_*.ps1`, "Install EE Plus.bat" and so on |
| Textures in the game's data: `ee2k_*.sst`, `ee2kuw_*` | `eepl_*.sst`, `eeplw_*` (never longer than today, the game's name fields have a fixed length) |
| Source files and code names: `ee2k_`, `rv_`, `RV_` | `eeplus_`, `eep_`, `EEP_` |

Not renamed, because they are not ours: the game's own registry key (`Software\SSSI\Empire Earth`), the four functions the game calls in the DLL, NeoEE's and dgVoodoo's names.

### How a check runs

```mermaid
flowchart TD
  a["make check<br/>on this machine"] --> b["tools/ci/pierre.sh<br/>sends the listed files and<br/>the baseline to Pierre"]
  b --> c["Docker image eeplus-build<br/>MinGW, NSIS, Wine, Python, PowerShell, linters"]:::new
  c --> d["build DLL and launcher"]
  c --> e["tests"]
  c --> f["lint"]
  c --> g["old names back:<br/>same machine code as before?"]:::focal
  c --> n["any old name left?"]:::new
  d --> h["result and logs<br/>come back here"]
  e --> h
  f --> h
  g --> h
  n --> h
```

## Interface

### The new wordmark and icon

Four pictures spell the name. "RE·VISION" under "EMPIRE EARTH" becomes "PLUS", and the icon reads "EE+" inside its ring, with the "+" beside the letters. You judge the look here; approving the Plan approves it.

```artifact
artifacts/brand-marks.html
```

## Done means

Runs as: a script. `make check` on this machine sends the task's files (a list of tracked and new files, never the whole folder) and a snapshot of the baseline, commit `e6aa9bf`, to Pierre, and runs every step inside the `eeplus-build` Docker image there. The tests bring their own made-up data in `tests/fixtures/`; only point 8 needs your game.

### 1. Every file exists once, in its newest version

| Step | Action | Expected |
|---|---|---|
| A1 | `make tree-check` | Root lists only `README.md`, `CHANGELOG.md`, `BUILDING.md`, `LICENSE`, `Makefile`, `.gitignore`, `.editorconfig`; no file content is listed twice, except the entries in `tools/ci/allowed-duplicates.txt` (the icon that the launcher and Setup each read from their own folder) |
| A2 | `make tree-check` puts the old names back into a scratch copy and compares every file that is not C code with its 3.10.0 original in the baseline | Identical, except the lines listed in `tools/ci/expected-edits.txt` (version, paths, the Re-Vision stop, the update setting) and the four redrawn pictures. The C code is proven by A6 |

### 2. One command builds the programs from a fresh copy

| Step | Action | Expected |
|---|---|---|
| A3 | Fresh copy on Pierre, then `make` | `build/EEPlusDisplay.dll` and `build/EE Plus Launcher.exe` exist; no compiler warning that the baseline build does not have |
| A4 | `make setup` with the package from A29 | Setup is made and its version reads 3.10.0. This one holds made-up data, so it is called `build/package-test/EE Plus Test Setup.exe` and can not be mistaken for a real `EE Plus Setup.exe` |
| A5 | `make paths-check` | No `/home/claude` or `/tmp/claude` anywhere; each script run without its path variable stops with one line naming the variable |

### 3. With the old names switched back, the programs are identical

Every name sits in one file (`src/product.h`); a test build that puts the old names back must give byte-for-byte what today's files produce, which proves the rename and the tidy-up changed nothing else.

| Step | Action | Expected |
|---|---|---|
| A6 | `make verify-identical`: builds the baseline with its own two Makefiles, and the new tree with the old names switched back, same compiler | The code and data sections (`.text`, `.data`, `.rdata`) of the DLL and the launcher are identical |
| A7 | Same run, launcher resources | Differ only in the file version (3.10.0 instead of 3.2), the icon, the program name in the manifest, and the family names inside the three fonts |

### 4. Tests guard the file formats, the version logic and the repair check

All of it runs on a fresh copy with no game and no outside tool: the tests carry a made-up format description, made-up records and made-up map scripts.

| Step | Action | Expected |
|---|---|---|
| A8 | `make test` (Python) | Texture file write then read gives the same picture; tech tree read then write gives the same bytes; the Engineer rules change exactly techs 10011, 10016 and 10019; Fast Start, Nomad and Regicide scripts come out as today |
| A9 | `make test` (C, run in Wine) | Version comparison ("v4.0.1" is newer than "3.10.0", equal is not newer), the update reply reader and the router address reader pass on good and malformed input |
| A10 | `make test` (C, run in Wine): the launcher's "is this our interface data?" check on three made-up folders | Data with `eepl_` textures counts as EE+; data with Re-Vision's `ee2k_` textures and the game's own data do not |
| A11 | Change one byte of a test's expected value, run `make test` | The run fails and names the test |

### 5. Lint finds only what is already known

| Step | Action | Expected |
|---|---|---|
| A12 | `make lint` | `ruff`, `shellcheck` and `cppcheck` exit clean against the recorded baseline in `tools/ci/` |
| A13 | Add an unused variable to a C file, run `make lint` | The run fails on that line |

### 6. The docs describe the code that is here

| Step | Action | Expected |
|---|---|---|
| A14 | `make docs-check` | Every path named in `BUILDING.md` exists; every picture linked from `README.md` and `docs/index.html` exists; the README's version equals `src/version.h` |
| A15 | You read the README at final review | It is titled EE+ 3.10.0, credits Empire Earth Re-Vision as the project it comes from, and says plainly that the CHANGELOG's later versions (up to 4.0) have no source here |

### 7. The audit names what to improve next

| Step | Action | Expected |
|---|---|---|
| A16 | `make docs-check` on `docs/AUDIT.md` | Every `file:line` it cites exists; every finding has a severity and every improvement a size |
| A17 | You read `docs/AUDIT.md` at final review | Findings by area (renderer, launcher and updater, installer, build tools, docs) and a ranked list of next tasks you can start one by one |

### 8. The game starts on EE+ as it did on Re-Vision

Both runs use a scratch copy of your game in Wine with the graphics card, with the launcher and the DLL next to `Empire Earth.exe` and the renderer registered under the name the game shows for it.

| Step | Action | Expected |
|---|---|---|
| A18 | `make game-smoke`, baseline: `EE2KDisplay.dll`, registered as "Re-Vision Renderer", 90 seconds | `ee2k_renderer.log` says the Direct3D 11 device was created and frames were drawn; the screenshot is not blank. Both are saved as the reference |
| A19 | Same run with `EEPlusDisplay.dll`, `eeplus_renderer.ini`, registered as "EE+ Renderer" | `eeplus_renderer.log` shows the same Direct3D 11 lines and reaches the same last milestone as A18; the screenshot shows the same screen; no `ee2k_*` file appears in the game folder |
| A20 | Start `EE Plus Launcher.exe` from the game folder in Wine, take a screenshot | The window opens; the header reads "EMPIRE EARTH" and "PLUS" as in the picture above; texts read "EE+"; the version reads 3.10.0 |

If the baseline itself does not start in Wine (A18), I report that as red with the log; it is not counted as a pass.

### 9. The old name is gone, in words and in pictures

| Step | Action | Expected |
|---|---|---|
| A21 | `make names-check` | No "Re-Vision", "ReVision", `EE2K`, `ee2k`, `rv_` or `RV_` in any file name or file content, except the exact places listed in `tools/ci/old-name-allowed.txt`: `LICENSE`, the CHANGELOG's past entries, `docs/upstream/`, the README's credit line, the audit, the code that detects a Re-Vision install, and the test files that hold the old names |
| A22 | `make names-check` cross-checks the names | Every file Setup and the install scripts copy, delete or look for exists under that exact name in the package list (A29); every texture name the renderer and the launcher ask for is one the build scripts write |
| A23 | Put the word "Re-Vision" back into one launcher text, run `make names-check` | The run fails on that line |
| A24 | Start `EE Plus Setup.exe` in Wine, screenshot its first and second page | The side banner and the page header are the new pictures; the title bar reads "EE+ 3.10.0" |

The pictures in `docs/images/` that show the old name are retaken from A19, A20 and A24, or taken out of the README.

### 10. Nothing installs on top of Re-Vision

An EE+ install over a game that Re-Vision already changed would save Re-Vision's files as "the originals". Setup and both install scripts (which can be started without Setup) check every chosen folder before they write to any.

| Step | Action | Expected |
|---|---|---|
| A25 | In Wine, run `EE Plus Setup.exe /S` on a folder that holds an `EE2K-backup` folder | Setup stops with exit code 2, writes nothing, and its log says to uninstall Re-Vision first |
| A26 | Same, with two game folders registered, one clean and one with Re-Vision | Exit code 2; neither folder is changed |
| A27 | `eeplus_install.ps1 -CheckOnly` and `eeplus_aoc.ps1 -CheckOnly` in PowerShell 7 on three made-up folders | Clean game: passes. Game with EE+ already installed: passes (an upgrade). Game with Re-Vision: stops with exit code 2 before writing anything |
| A28 | `make lint` parses every PowerShell script | No syntax error; the registry paths and folder names in them equal those in `src/product.h` |

Not run: a full install and uninstall, which need Windows PowerShell and the Windows registry.

### 11. The package is built from nothing, with every file accounted for

| Step | Action | Expected |
|---|---|---|
| A29 | `make package-test`: an empty folder and made-up game data in, package out | The package holds exactly the files in `tools/ci/package-manifest.txt`, each marked as built here or generated from the player's game; the game-mode folders (`EEPlus\modes\FastStart`, `Nomad`, `Regicide`) are there; no file of the game itself is in it |
| A30 | Remove one line from `tools/ci/package-manifest.txt`, run `make package-test` | The run fails and names the unlisted file |

## Approach

**Chosen:** move the 3.10.0 root files over their 3.9.6 copies in `src/`, put every name and the version in one place each, rename, then put a build, tests and checks around the code.
**Gives:** one place for every file and every name, a build that runs anywhere Docker does, and a safety net before the first real improvement.
**Costs:** a PC that has Re-Vision must uninstall it before installing EE+; the large C files stay large (`d3d_device.c` is 2,886 lines), and splitting and fixing them are entries in the audit.

- **The root files replace their older copies.** 16 newer files overwrite `src/`; `computer.c`, `discord.c` and `gamemodes.c` join `src/renderer/` and `make_modes.py` joins `src/tools/`; the 68 duplicates are deleted. Of the stray uploads, `Makefile (1)` becomes the renderer's Makefile, `download` becomes `.gitignore`, `bug_report.md` becomes the GitHub issue template, and `Re-vision` (an old copy of two docs) is deleted.
- **The version and every name live in one file each.** `src/version.h` holds 3.10.0 and `src/product.h` holds the names in the table above; the C code, the resource file, Setup, the PowerShell scripts and the Python tools read them instead of typing them out.
- **Everything is renamed to EE+, pictures included.** Texts, program and file names, folders, registry keys, source files and code names change as the table shows; the two Setup pictures, the icon and the launcher header are redrawn; Setup and both install scripts stop if they find a Re-Vision install.
- **Machine paths leave the scripts.** `EEP_GAME`, `EEP_UNPACKED`, `EEP_DATS` and `EEP_SR_MODELS` replace the fixed paths; `assemble31.sh` becomes `make package`, which starts from an empty folder and adds the game-mode scripts the old script left out although the renderer looks for them.
- **Pierre runs every check in one Docker image, and the audit is a document.** `tools/ci/Dockerfile` pins MinGW-w64, NSIS, Wine, Python, PowerShell 7 and the linters; only the image `eeplus-build` and the folder `/mnt/user/appdata/eeplus-build/` are created on Pierre; `docs/AUDIT.md` records what I find while reading all 22,000 lines, and nothing it lists is fixed here.

### In scope

- Moving, merging and deleting files as above; `src/re/` and `src/fake_igd.py` move to `tools/dev/`, where `BUILDING.md` already says they are.
- A top-level `Makefile` with `make`, `test`, `lint`, `check`, `setup`, `package`, `package-test`, `verify-identical`, `names-check`, `game-smoke`.
- The rename in every file of the repository, including file and folder names.
- `README.md`, `BUILDING.md` and `docs/index.html` corrected; `RELEASE_NOTES_4.0.md` moves to `docs/upstream/`.

### Not in this task

- Any change to what the renderer, launcher or installer do beyond the new names and Setup's stop on a Re-Vision install (bug and security fixes are audit entries).
- Renaming the GitHub repository (`ee-improved`) and this folder: those are yours to do.
- Carrying an existing Re-Vision install over to EE+ (settings, backups, uninstall entry).
- Building the interface data end to end: it needs the unpacked game data and the DB Editor's format files, which are not in the repository. The scripts are renamed, made to run from any path and import-tested only, so the renamed textures (`eepl_*.sst`) are first produced when someone runs that build.
- Reformatting the C code, and builds on GitHub (you chose Pierre).

## Decisions made for you

- **Docker on Pierre, not packages.** Pierre is Unraid: its system disk is in memory and has no package manager, so installed tools would vanish on restart.
- **`.rsrc` is left out of the identical-build check.** The resource file's version (3.2) is corrected to 3.10.0, which changes only what Windows shows under Properties.
- **The CHANGELOG is kept whole.** It is the project's history; a note at its top says which entries have source here.
- **Tests include the C files as they are.** The functions under test are private to large Windows files; a small test program includes those files unchanged, so no code moves and step A6 still holds.
- **No line-ending or formatting changes.** They would bury the real changes in the diff.
- **Copyright and credit stay.** `LICENSE` (MIT, Muatasim Al Zadjali) is not touched, and the README says EE+ comes from Empire Earth Re-Vision; the licence requires the notice to stay.
- **The update check ships switched off.** Today it points at the original author's repository and would offer Re-Vision 4.0 as an "update" to EE+; one line in `eeplus_renderer.ini` turns it on once this repository has a release.
- **Setup stops on a Re-Vision install instead of converting it.** You chose a rename that does not carry old installs over; stopping keeps the player's original game files safe.
- **Textures get the short `eepl_` prefix.** (`eep_` alone also occurs in the game's own `sheep_` names.) The game stores these names in fixed-length fields, and the build that would prove a longer name fits cannot run here.
- **The wordmark reads "EMPIRE EARTH" over "PLUS".** It keeps the existing layout and fonts; "EE+" is the name in running text. The picture under Interface shows it.
- **Setup and the install scripts get a check-only switch.** `/CHECK` and `-CheckOnly` run the Re-Vision check and stop, so it can be tested without installing.
- **The repair check reads the texture prefix from `src/product.h`.** Today it compares exactly five letters (`ee2k_`), which a new prefix would silently break.
- **The version stays 3.10.0.** The code is the same; the CHANGELOG gets one entry for the rename.
- **The identical-build check keeps an "old names" switch in the tests only.** It retires with the first task that changes behaviour on purpose.

## Assumptions

- Wine in Docker with the RTX 3060 Ti can start Empire Earth with the 3.10.0 renderer; `BUILDING.md` says the author tested it in Wine. If not, step A18 is red and I tell you.
- PowerShell 7 on Linux parses the Windows PowerShell scripts well enough to catch syntax errors; it cannot run their registry steps.
- The 3.10.0 root files are a complete set: every `#include` they name is present, and `Makefile (1)` lists all 17 renderer sources.

## Decided with you

<!-- ql:decided-by-you -->
- Question · The repository holds three versions at once. Which source do we modernise? — I only have what is in the repo.
- Question · How far does this task go? — Clean up and audit; improvements come next
- Question · The Windows build tools are not on this machine. Where does the build run? — Install onto Pierre, all tests run there.
- Question · Can you try the built game on a Windows PC before you approve the result? — No - you run on Pierre.
- Question · This machine is called bsl-server and I have no record of Pierre. What is Pierre, and how do I reach it? — Pierre is attached to QL via Tailscale. You've used it in HEAPS of other testing in Projects.
- Question · Is Empire Earth Gold Edition (GOG) installed on Pierre, so I can start the game there? — No, but I will install it before the build
- Question · How deep does the rename from Re-Vision go? — EVERYTHING.
- Question · Which spelling? — EE+ on screen, EE Plus in file names
<!-- /ql:decided-by-you -->

## Prerequisites

| # | Prerequisite | Met by | Status |
|---|---|---|---|
| P1 | Permission to run the agreed build | the user, at approval | granted · approved in the App, 2026-12-28 12:11 UTC |
| P2 | Empire Earth Gold (Steam), copied to Pierre at `/mnt/user/appdata/eeplus-build/game/Empire Earth`; needed only for steps A18 to A20 | the user, before the build ends | done 2026-12-28 |
| P3 | Permission to build the Docker image `eeplus-build` on Pierre and use the graphics card for steps A18 to A20 | the user, at approval | at approval |
| P4 | SSH from this machine to Pierre works without a password | probe on 2026-12-28, saved in the agents' file: Unraid 7.4, Docker 29.8.2, 217 GB free | met |


> [!ADDED] build · The person plays the Steam edition
> "I will be using Steam version, therefore we shall develop on the Steam version."
> The Steam copy is the one EE+ is tested with (A18 to A20). Setup also looks for it (Steam app 254760), and the lists say "Steam / GOG" where they said "GOG / Gold". GOG and NeoEE stay supported.

## Reviews

<!-- ql:reviews -->
**Second opinion · Codex, GPT-6.3 Astra** · asked for 8 changes · 8 findings: 8 taken, 0 kept.
- Done means 10 — A23. · Taken: The Re-Vision check now also sits in both install scripts, runs over every chosen folder before any write, and is tested on clean, EE+ and Re-Vision folders and a mixed selection (Done means 10, A25 to A27).
- Agents plan — Start and test. · Taken: The transfer is an explicit file list (tracked and new files, ignored files and docs/plans left out) plus a snapshot of baseline e6aa9bf; the checks read those, not git (Done means opening line; agents' Start and test).
- Done means 1–3 and 9. · Taken: A2 now compares non-C files after putting the old names back, C is proven by A6, A3 and A4 name the new files, and the allowlist covers the Re-Vision check and the old-name test files (Done means 1 to 3 and 9).
- Done means 8 — A17–A19. · Taken: The renderer is registered under its display name, both runs must show Direct3D 11 device creation and drawn frames in the log plus a non-blank screenshot, and the launcher runs from the game folder (Done means 8, A18 to A20).
- Done means 9 — A21. · Taken: The repair check takes the prefix and its length from product.h, and a test feeds it EE+, Re-Vision and foreign data (A10; Decisions made for you).
- Approach and A21 — packaging. · Taken: make package starts from an empty folder, a manifest marks each file as built here or generated from the game, the mode folders are added, and package-test proves it with made-up data (Done means 11, A29 and A30).
- Done means 4 — A8. · Taken: The tests carry their own made-up format description, records and map scripts, and the two scripts no longer read anything on import (Done means 4; agents' Contracts).
- Done means 9 — visual branding. · Taken: Both Setup pictures, the icon and the launcher header are redrawn, shown before and after in the brand-marks artifact for the person to judge, and checked by screenshots in Wine (Interface; A20, A24).
<!-- /ql:reviews -->

