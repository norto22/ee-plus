---
answers: app
answers_changed_at: 1798475429363
answers_changed_from: null
answers_changed_to: app
answers_changed_via: initial
answers_changed_by: claude-code
title: "EE+ 3.11.0: 99 open issues"
type: feature
ui: false
overrides: []
stage: implement
iterations: 0
gate: null
created: 1798475429353
startup_owner: 4a1d2b0ec36b6ba8
gate_mode: two-gates
layout: three
profile: full
status: approved
approved: true
review_digest: f7ffeaeb6a180c91b30acf9c702a2fac1a3c1e7e36c881fa3a17e58defb6dc6b
review_basis: 337ae6325d7147d88653136b6d33bdea2c1580aefafa48760efe199ef59fdaf7
branch: v3.11.0
base: 40512eb5a6e3067242a85781c9b3d39d845f0558
base_ref: main
---

# EE+ 3.11.0: 99 open issues

## Summary

You get EE+ 3.11.0 on the `v3.11.0` branch: 99 of the 133 open issues built and checked, including every audit finding, and the first real `EE Plus Setup.exe` made from your Steam copy. The other 34 are listed below with the reason each one waits.

**Size:** about 9 slices and 45 tasks
**Trust boundary:** router replies from the network, a downloaded update and its signature, administrator rights in Setup and the scripts, the game's own archive, the problem report people post in public.
**Risk:** no person plays a match and nothing runs on real Windows during the build — a fault that only shows there would reach you first; #98 and #99 stay open for exactly that.
**Integrations:** Pierre (Docker), Wine, GitHub (issues are read; downloads for the data build)

## Which issues

| Slice | What you get | Issues |
|---|---|---|
| 1. Network and match state | A bad router reply cannot crash the game; HUD and hotkey changes no longer break multiplayer; modes end with their match; the report carries no names, chat or addresses | #27–#33, #35–#51, #84, #87, #88 |
| 2. Safe install and uninstall | Stopping half-way loses nothing; a failed uninstall can be tried again | #54, #55, #61, #62, #67, #69, #72, #73, #77, #85, #100, #101 |
| 3. Rights and remembered choices | No file list can misuse administrator rights; Steam and GOG are kept apart; your screen size survives an update | #57–#60, #64–#66, #68, #71, #74, #76, #90, #94 |
| 4. Real Setup and Hotkeys | Interface data built from the Steam copy; the Hotkeys page works | #63, #78–#81, #86, #92 |
| 5. Graphics | Smooth scaling, brightness setting, recovery from a lost device, less stutter | #4–#11, #13–#24, #34, #89, #91, #93 |
| 6. Tests and shaders | Graphics, table and match code tested; shaders compiled in the build | #12, #25, #53, #96 |
| 7. Signed updates | Only a Setup signed with your key can start; the check stays off | #56, #70, #75, #95 |
| 8. Three match bugs | Next-age READY, cut-off chat lines, striped water | #127, #128, #129 |
| 9. Clean-up, last | The large functions split, repeated helpers shared | #26, #52, #82, #83, #97 |

### Left open

| Issues | Why |
|---|---|
| #98, #99 | Need a real Windows PC and people playing a match |
| #103 | Only you can write to the author of 4.0 |
| #104–#126, #130–#134 | Your own note in #103: ask for the 4.0 source before starting on the rest |
| #1 | Replaces the whole online system; needs its own Plan |
| #2, #3 | Change the rules for everyone in an online match, and where the limits sit in the game is not known yet; a first look in the exe did not settle it |

## Done means

Runs as: scripts in the build image on Pierre, with made-up game folders, and the Steam copy (read only) where a step says so.

### 1. No router reply can harm the game

Hostile and broken replies are refused, and ports get closed.

| Step | Action | Expected |
|---|---|---|
| A1 | `make test-c`: a reply with 12 `LOCATION:` lines, one naming another device, one sent a byte at a time, one with no answer | At most one address is taken, only the sender's own; the call ends within its limit; no old memory is read; an ordinary router's reply still works |
| A2 | `make test-c`: end hosting with ports open, then start again | The ports left in the small file are removed at the next start, also when only TCP or only UDP was opened |
| A29 | `make test-c`: a router description whose `URLBase` or `controlURL` names another address | Refused; nothing is sent there |

### 2. Multiplayer and game modes keep the right state

| Step | Action | Expected |
|---|---|---|
| A3 | `make test-c`: change the HUD files between the first sum and the launcher's end | The data-check amount is that of the new files |
| A4 | `make test-c`: match end, network game, failed hook | The mode is off after the match; "unknown" switches off every feature that changes the game |
| A5 | Start the Steam copy (`make game-smoke`), read the log | "game mode not watched (another game build)" is gone, and a new line says the single player, host and join hooks are in place; the same with `[Modes] Enabled=0` |
| A30 | `make test-c`: call the single player, host and join entries of a made-up table | Each one gives its own role |

