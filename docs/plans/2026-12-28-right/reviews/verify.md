# Verification review by Codex (gpt-6.3-astra · high)

REVISE: 9 items

1. `src/installer/eeplus_aoc.ps1:23–60` runs uninstall before checking `-CheckOnly`. Reject the combined switches before any registry changes or deletions, and test that the folder remains unchanged.
   Answer: Taken · `-Uninstall` with `-CheckOnly` now stops with exit code 1 before anything is read or changed; `setup-check` runs it on an installed copy and compares the folder.
2. `src/setup/setup.nsi:387`, both install scripts and `tools/ci/setup_check.py:44–65` omit the agreed `Empire-Earth-Re-Vision` marker. The test explicitly expects success. Restore refusal with exit code 2, including mixed selections.
   Answer: Taken · the `Empire-Earth-Re-Vision` folder counts again, in Setup and both scripts, exit code 2, also for one of two selected copies. The message says to delete that folder when only it is left, because otherwise someone who already uninstalled would be stuck.
3. `eeplus_install.ps1:150` and `eeplus_aoc.ps1:89` replace saved renderer settings with `Direct3D Hardware TnL`. Preserve the original registry value as 3.10.0 did so uninstall restores the player's actual selection.
   Answer: Taken · both scripts save the renderer setting exactly as 3.10.0 did.
4. `tools/ci/game_smoke.py:50–57` omits the launcher from both game runs and forces the launcher bypass. `winebox.py` also forces software rendering. Exercise the agreed launcher and GPU configuration before counting A18–A19 as passed.
   Answer: Taken · every game run now starts from the launcher (Enter = Play). Besides the software run there is one on Pierre's RTX 3060 Ti (DXVK), and the check fails if that card did not draw it. NVIDIA's driver does not draw on the virtual screen, so for the card the picture is the renderer's own dump of the frame.
5. `tools/ci/checks.py:191–235` accepts nonexistent texture names through `*.sst` and skips bare installer directories. Compare requests against generated names and test misspelled texture and package paths.
   Answer: Taken · textures are compared with the names the build scripts write, and bare folders are checked. This showed a real hole: the check skipped every wide-character name in the launcher. Fixed; `prove-checks` misspells a texture and a folder.
6. `tools/ci/lint.py` checks PowerShell syntax but never verifies registry and folder names against `product.h`. Add the A28 comparison and a test that changes the registry path.
   Answer: Taken · `make lint` now has `script_names`: registry paths must be `@EEP_REG_KEY@` or one of the game's, and no name from `product.h` may be typed out. `prove-checks` changes a registry path.
7. `src/package.py:124–126` accepts overlapping manifest patterns. Removing the ultrawide texture entry still passes through `*.sst`. Make the categories exclusive and test removal of each required pattern.
   Answer: Taken · textures with a line of their own no longer match `*.sst`. `package-test` removes every line of the list in turn and requires a failure each time.
8. `tools/ci/verify_identical.py:115–119` permits arbitrary changes or removal of entire font and version resources. Verify resource presence and compare their contents after normalising only the approved changes.
   Answer: Taken · all resources must be present. Fonts are compared table by table (only their own names may differ), the version value by value (only the number), and the icon with `eeplus.ico`. `tests/python/test_verify.py` proves that a changed letter, text, number, icon or a missing resource is noticed.
9. `README.md:33` and `docs/index.html:162,205` promise complete restoration despite the confirmed `dgVoodoo.conf` overwrite in audit F66. Correct those claims and update F75, which incorrectly says no test imports the theme.
   Answer: Taken · README and web page now say what is backed up and name the `dgVoodoo.conf` exception; F75 and F66 in the audit are corrected.
