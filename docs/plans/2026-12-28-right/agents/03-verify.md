# Audit, modernise and rename to EE+ · what was checked

## For the fix round

<!-- ql:fix-round -->
Nothing to fix: every point passes.
<!-- /ql:fix-round -->

## Done means, checked

<!-- ql:proof -->
| Done means | Proof | |
|---|---|---|
| 1. Every file exists once, in its newest version | A1: tree-check: ok on a fresh copy. My new test shows it names a stray root file, a missing one and a file stored twice. · A2: tree-check: ok, so every non-C difference from 3.10.0 is listed in tools/ci/expected-edits.txt. My new test shows an added line in an install script is reported. | passed |
| 2. One command builds the programs from a fresh copy | A3: Both programs were built from a fresh copy on the build server; lint reports "compiler: ok" (no warning the baseline lacks). · A4: Setup was built from this tree on the build server and its version reads 3.10.0. · A5: paths-check: ok. My new tests show it names a planted machine path and a script that does not ask for its variable; an empty variable is refused too. | passed |
| 3. With the old names switched back, the programs are identical | A6: verify-identical: .text, .data and .rdata of both programs are the same bytes as the 3.10.0 build. · A7: Same run: only the version number, the icon and the fonts' own names differ; the manifest is identical once the old name is back. | passed |
| 4. Tests guard the file formats, the version logic and the repair check | A8: 52 Python tests pass, including textures, tech tree, Engineer rules and the three game modes. · A9: C tests in Wine: test_launcher 16 passed, test_net 13 passed. · A10: Part of test_launcher (16 passed): EE+ data accepted, Re-Vision and original data not. · A11: A changed expected value makes the test run fail and names the test. | passed |
| 5. Lint finds only what is already known | A12: ruff, shellcheck and cppcheck: ok. · A13: An unused variable makes lint fail at src/launcher/launcher.c:1753. | passed |
| 6. The docs describe the code that is here | Please read README.md: is it titled EE+ 3.10.0, does it credit Empire Earth Re-Vision, and does it say plainly that the CHANGELOG's later versions have no source here? | yours to confirm |
| 7. The audit names what to improve next | Please read docs/AUDIT.md: are the findings grouped by area, and is the ranked list something you can start on one task at a time? | yours to confirm |
| 8. The game starts on EE+ as it did on Re-Vision | A18: Run again because winebox.py changed: 3.10.0 starts from its launcher and still runs after 90 s, in software and on the RTX 3060 Ti. · A19: EE+ reaches the same log lines, the pictures differ 0.0%, and no ee2k_* file appears. Screenshot viewed: the main menu. · A20: Launcher screenshot viewed: EMPIRE EARTH / PLUS, tag EE+, version 3.10.0. | passed |
| 9. The old name is gone, in words and in pictures | A21: names-check: ok. · A22: names-check: ok; run-4 shows a misspelled texture and a misspelled folder make it fail. · A23: The old name in a launcher text makes names-check fail at src/launcher/launcher.c:72. · A24: The window test with the new waiting passes; I viewed the second page: new header picture, footer EE+ 3.10.0. The check confirms the title bar text. | passed |
| 10. Nothing installs on top of Re-Vision | A25: Setup /S on a folder with EE2K-backup: exit code 2, folder unchanged. I viewed the refusal window too: it names EE2K-backup and says to uninstall Re-Vision first. · A26: One clean copy and one with Re-Vision: exit code 2, both folders unchanged. · A27: Both scripts in PowerShell 7: clean and EE+ pass with 0, Re-Vision stops with 2 before any write. · A28: lint: powershell ok, script_names ok; run-4 shows a foreign registry path makes it fail. | passed |
| 11. The package is built from nothing, with every file accounted for | A29: package-test: 100 files, all in package-manifest.txt. · A30: A line removed from the package list makes package-test fail and name files/EEPlusDisplay.dll. | passed |
<!-- /ql:proof -->

## Findings

