# Audit, modernise and rename to EE+ · the build

## Summary

<!-- ql:summary -->
9 of 9 tasks · 4 of 4 slices

Built 28 Dec, 23:12 to 00:26 · 1 h 14 min.
<!-- /ql:summary -->

## Slices

<!-- ql:slices live -->
| # | Slice | In plain words | Now |
|---|---|---|---|
| 1 | Every file has one place, and the programs are the same bytes as 3.10.0 | The newer files from the repository's root are in `src/`, the duplicates are gone, and one command builds the renderer and the launcher. | done |
| 2 | The product is EE+ everywhere, and it will not install over Re-Vision | Every text, file, folder, registry key and picture carries the new name. | done |
| 3 | One command tests, lints and packages it | The scripts run from any folder, the package is put together from an empty folder and compared with a list, and tests and linters guard the code from here on. | done |
| 4 | It runs in the real game, and the documents say what is true | The Steam game starts in Wine with the old and the new renderer and shows the same screen. | done |
<!-- /ql:slices -->

## Decided while building

<!-- ql:decisions -->
- The Plan · The Setup made from made-up test data has its own name (EE Plus Test Setup.exe); texture name eepl_ corrected in one more place.
- The Plan · The build server's login address is replaced by the words 'the build server' in the agent notes (agents/01-plan.md); nothing else changed.
<!-- /ql:decisions -->

## Known limits

<!-- ql:limits -->
None recorded.
<!-- /ql:limits -->

<!-- optional section here, only when there is content: "Program design" -->