### 3. The problem report has no personal data

| Step | Action | Expected |
|---|---|---|
| A6 | `make test-c`: a made-up log with addresses, player names, chat and window titles | None of them is in the report; the sentence about names is true |
| A31 | Same for the whole report: private values in the settings file, game path, session file and NeoEE's logs | None of them is in the report |

### 4. Install, break off, repeat, uninstall: same bytes back

| Step | Action | Expected |
|---|---|---|
| A7 | `make install-test`: install then uninstall on a made-up game folder | Every file of the game is byte for byte as before; nothing of EE+ is left |
| A8 | Same, with the copy failing half-way, then a second run and an uninstall | The player's own files come back unchanged |
| A9 | Same, with the uninstall failing | The uninstaller and the Apps entry stay; a second try works |
| A10 | Same, with a NeoEE exe replaced after install, and the Engineer turned on later | The newer exe stays, with EE+'s patches undone; no changed rules file is left |

### 5. Setup does not misuse administrator rights

| Step | Action | Expected |
|---|---|---|
| A11 | `make install-test`: lists edited to name `..\..\` paths and other files | Refused; nothing outside the game folder is touched |
| A32 | `make install-test`: a saved original changed after install, and a backup cut off while it was written | The changed one is not put back with administrator rights; the cut-off one is made again from the untouched game file |
| A33 | `make setup-check`: the real Setup in Wine, with a stand-in for PowerShell that runs the scripts in PowerShell 7 | Files, registry entries and the Apps entry are as listed; a script error keeps the uninstaller and the entry |
| A12 | `make setup-check` and `make lint` | PowerShell is started by its full path; a changed dgVoodoo2 zip is refused; the uninstaller stops in a folder that is not its own |
| A13 | `make setup-check`: damaged and 4,000-line Steam library lists | The game is found; the search ends within 10 seconds |

### 6. Each copy keeps its own choices

| Step | Action | Expected |
|---|---|---|
| A14 | `make setup-check` with a Steam and a GOG copy | Both are listed, in Setup and in the launcher; each can be installed, updated and removed without touching the other |
| A15 | Screen size changed in the launcher, then Setup again | The launcher's size is kept; The Art of Conquest's size is not written |

### 7. A real Setup exists, and Hotkeys works

| Step | Action | Expected |
|---|---|---|
| A16 | `make data` on Pierre with the Steam copy, then `make package setup` | `build/EE Plus Setup.exe` exists and holds every file in the package list; a missing menu background stops the build |
| A17 | Install that package on a copy of the Steam game, start it | The main menu shows EE+'s wide background; you see the picture at final review |
| A18 | `make test-c` and the launcher's Hotkeys page on the Steam copy | The button list is read from `data.ssa` and is the same as the Python unpacker's; the page lists the keys; save and reset work, and a button file that was already there is kept |
| A34 | `make test`: archives with a wrong directory, `..\\` in a name, and cut-off or oversized entries | Refused with a message; nothing is written outside the target folder |

### 8. The picture is smooth and survives trouble

| Step | Action | Expected |
|---|---|---|
| A19 | `make test-c`: window at 85%, and 1:1, with a brightness ramp set | Smooth sampling at 85%; brightness applied in both |
| A20 | `make test-c`: a lost device, 30 hidden frames, a larger resolution, out of video memory | The device is rebuilt or the player gets a plain message; the fast mode comes back; no memory is written out of bounds |
| A21 | `make bench`: minimap, cursor background and unit list, before and after | Each costs less than before; the numbers are in the final report |
| A22 | `make game-smoke` | The main menu is drawn in software and on the card, as in 3.10.0 apart from brightness |

### 9. Shaders and tests are part of the build

| Step | Action | Expected |
|---|---|---|
| A23 | `make shader-check`; then break one shader | Every shader compiles for each anti-aliasing level; the broken one stops the build |
| A35 | `make game-smoke`, and a search of the built DLL | The shaders in the DLL are used; no shader is compiled while the game runs |
| A24 | `make test`: `eedb.DB`, `squeeze_ui`, `scale_hud`, `scale_fonts`, settings writer, blit clipping | All pass; `make prove-checks` shows each new check can fail |

### 10. Only a Setup signed with your key can start

| Step | Action | Expected |
|---|---|---|
| A25 | `make test-c`: a good file, one changed byte, no signature, another key, an older version's signature | Only the first is accepted |
| A36 | `make test-c`: the file swapped after the check, a rightly signed older release, a settings file that still says `Check=1` | Setup is not started; no request goes out |
| A26 | `make test-c`: a 63-character release tag | No overflow; the name is cut off |

### 11. The three match bugs are gone

| Step | Action | Expected |
|---|---|---|
| A27 | `make test-c` on made-up match data | READY only with enough buildings; the chat text starts after the name; water effects fade out on black water |

This proves the logic, not the look in a match. #127–#129 are reported as "to confirm in a match" under #99.

### 12. The clean-up changes nothing

| Step | Action | Expected |
|---|---|---|
| A28 | `make check` and `make game-smoke` before and after slice 9 | Same results, same picture |

## Diagrams

### Order of the work

```mermaid
flowchart TD
  a["1 Network and match state"] --> c["6 Tests and shaders"]:::focal
  b["5 Graphics"] --> c
  d["2 Safe install"] --> e["3 Rights and choices"]
  e --> f["4 Real Setup and Hotkeys"]:::focal
  e --> g["7 Signed updates"]
  c --> h["8 Match bugs"]
  h --> i["9 Clean-up"]
  f --> i
  g --> i
