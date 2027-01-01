<p align="center"><img src="docs/images/hero.jpg" alt="A Bronze Age harbour with the new water and lighting" width="100%"></p>

<h1 align="center">EE+ 3.13.2</h1>

<p align="center"><b>A fan-made remaster of Empire Earth (2001)</b><br>
A new DirectX 11 renderer, the original interface made sharp for widescreen and 4K, and tools for your matches.</p>

EE+ is built on version 3.10.0 of [Empire Earth Re-Vision](docs/upstream/RELEASE_NOTES_4.0.md) by Muatasim Al Zadjali (MIT License). The [changelog](CHANGELOG.md) goes on to that project's version 4.0, but **the source of the versions after 3.10.0 is not in this repository**: what EE+ has of the same kind (the wiki, the new pages) was written again.

## What it is

EE+ keeps the original game and its rules. It changes how the game looks and feels on a modern PC.

The interface is the original one: every menu, panel and button is the game's own art, twice as sharp and laid out for wide screens, and the panels of a match still change with the ages. The menus are laid out anew with the same stone and parchment. The mouse moves the same distance on every screen, set by the game's own slider, and the camera looks down as steeply as it did in 2001.

| | |
|---|---|
| <img src="docs/images/renderer.jpg" width="440"> | **A new renderer.** DirectX 11 instead of DirectDraw, no wrapper needed. Sun shadows, ambient occlusion, per-pixel lighting, moving water with reflections, snow and rain that change the ground, wind in the trees, cloud shadows, fire light and anti-aliasing. The Art of Conquest gets it too, with the same menus, pages and match tools. |
| <img src="docs/images/match-info.png" width="440"> | **In a match.** The match time and what the next age needs, statistics, idle citizens, an army overview, attack alerts (Home to look), selection rings, army commands (Attack Move, Guard, Follow, Hold Fire), a tech tree on F11, one-click game speed, and F12 for the graphics settings. |
| <img src="docs/images/wiki.jpg" width="440"> | **The wiki.** Every unit, building, technology, hero and bonus from the game's own data: price, values, and what it is strong and weak against. From the main menu, or F1 in a match for what is selected. |
| <img src="docs/images/match-report.jpg" width="440"> | **The match report.** Every player's score, age and result when a match ends, with graphs of score, ages, military and economy over the whole match. |
| <img src="docs/images/online.jpg" width="440"> | **Online play.** EE+ installs on [NeoEE](https://www.neoee.net/)'s copy of the game as well. When you host, it asks your router to open the game's ports. Players with any screen or HUD size can play together. |
| <img src="docs/images/launcher.png" width="440"> | **The launcher.** Screen and HUD size, quality presets and a frame-rate limit before you play, and a problem report when something goes wrong. |

Menus, HUD and text are made for 1920×1080, 2560×1440, 3440×1440 and 3840×2160. **Game modes** for single-player random maps: Standard, Fast Start, Nomad and Regicide, with smarter computer players that fight each other as well as you. The German campaign's **Engineer** is chosen for each single-player match, and larger limits (2000 units, 10 citizens on one resource) can be turned on.

## Install

There is no ready-made download of EE+ yet: [BUILDING.md](BUILDING.md) explains how to make `EE Plus Setup.exe`.

1. Have **Empire Earth Gold Edition** installed, from Steam or GOG. EE+ does not include any of the game's files.
2. If **Empire Earth Re-Vision** is installed, uninstall it first. Setup stops when it finds it, before it changes anything.
3. Run **`EE Plus Setup.exe`**. It finds your game, asks for your screen and HUD size, and installs.
4. Start **EE Plus** from the desktop. The launcher opens first: pick your settings and press Play.

Setup backs up the game's files it replaces in the `EEPlus-backup` folder, and uninstalling puts them back. Close the game and the launcher first. To remove EE+: *Windows Settings › Apps › EE+ › Uninstall*.

## Problems?

**Your antivirus removed the launcher or stopped Setup?** EE+ has no paid signature, so an antivirus can take it for something bad. Leave the antivirus on. Get the newest Setup from this repository's [releases](../../releases) only, and run it again: it brings back what is missing, and keeps your settings and saved games. If it happens again, open an [issue](../../issues) with the name the antivirus gives (*Windows Security › Virus & threat protection › Protection history*), and report the file to Microsoft as a [false alarm](https://www.microsoft.com/wdsi/filesubmission).

**Report a problem** (top right of the launcher) saves a report on your Desktop; names, internet addresses and chat are taken out. Open an [issue](../../issues) and attach it, or `eeplus_renderer.log` from the game folder. Most features can be turned off in `eeplus_renderer.ini`; each one is explained there.

If the router refuses to open the ports, forward **TCP and UDP 33334–33336** to your PC.

## The source

| | |
|---|---|
| [BUILDING.md](BUILDING.md) | What is where, how to build it, and the checks (`make check`) |
| [docs/AUDIT.md](docs/AUDIT.md) | What an audit of version 3.10.0 found; 3.11.0 worked through it |
| [CHANGELOG.md](CHANGELOG.md) | Every version |

## Credits

- Muatasim Al Zadjali: Empire Earth Re-Vision, the project EE+ comes from
- [NeoEE](https://www.neoee.net/) and the Empire Earth Reborn team for keeping online play alive
- EE-modders: *Empire Earth DB Editor* (MarcoForlini, zocker_160) and *Empire Earth Studio II* (file formats)
- j-frei: *EmpireEarthZoomChanger* (camera constants)
- Mark Adler: `blast.c` from zlib (reads the game's archive), zlib license
- Dege: *dgVoodoo2* (optional fallback renderer, downloaded from its official release, not bundled)

## Disclaimer

EE+ is a free fan project. It is not affiliated with or endorsed by Sierra, Activision, Stainless Steel Studios, Rhino, Valve or GOG. *Empire Earth* is a trademark of its owners. You need your own copy of the game: no original game files are included. Setup contains modified and upscaled artwork and data based on the game's.

The source code is released under the [MIT License](LICENSE).