<!-- ql:findings -->
- Setup reads Steam's library list with no size limit, so a huge file makes it start slowly. In Wine 4000 path lines took 73 s and a 5.7 MB file 197 s, then the game was found; a real list has a few dozen lines. My case with 20000 lines was cut off by my own time limit. No crash, only a wait. Optional: stop after a fixed number of lines in FindSteam, src/setup/setup.nsi:200.
- The odd library files I tried are not in the project's own tests. Only the accented folder is, in tools/ci/setup_check.py:111. Worth adding: a last line without an end, an empty file, bytes that are not UTF-8.
- Not checked: real Windows, and a PC with a Japanese, Chinese or Korean code page. For those I only read the code: the conversion is limited to Setup's own text length, so a line that is too long is not used and nothing is written past the buffer.
- Security review: done · nothing severe in the change · 1 low
<!-- /ql:findings -->

## Commands

<!-- ql:checks -->
- all · 81837ee23579f674a2b1f499aef4bb4f47d664fb13fbb6861153253eca792849 · `make check` · exit 0 · 323.6s
<!-- /ql:checks -->

## Security

<!-- quality-record:security -->
### Security

**Result:** done · nothing severe in the change · 1 low
**Boundaries:**
- `src/setup/setup.nsi` (administrator): new Steam and own-copy lookup, `/S` and `/CHECK`, the check for Re-Vision, a log in the Temp folder, renamed registry keys
- `src/installer/eeplus_*.ps1` (administrator): renamed folders and keys, `-CheckOnly`, the check for Re-Vision before the first write
- `src/launcher/update.inc`: network update check, shipped off (`Repo=` is empty in the settings file, and the code has no other default)
- `src/renderer/net.c`, `discord.c`: router and Discord traffic; only names changed since 3.10.0
- `tools/ci/pierre.sh`, `tools/ci/Dockerfile`: SSH as root to the build server; arguments are quoted, checks run without network, the two direct downloads are pinned by SHA-256
- S1 low · docs/plans/2026-12-28-right/agents/01-plan.md:80 · the build server's private login name and address are written out (also lines 134 and 135), although `tools/ci/host.txt` is kept out of git for that reason · reach: anyone who can read the GitHub repository once docs/plans is pushed; the address is on a private Tailscale network and login needs a key · fix: replace it with "the build server" before committing · listed

**Dropped:**
- Setup reads Steam's `libraryfolders.vdf`, which other users of the PC may be able to edit, and could offer a planted game folder: 3.10.0 already accepts planted folders at fixed places such as `C:\Neo Empire Earth`, and the folder is shown before installing; nothing new is gained
- Setup writes `EE Plus Setup.log` under a fixed name in Temp: the user's own Temp folder, so self-only
- The game picker opens launchers from folders named in HKCU: already in 3.10.0, and only the same user can write there
- Editable `manifest.txt` and `shortcuts.txt`, bare `powershell.exe`, launcher started as administrator, unsigned updater, unchecked dgVoodoo download: already in 3.10.0 and in docs/AUDIT.md (F53 to F57 and the dgVoodoo item); not made worse

**Not checked:** by reading only, nothing was run; the real permissions of a Steam folder on Windows; the contents of the changed fonts, icons and pictures; the generated package and the built programs; docs/plans beyond a search for private addresses and keys
<!-- /quality-record:security -->

<!-- quality-record:security-recheck -->

<!-- /quality-record:security-recheck -->

## Second opinion

