# EE+ 3.11.0: 99 open issues · the build

## Task cards

### Slice 1: The old comparison is gone and the version is 3.11.0

The checks no longer ask for 3.10.0's exact bytes, so behaviour may change. The game start check still compares pictures with 3.10.0.

- [x] T1 Retire the identity checks and set the version

**Validation:** automated: `tools/ci/pierre.sh tree-check` · manual: none

### Slice 2: Network and match state hold up

A hostile router reply is refused and modes end with their match. Multiplayer survives a HUD change in the launcher.

- [x] T2 Router code, hooks, roles and the shared unit walk

**Validation:** automated: `tools/ci/pierre.sh test-c` · manual: none

### Slice 3: The picture is smooth and shaders come with the build

Scaling is smooth, brightness works, and a lost device does not freeze the picture. No shader is compiled during a match.

- [x] T3 Graphics findings, built-in shaders, chat lines and dark water

**Validation:** automated: `tools/ci/pierre.sh all test-c` · manual: none

### Slice 4: Install and uninstall are safe

Stopping half-way loses nothing and a failed uninstall can be repeated. Administrator runs trust no list a user can edit.

- [x] T4 Setup and the install scripts

**Validation:** automated: `tools/ci/pierre.sh install-test setup-check` · manual: none

### Slice 5: The launcher, updates and the real Setup work

Hotkeys reads the player's own data, only a signed Setup starts, and the report is clean. A real Setup is made from the Steam copy.

- [ ] T5 Launcher, archive reader, signing, data build

**Validation:** automated: `tools/ci/pierre.sh test` · manual: none

### Slice 6: The parts work together

All four areas are in one tree and every check passes on it, with the game started from it.

- [ ] T6 Merge, new checks proven, benchmark

**Validation:** automated: `tools/ci/pierre.sh check` · manual: none

### Slice 7: The code is easier to read and does the same

The largest functions are split and repeated helpers are shared, with the same results before and after.

- [ ] T7 Split the large functions, share the helpers

**Validation:** automated: `tools/ci/pierre.sh check` · manual: none

#### T1
- **Objective:** The byte comparison with 3.10.0 goes; `game_smoke.py` builds the old programs itself.
- **Files:** `Makefile`, `BUILDING.md`, `README.md`, `src/version.h`, `tools/ci/checks.py`, `tools/ci/game_smoke.py`, `tests/python/test_checks.py`, `tools/ci/old-name-allowed.txt`
- **Notes:** `tests/legacy/product.h` stays: `game_smoke.py` and `test_product.py` read the old names from it.
- **Test first:** **Trivial:** removal; the remaining checks still run.
- **Done when:**
  - verify: `tools/ci/pierre.sh tree-check`

#### T2
- **Objective:** #27 to #32, #34 to #51 and #127.
- **Files:** `src/renderer/net.c`, `src/renderer/gamemodes.c`, `src/renderer/computer.c`, `src/renderer/matchinfo.c`, `src/renderer/graphs.c`, `src/renderer/discord.c`, `src/renderer/panel.c`, `src/renderer/lang.c`, `src/renderer/diag.c`, `src/renderer/eeplus_renderer.c`, `src/renderer/eeplus_renderer.ini`, `src/renderer/techtree.c`, `tests/c/test_net.c`
- **Notes:** Built in its own worktree, then merged.
- **Test first:** C tests feed hostile replies and made-up match tables; they fail on the old code.
- **Done when:**
  - verify: `tools/ci/pierre.sh test-c`

#### T3
- **Objective:** #4 to #25, #128 and #129.
- **Files:** `src/renderer/dd_main.c`, `src/renderer/d3d_device.c`, `src/renderer/post.c`, `src/renderer/shadow.c`, `src/renderer/text.c`, `src/renderer/msaa.c`, `src/renderer/d3d11_backend.h`, `Makefile`, `tools/ci/run_c_tests.py`
- **Notes:** Built in its own worktree, then merged.
- **Test first:** C tests for flags, clipping, formats and states; a broken shader stops the build.
- **Done when:**
  - verify: `tools/ci/pierre.sh all test-c`

#### T4
- **Objective:** #54, #55, #57 to #62, #64, #66 to #69, #72, #73, #76, #77, #100 and #101.
- **Files:** `src/setup/setup.nsi`, `src/installer/`, `src/product.h`, `tools/ci/setup_check.py`, `tools/ci/install_test.py`, `Makefile`
- **Notes:** Built in its own worktree, then merged. Shares the Steam identity and the launcher arguments with T5.
- **Test first:** `install-test` breaks off, repeats and uninstalls on made-up folders; it fails on the old scripts.
- **Done when:**
  - verify: `tools/ci/pierre.sh install-test setup-check`

#### T5
- **Objective:** #33, #56, #59, #60, #63 to #65, #68, #70, #71, #74, #75 and #78 to #83.
- **Files:** `src/launcher/`, `src/ssa.py`, `src/eedb.py`, `src/techtree.py`, `src/build_mod.py`, `src/hdtex.py`, `src/widescreen.py`, `src/theme/`, `src/tools/`, `src/third_party/`, `tools/release/`, `tests/python/`, `tests/c/test_launcher.c`, `tests/c/test_archive.c`, `Makefile`
- **Notes:** Built in its own worktree, then merged. The private key stays outside the repository.
- **Test first:** Tests for the archive, the signature, the report and the table code fail without the change.
- **Done when:**
  - verify: `tools/ci/pierre.sh test`

#### T6
- **Objective:** Bring the worktrees together, add the new checks to `make check`, and prove each can fail.
- **Files:** `Makefile`, `tools/ci/prove_checks.py`, `tools/ci/package-manifest.txt`, `tools/ci/cppcheck-baseline.txt`, `tools/ci/bench.py`, `CHANGELOG.md`, `BUILDING.md`, `docs/AUDIT.md`
- **Notes:** After T2 to T5.
- **Test first:** `prove-checks` breaks the code once for each new check.
- **Done when:**
  - verify: `tools/ci/pierre.sh check`

#### T7
- **Objective:** #26, #52 and #97.
- **Files:** `src/renderer/`, `Makefile`
- **Notes:** Last, after T6.
- **Test first:** **Qualification:** the same tests and the same game picture before and after.
- **Done when:**
  - verify: `tools/ci/pierre.sh check`

## Proof order

- A1 · after slice 2
- A2 · after slice 2
- A29 · after slice 2
- A3 · after slice 2
- A4 · after slice 2
- A5 · after slice 2
- A30 · after slice 2
- A19 · after slice 3
- A20 · after slice 3
- A23 · after slice 3
- A35 · after slice 3
- A7 · after slice 4
- A8 · after slice 4
- A9 · after slice 4
- A10 · after slice 4
- A11 · after slice 4
- A32 · after slice 4
- A33 · after slice 4
- A12 · after slice 4
- A13 · after slice 4
- A14 · after slice 4
- A6 · after slice 5
- A31 · after slice 5
- A16 · after slice 5
- A17 · after slice 5
- A18 · after slice 5
- A34 · after slice 5
- A15 · after slice 5
- A24 · after slice 5
- A25 · after slice 5
- A36 · after slice 5
- A26 · after slice 5
- A21 · after slice 6
- A22 · after slice 6
- A27 · after slice 6
- A28 · after slice 7

## Notes

- The slices here follow who builds what; the nine rows in the Plan group the same issues by topic.
- T2 to T5 are built side by side in git worktrees under `.claude/worktrees/` and merged by hand; nothing is committed.
