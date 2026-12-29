# Take on as many gh issues as you can in a single workflow

## Your request

> Take on as many gh issues as you can in a single workflow

Later, while planning: "I need you to plan quickly, this sssion will be unattended soon".

## Read first

- `docs/AUDIT.md`: F1 to F80 are issues #4 to #83, in order (issue = F + 3). Each has file, line, cause and fix; read the finding before touching its code. Tasks 1 to 14 are #84 to #97.
- `BUILDING.md`: how the checks and the data build run.
- `CHANGELOG.md` entries v3.12.1 (#127, #129) and v3.10.1 (#128): the original author's description of each fix, with addresses.

## Constraints

- Never commit, push, close an issue or upload anything unless the person asks.
- Pierre is shared: only the images `eeplus-build` and `eeplus-data`, containers named `eeplus-*` with `--rm`, and `/mnt/user/appdata/eeplus-build/`. No prune, no restart of anything else. The game folder there is read-only.
- No game file, unpacked data, DB Editor file (GPL-3.0), model or private key in git or in the package beyond what `tools/ci/package-manifest.txt` lists as generated.
- Keep the Steam, GOG and NeoEE copies working; each exe patch and hook keeps its expected-bytes check.
- Say "EE+"; `make names-check` stays.
- Version 3.11.0 in `src/version.h`, the README title and a CHANGELOG entry.
- The tree already has uncommitted changes under `docs/plans/2026-12-28-right/`: not ours, leave them.

## Findings

- `data.ssa` (read on Pierre): `rass`, version 1.0, directory size at byte 12, entries from byte 16 as length, name with end zero, then start, end (inclusive) and size, each 32 bit. 3,739 entries in Empire Earth, 826 in The Art of Conquest; the directory ends exactly where the header says. Most files start with `PK01`, a 32-bit unpacked size, 4 zero bytes, then `00 06`, which looks like a PKWARE implode stream (binary, 4 KB window): not yet unpacked. `db\dbbuttons.dat` is in both.
- DB Editor layouts: `EEEditorData/` in github.com/EE-modders/Empire-Earth---DB-Editor (GPL-3.0). Both `Vanilla/` and `AOC/` are there, with every `dbui*` layout the build reads.
- Models: `EDSR_x2/x4.pb` in Saafke/EDSR_Tensorflow and `FSRCNN_x2/x3.pb` in Saafke/FSRCNN_Tensorflow, both Apache-2.0.
- dgVoodoo2 2.87.5: GitHub gives `dgVoodoo2_87_5.zip` as sha256 `5ffde6927f7355ca3fdd5d785b581256a8e6539fa13e395a891ade6ba1040850`; check it against a download before writing it in.
- `net_early()` runs before `run_launcher()` in `startup_once` (`src/renderer/eeplus_renderer.c`): the cause of #28.
- `modes_ui_init` replaces the table entries that `net.c` later looks for: the cause of #31.
- `show_on_window` passes `linear ? 2 : 0` to `quad_draw`: the cause of #4.
- `game_smoke.py` compares with programs that `verify_identical.py` builds: it needs its own 3.10.0 reference (saved pictures and milestones) before that check goes.
- #2 and #3: `0x8afcdc` holds a list 200 ... 25000, 999999, but no direct reference to it was found. Out of scope.

## Contracts

- `src/ssa.py` and a C reader used by the launcher; both unpack `db\dbbuttons.dat` to the same bytes. For the C side zlib's `contrib/blast` (zlib licence, credited) is allowed.
- `EEPlus\hotkeys\dbbuttons.original.dat` is made on the player's PC from their own `data.ssa`.
- Update signature: ECDSA P-256 over the version and the SHA-256 of Setup, in `EE Plus Setup.exe.sig`; checked with Windows' bcrypt before Setup starts. The repository name is built in, not read from the settings file.
- `net_role()` gains "unknown"; features that change the game run only on a positive single player.
- The whole launch decision is one function: the downloaded file is held open against writing from the check until Setup runs, and a version not newer than this one is refused. A build-time switch keeps the check off whatever the settings file says.
- Router: the description address, `URLBase` and `controlURL` must all be the address that answered.
- Steam and GOG are two identities with their own Apps key, their own entry in the launcher's list (`cp_offer` drops the second copy today) and their own uninstall; an old shared key is taken over by the copy it points at.
- Backups: written to a temporary name, then renamed; their SHA-256 goes into HKLM, where normal users cannot write. `eeplus_install.ps1` and `launcher.c: grant_write` give rights only on the files the launcher writes. An elevated restore needs the hash to match.
- `make_report` cleans the finished text, whatever part it came from.
- The renderer uses only the shader bytes made in the build; `soft_shader` and `init_shaders` no longer call the compiler.
- Archive reader: every range is checked against the file, names may not leave the target folder, and unpacking stops at the size the entry states.
- Manifest: each name is written before its file is copied; an existing backup is never overwritten; paths that leave the game folder are refused.

## Build order

Slices 1, 5, 6, 8 (renderer) and 2, 3, 4, 7 (Setup, scripts, launcher, data) touch mostly different files and can run side by side; slice 9 comes last and alone. Slice 2 starts with the way to run a real install: Setup in Wine calling a stand-in `powershell.exe` that hands the script to PowerShell 7 (A33). If that cannot work, test Setup and the scripts apart and say so. Run `make check` after every slice. Start the data build early: upscaling time on Pierre is not known.

New targets to add: `install-test`, `data`, `shader-check`, `bench`. All but `data` and `bench` join `make check`.

## Checks

**Project checks:** `make check`

Also run by the build and Verify, from the repository root:

- tools/ci/pierre.sh game-smoke
- tools/ci/pierre.sh install-test
- tools/ci/pierre.sh shader-check
- tools/ci/pierre.sh bench
- tools/ci/pierre.sh data, then package and setup

## Risks

- A match has not been reached automatically. If the build finds a way to start one in Wine, use it for A27 and #34; otherwise report those as proven by logic only.
- The archive's compression is inferred from its first bytes. If it differs, slice 4 (#63, #79, #86, #92) is at risk; the rest is not.
- Device rebuild (#5) is the largest single fix. The plain message is the fallback, and the final report says which one was built.
- Slice 9 moves a lot of code: if it cannot be shown to change nothing, leave the rest of it open.

## Pitfalls

- `tools/ci/expected-edits.txt` and `tests/legacy/` go with the identity checks. `tools/ci/prove_checks.py` stays: drop only its identity cases and add one for each new check.
- Keep `RENDERER_C`'s order until slice 9.
- `eeplus_aoc.ps1` is CRLF, the rest LF.