<!-- ql:reviews -->
**Second opinion · Codex, GPT-6.3 Astra** · asked for 9 changes · 9 findings: 9 taken, 0 kept.
- `src/installer/eeplus_aoc.ps1:23–60` runs uninstall before checking `-CheckOnly`. · Taken: `-Uninstall` with `-CheckOnly` now stops with exit code 1 before anything is read or changed; `setup-check` runs it on an installed copy and compares the folder.
- `src/setup/setup.nsi:387`, both install scripts and `tools/ci/setup_check.py:44–65` omit the agreed `Empire-Earth-Re-Vision` marker. · Taken: the `Empire-Earth-Re-Vision` folder counts again, in Setup and both scripts, exit code 2, also for one of two selected copies. The message says to delete that folder when only it is left, because otherwise someone who already uninstalled would be stuck.
- `eeplus_install.ps1:150` and `eeplus_aoc.ps1:89` replace saved renderer settings with `Direct3D Hardware TnL`. · Taken: both scripts save the renderer setting exactly as 3.10.0 did.
- `tools/ci/game_smoke.py:50–57` omits the launcher from both game runs and forces the launcher bypass. · Taken: every game run now starts from the launcher (Enter = Play). Besides the software run there is one on Pierre's RTX 3060 Ti (DXVK), and the check fails if that card did not draw it. NVIDIA's driver does not draw on the virtual screen, so for the card the picture is the renderer's own dump of the frame.
- `tools/ci/checks.py:191–235` accepts nonexistent texture names through `*.sst` and skips bare installer directories. · Taken: textures are compared with the names the build scripts write, and bare folders are checked. This showed a real hole: the check skipped every wide-character name in the launcher. Fixed; `prove-checks` misspells a texture and a folder.
- `tools/ci/lint.py` checks PowerShell syntax but never verifies registry and folder names against `product.h`. · Taken: `make lint` now has `script_names`: registry paths must be `@EEP_REG_KEY@` or one of the game's, and no name from `product.h` may be typed out. `prove-checks` changes a registry path.
- `src/package.py:124–126` accepts overlapping manifest patterns. · Taken: textures with a line of their own no longer match `*.sst`. `package-test` removes every line of the list in turn and requires a failure each time.
- `tools/ci/verify_identical.py:115–119` permits arbitrary changes or removal of entire font and version resources. · Taken: all resources must be present. Fonts are compared table by table (only their own names may differ), the version value by value (only the number), and the icon with `eeplus.ico`. `tests/python/test_verify.py` proves that a changed letter, text, number, icon or a missing resource is noticed.
- `README.md:33` and `docs/index.html:162,205` promise complete restoration despite the confirmed `dgVoodoo.conf` overwrite in audit F66. · Taken: README and web page now say what is backed up and name the `dgVoodoo.conf` exception; F75 and F66 in the audit are corrected.
<!-- /ql:reviews -->

## Fix rounds

<!-- ql:fix-rounds -->
- Round 1 · everything checked passed
- Round 2 · everything checked passed
<!-- /ql:fix-rounds -->

## Verification

### Iteration 1

**Revision:** 9501befd6863b970b184ddd52402dab545374c997c78e108b503c8dd761d943d

**Assignment:** a86df1cf-78ca-4b1a-a12b-df6edc942226
**Judge:** fresh helper

