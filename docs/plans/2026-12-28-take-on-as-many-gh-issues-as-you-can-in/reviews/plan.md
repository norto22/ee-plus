# Plan review by Codex (gpt-6.3-astra · high)

REVISE: 10 items

1. **A8–A11, installer contracts** — Protect backup integrity as well as paths. Both `eeplus_install.ps1` and `launcher.c:grant_write` grant broad write access. Test interrupted backup creation and tampered backups before allowing elevated restoration.
   Answer: Taken · A32 added; backups get a hash in HKLM and narrower rights
2. **A9–A17, build order** — Prove the NSIS-to-PowerShell installation path first. `setup_check.py` runs Linux PowerShell separately and exercises only refusal or `/CHECK` in Wine. Establish how actual installation, registry changes and uninstall failures will be tested.
   Answer: Taken · A33 added, and slice 2 starts with that path
3. **A25–A26, signed updates** — Test the complete launch decision, including replacement after verification and a valid older signed release. `update.inc` launches by temporary pathname later. Also verify upgrades stay offline despite the existing `Check=1` setting.
   Answer: Taken · A36 added; one launch decision, and the check is off at build time
4. **A1–A2, router trust boundary** — Extend sender validation through `net.c:try_description`, which accepts separate `URLBase` and `controlURL` destinations. Test valid discovery, redirected destinations and cleanup after partial TCP/UDP success.
   Answer: Taken · A29 added, A1 and A2 extended
5. **A14–A15, copy identity** — Define separate Steam and GOG identities across Setup, launcher and uninstall. `setup.nsi` shares an Apps key and `launcher.c:cp_offer` discards the second copy. Verify independent selection, upgrades and removal.
   Answer: Taken · A14 extended; two identities in Contracts
6. **A4–A5, match state** — Require positive evidence that single-player, host and join hooks work, including with Modes disabled. Removing the warning alone passes A5 even if `net.c:hook_mode` never runs.
   Answer: Taken · A5 now needs a positive line, also with Modes off; A30 added
7. **A6, report privacy** — Exercise the complete report with private values in settings, game paths, session data and NeoEE logs. `report.inc:make_report` includes all four independently of the renderer log.
   Answer: Taken · A31 added; the finished report is cleaned
8. **A18, archive reader** — Add refusal checks for invalid directory ranges, unsafe extraction paths and malformed or oversized compressed entries. Verify Hotkeys can save and reset while preserving an existing loose button file.
   Answer: Taken · A34 added, A18 extended
9. **A23, shader delivery** — Require the renderer to consume the compiled shaders. The proposed compilation check can pass while `d3d_device.c:soft_shader` and `post.c:init_shaders` still compile during gameplay, leaving #25 unresolved.
   Answer: Taken · A35 added; the renderer no longer compiles shaders
10. **Agents plan, Pitfalls / A24** — Keep and extend `tools/ci/prove_checks.py`. Its nine existing cases exercise independent checks, and deleting it contradicts A24 and the retained `make prove-checks` target.
   Answer: Taken · the pitfall is corrected: prove_checks.py stays and grows
