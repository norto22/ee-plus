# Plan review by Codex (gpt-6.3-astra · high)

REVISE: 8 items

1. **Done means 10 — A23.** Both install `.bat` files bypass Setup. Guard `ee2k_install.ps1` and `ee2k_aoc.ps1` too, preflight every selected folder before writing, and test clean installs, EE+ upgrades and mixed legacy selections.
   Answer: Taken · The Re-Vision check now also sits in both install scripts, runs over every chosen folder before any write, and is tested on clean, EE+ and Re-Vision folders and a mixed selection (Done means 10, A25 to A27).
2. **Agents plan — Start and test.** Copying the entire working tree without `.git` leaves A1–A6 without tracked-file metadata or baseline `e6aa9bf`. Transfer an explicit source manifest and baseline snapshot, excluding unrelated untracked files.
   Answer: Taken · The transfer is an explicit file list (tracked and new files, ignored files and docs/plans left out) plus a snapshot of baseline e6aa9bf; the checks read those, not git (Done means opening line; agents' Start and test).
3. **Done means 1–3 and 9.** A2 permits only version/path edits, A3–A4 require obsolete filenames, and A20 rejects the required legacy guard and test fixtures. Separate consolidation checks from final EE+ acceptance and allowlist necessary legacy references.
   Answer: Taken · A2 now compares non-C files after putting the old names back, C is proven by A6, A3 and A4 name the new files, and the allowlist covers the Re-Vision check and the old-name test files (Done means 1 to 3 and 9).
4. **Done means 8 — A17–A19.** The proposed registry value is wrong. `ee2k_install.ps1:251–253` registers the renderer’s display name. Require positive evidence of Direct3D 11 rendering in both runs and place the launcher beside the game executable as `launcher.c:1770–1775` requires.
   Answer: Taken · The renderer is registered under its display name, both runs must show Direct3D 11 device creation and drawn frames in the log plus a non-blank screenshot, and the launcher runs from the game folder (Done means 8, A18 to A20).
5. **Done means 9 — A21.** `repair.inc:83` compares five bytes against `ee2k_`. Derive the length from the renamed prefix and test that valid EE+ interface data passes repair detection while foreign data fails.
   Answer: Taken · The repair check takes the prefix and its length from product.h, and a test feeds it EE+, Re-Vision and foreign data (A10; Decisions made for you).
6. **Approach and A21 — packaging.** `assemble31.sh` assumes a populated package and omits mode generation required by `gamemodes.c:29`. Define package inputs and test assembly from an empty staging directory with synthetic data, distinguishing shipped files from game-owned and generated files.
   Answer: Taken · make package starts from an empty folder, a manifest marks each file as built here or generated from the game, the mode folders are added, and package-test proves it with made-up data (Done means 11, A29 and A30).
7. **Done means 4 — A8.** `techtree.py` loads external `.dats` definitions at import and `make_modes.py` reads game scripts immediately. Specify self-contained synthetic schemas, records and map scripts so fresh-clone tests work without P2 or DB Editor.
   Answer: Taken · The tests carry their own made-up format description, records and map scripts, and the two scripts no longer read anything on import (Done means 4; agents' Contracts).
8. **Done means 9 — visual branding.** Both `wizard.bmp` and `header.bmp` visibly contain RE-VISION, and `wizard_banner.py` preserves the title. Replace and visually verify both assets alongside the spaced launcher title at `launcher.c:491`. Rendered mockups — Not checked, none listed.
   Answer: Taken · Both Setup pictures, the icon and the launcher header are redrawn, shown before and after in the brand-marks artifact for the person to judge, and checked by screenshots in Wine (Interface; A20, A24).