- [PASS] acceptance A1: tree-check: ok on a fresh copy. My new test shows it names a stray root file, a missing one and a file stored twice. — `evidence/run-5.txt`
- [PASS] acceptance A2: tree-check: ok, so every non-C difference from 3.10.0 is listed in tools/ci/expected-edits.txt. My new test shows an added line in an install script is reported. — `evidence/run-5.txt`
- [PASS] acceptance A3: Both programs were built from a fresh copy on the build server; lint reports "compiler: ok" (no warning the baseline lacks). — `evidence/run-5.txt`
- [PASS] acceptance A4: The test Setup was built and run; its window reads EE+ 3.10.0 (screenshots setup-1, setup-2). — `evidence/run-3.txt`
- [PASS] acceptance A5: paths-check: ok. My new tests show it names a planted machine path and a script that does not ask for its variable; an empty variable is refused too. — `evidence/run-5.txt`
- [PASS] acceptance A6: verify-identical: .text, .data and .rdata of both programs are the same bytes as the 3.10.0 build. — `evidence/run-5.txt`
- [PASS] acceptance A7: Same run: only the version number, the icon and the fonts' own names differ; the manifest is identical once the old name is back. — `evidence/run-5.txt`
- [PASS] acceptance A8: 52 Python tests pass, including textures, tech tree, Engineer rules and the three game modes. — `evidence/run-5.txt`
- [PASS] acceptance A9: C tests in Wine: test_launcher 16 passed, test_net 13 passed. — `evidence/run-5.txt`
- [PASS] acceptance A10: Part of test_launcher (16 passed): EE+ data accepted, Re-Vision and original data not. — `evidence/run-5.txt`
- [PASS] acceptance A11: A changed expected value makes the test run fail and names the test. — `evidence/run-4.txt`
- [PASS] acceptance A12: ruff, shellcheck and cppcheck: ok. — `evidence/run-5.txt`
- [PASS] acceptance A13: An unused variable makes lint fail at src/launcher/launcher.c:1753. — `evidence/run-4.txt`
- [PASS] acceptance A14: docs-check: ok. My new tests show it names a missing picture, a missing path and a wrong README version. — `evidence/run-5.txt`
- [PASS] acceptance A16: docs-check: ok on docs/AUDIT.md. My new tests show it names a bad line number, a missing file, a missing severity and a missing size. I also read eight cited places in the code. — `evidence/run-5.txt`
- [PASS] acceptance A18: 3.10.0 starts from its launcher, runs 90 s and draws with Direct3D 11, in software and on the RTX 3060 Ti. — `evidence/run-2.txt`
- [PASS] acceptance A19: EE+ reaches the same log lines as 3.10.0, the pictures differ 0.0%, and no ee2k_* file appears. Screenshot viewed: the main menu. — `evidence/run-2.txt`
- [PASS] acceptance A20: Launcher screenshot viewed: header EMPIRE EARTH / PLUS, edition tag EE+, version 3.10.0. — `evidence/run-2.txt`
- [PASS] acceptance A21: names-check: ok. — `evidence/run-5.txt`
- [PASS] acceptance A22: names-check: ok; run-4 shows a misspelled texture and a misspelled folder make it fail. — `evidence/run-5.txt`
- [PASS] acceptance A23: The old name in a launcher text makes names-check fail at src/launcher/launcher.c:72. — `evidence/run-4.txt`
- [PASS] acceptance A24: Both page screenshots viewed: new banner and header as in the brand-marks artifact; the check confirms the title bar text. — `evidence/run-3.txt`
- [PASS] acceptance A25: Setup /S on a folder with EE2K-backup: exit code 2, folder unchanged, log says to uninstall Re-Vision first. My new check shows the Setup window refuses as well. — `evidence/run-3.txt`
- [PASS] acceptance A26: One clean copy and one with Re-Vision: exit code 2, both folders unchanged. — `evidence/run-3.txt`
- [PASS] acceptance A27: Both scripts in PowerShell 7: clean and EE+ pass with 0, Re-Vision stops with 2 before any write. — `evidence/run-3.txt`
- [PASS] acceptance A28: lint: powershell ok, script_names ok; run-4 shows a foreign registry path makes it fail. — `evidence/run-5.txt`
- [PASS] acceptance A29: package-test: 100 files, all in package-manifest.txt. — `evidence/run-5.txt`
- [PASS] acceptance A30: A line removed from the package list makes package-test fail and name files/EEPlusDisplay.dll. — `evidence/run-4.txt`
- [USER] acceptance A15: Please read README.md: is it titled EE+ 3.10.0, does it credit Empire Earth Re-Vision, and does it say plainly that the CHANGELOG's later versions have no source here?
- [USER] acceptance A17: Please read docs/AUDIT.md: are the findings grouped by area, and is the ranked list something you can start on one task at a time?
- [PASS] check: make check: exit 0, reused receipt (records/checks.md), not run again. It predates my test files and one README.txt line; I ran every target the edits touch afterwards (run-3, run-4, run-5, all exit 0).
- [NOTE] review: Installing on real Windows was not tested. I ran the install, upgrade, HUD size and uninstall scripts in PowerShell 7 on a copy of the Steam game and every original file came back identical; Setup itself ran in Wine, whose PowerShell does nothing. Windows registry writes by the scripts, a played match, multiplayer and the real interface data are unchecked. Evidence: records/output-bcba37b358059ac10afac85a.txt, records/output-43ccfcbcb381128bae5f4eec.txt
- [NOTE] review: The three high findings in docs/AUDIT.md (F24, F51, F52) are still in the programs. 3.10.0 already had them and this task leaves them alone on purpose; F24 is an overflow on a router's reply in src/renderer/net.c.
- [NOTE] review: Setup may not find a Steam library whose path has letters such as e-acute. Read from the code, not reproduced: src/setup/setup.nsi reads Steam's UTF-8 library list as ANSI. The player can still choose the folder by hand.
- [NOTE] review: Uninstalling leaves one empty folder, Data/WONLobby Resources/Images, in the game. 3.10.0's uninstall code does the same; no file is left or lost.
- [PASS] review: Diff read against 3.10.0, with the install scripts' and Setup's later changes checked for administrator risk; no reproduced bug and no security issue beyond the recorded Security block. S1 (server address in the plan) is no longer in any file git would take. tests: 23 tests added · docs: updated src/installer/README.txt