```

## Approach

**Chosen:** fix by area, each fix with a test that fails without it, and do the big clean-up last.
**Gives:** one branch where every closed issue points at a check.
**Costs:** one large change to review; the byte-for-byte comparison with 3.10.0 ends, because behaviour now changes.

- **The old identity checks go.** `make verify-identical`, `make tree-check`'s comparison and `tests/legacy/` are removed, as `BUILDING.md` says to do at the first behaviour change.
- **EE+ reads the game's archive itself.** A small unpacker for `data.ssa` serves the data build and the Hotkeys page, so no outside program is needed.
- **The install list is written before each copy.** A backup that exists is never overwritten, and uninstall undoes the patches in the current exe.
- **Game reads happen once.** One shared walk of the unit list and one owner of the game's hooks replace the copies in each file.
- **Setup starts the launcher as the normal user.** Shortcuts go to all users, and the launcher sets each person's own values at first start.

## Decisions made for you

- **Signing key:** made during the build at `~/.config/eeplus/update-key.pem` on this PC, never in the repository. Back it up: without it, no later update can be signed.
- **Update check:** stays off. The repository is private, so players could not reach it anyway.
- **Brightness (#4):** the game's setting now works at 1:1, so the picture changes for people who set it. The changelog says so.
- **Real Setup:** stays in `build/` here and is not uploaded, because it holds pictures made from the game's own files.
- **Issues:** none is closed, and nothing is committed or pushed, until you say so.
- **If an issue does not work out:** it stays open and is named in the final report; the rest goes on.

## Decided with you

<!-- ql:decided-by-you -->
No question was asked. What the agent settled itself stands in its file.
<!-- /ql:decided-by-you -->

## Prerequisites

| # | Prerequisite | Met by | Status |
|---|---|---|---|
| P1 | Permission to run the agreed build | the user, at approval | granted · approved in the App, 2026-12-28 16:40 UTC |
| P2 | Pierre: a second image `eeplus-data`, containers `eeplus-*`, files only under `/mnt/user/appdata/eeplus-build/` | the user, at approval | at approval |
| P3 | Downloads for the data build: the DB Editor's layout files, four upscaling models, OpenCV, Playwright, dgVoodoo2 2.87.5 (for its hash) | the user, at approval | at approval |

## Reviews

<!-- ql:reviews -->
**Second opinion · Codex, GPT-6.3 Astra** · asked for 10 changes · 10 findings: 10 taken, 0 kept.
- A8–A11, installer contracts — Protect backup integrity as well as paths. · Taken: A32 added; backups get a hash in HKLM and narrower rights
- A9–A17, build order — Prove the NSIS-to-PowerShell installation path first. · Taken: A33 added, and slice 2 starts with that path
- A25–A26, signed updates — Test the complete launch decision, including replacement after verification and a valid older signed release. · Taken: A36 added; one launch decision, and the check is off at build time
- A1–A2, router trust boundary — Extend sender validation through `net.c:try_description`, which accepts separate `URLBase` and `controlURL` destinations. · Taken: A29 added, A1 and A2 extended
- A14–A15, copy identity — Define separate Steam and GOG identities across Setup, launcher and uninstall. · Taken: A14 extended; two identities in Contracts
- A4–A5, match state — Require positive evidence that single-player, host and join hooks work, including with Modes disabled. · Taken: A5 now needs a positive line, also with Modes off; A30 added
- A6, report privacy — Exercise the complete report with private values in settings, game paths, session data and NeoEE logs. · Taken: A31 added; the finished report is cleaned
- A18, archive reader — Add refusal checks for invalid directory ranges, unsafe extraction paths and malformed or oversized compressed entries. · Taken: A34 added, A18 extended
- A23, shader delivery — Require the renderer to consume the compiled shaders. · Taken: A35 added; the renderer no longer compiles shaders
- Agents plan, Pitfalls / A24 — Keep and extend `tools/ci/prove_checks.py`. · Taken: the pitfall is corrected: prove_checks.py stays and grows
<!-- /ql:reviews -->