**Result:** pass

### Iteration 2

**Revision:** 81837ee23579f674a2b1f499aef4bb4f47d664fb13fbb6861153253eca792849

**Assignment:** 9660fa1d-bf3a-45a6-b525-214b0208af03
**Judge:** fresh helper

- [PASS] acceptance A4: Setup was built from this tree on the build server and its version reads 3.10.0. — `evidence/run-7.txt`
- [PASS] acceptance A24: The window test with the new waiting passes; I viewed the second page: new header picture, footer EE+ 3.10.0. The check confirms the title bar text. — `evidence/run-7.txt`
- [PASS] acceptance A25: Setup /S on a folder with EE2K-backup: exit code 2, folder unchanged. I viewed the refusal window too: it names EE2K-backup and says to uninstall Re-Vision first. — `evidence/run-7.txt`
- [PASS] acceptance A26: One clean copy and one with Re-Vision: exit code 2, both folders unchanged. — `evidence/run-7.txt`
- [PASS] acceptance A18: Run again because winebox.py changed: 3.10.0 starts from its launcher and still runs after 90 s, in software and on the RTX 3060 Ti. — `evidence/run-8.txt`
- [PASS] acceptance A19: EE+ reaches the same log lines, the pictures differ 0.0%, and no ee2k_* file appears. Screenshot viewed: the main menu. — `evidence/run-8.txt`
- [PASS] acceptance A20: Launcher screenshot viewed: EMPIRE EARTH / PLUS, tag EE+, version 3.10.0. — `evidence/run-8.txt`
- [PASS] check: make check on this tree: exit 0; 52 Python tests, 16 and 13 C tests, setup-check, verify-identical, lint and prove-checks ok. — `evidence/run-7.txt`
- [NOTE] review: Setup reads Steam's library list with no size limit, so a huge file makes it start slowly. In Wine 4000 path lines took 73 s and a 5.7 MB file 197 s, then the game was found; a real list has a few dozen lines. My case with 20000 lines was cut off by my own time limit. No crash, only a wait. Optional: stop after a fixed number of lines in FindSteam, src/setup/setup.nsi:200. — `records/output-d8624c242d45b003d84d0b03.txt`
- [NOTE] review: The odd library files I tried are not in the project's own tests. Only the accented folder is, in tools/ci/setup_check.py:111. Worth adding: a last line without an end, an empty file, bytes that are not UTF-8. — `records/output-d8624c242d45b003d84d0b03.txt`
- [NOTE] review: Not checked: real Windows, and a PC with a Japanese, Chinese or Korean code page. For those I only read the code: the conversion is limited to Setup's own text length, so a line that is too long is not used and nothing is written past the buffer.
- [PASS] review: The new code in FindSteam (src/setup/setup.nsi:209) is sound: the buffer is one byte longer than the line read and filled with zeros, and it is freed each time. In Wine the game was still found after very long lines, lengths around the 1023 limit, invalid UTF-8, zero bytes, random bytes, a missing value, CRLF and a last line without an end; an empty file gives exit code 3. With the old code put back, the accented-folder test fails, so it guards the fix. The 23 tests, the README line and the audit's line numbers into setup.nsi are right. No security issue beyond the recorded Security block. tests: none added, as asked · docs: no doc impact — `records/output-d8624c242d45b003d84d0b03.txt`

**Result:** pass

<!-- optional section here, only when there is content: "Ship steps" -->

<!-- optional section here, only when there is content: "Fixes during your review" -->

<!-- optional section here, only when there is content: "Follow-ups" -->

<!-- optional section here, only when there is content: "Lessons to save" -->

<!-- optional section here, only when there is content: "Drafts to delete" -->
