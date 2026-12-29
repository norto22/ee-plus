# Audit of EE+ 3.10.0

All the source in this repository was read on 28 December 2026: about 22,000 lines. The code is that of Empire Earth Re-Vision 3.10.0 with new names, so these findings were there before EE+. **Version 3.11.0 worked through all of them**; [CHANGELOG.md](../CHANGELOG.md) says what changed. The texts and line numbers below are those of 3.10.0 and stay as they were written. Defects found in the parts that are new in EE+ (the stop on a Re-Vision install, the Steam search, the build and check scripts) were fixed at once and are not listed.

**80 findings: 3 high, 32 medium, 45 low.** High: can crash, lose data or be attacked in normal use. "Confirmed by reading" means the path was followed in the code; "needs a run" means one link in it was not seen happening. Effort: S is up to half a day, M a few days, L more.

The Steam copy: its `Empire Earth.exe` holds the bytes the code expects at every address that was compared, including the 13 the installer patches.

## What to do next

The order the work was planned in for 3.11.0.

| # | Task | Findings | Why | Size |
|---|---|---|---|---|
| 1 | Stop a bad router reply from overwriting memory, and tidy the rest of the router code | F24, F38, F39, F40, F41 | Anyone on the same network can crash the game while you host. One extra check closes it. | S |
| 2 | Make install and uninstall safe to interrupt and repeat | F51, F52, F58, F59, F66, F64 | A broken-off install can lose the player's own files; a failed uninstall cannot be tried again. | M |
| 3 | Build the interface data once from the Steam copy, and make the first real Setup | F76, F77, F78, F75 | Until then nobody can install EE+. | M |
| 4 | Fix the start-up order and the match state that break multiplayer | F25, F26, F28, F27 | Changing the HUD size in the launcher can shut a player out of online games until the next start. | M |
| 5 | Take addresses, names and chat out of the problem report | F30 | People post these reports in public, and the report says it has no names. | S |
| 6 | Smooth scaling and the game's brightness setting | F1 | One line. Affects everyone in a window or at a scaled resolution. | S |
| 7 | Close the administrator-rights gaps | F54, F55, F57, F63, F56 | Before the first public release. | M |
| 8 | Remove the stutter: cursor background, minimap filter, unit list | F3, F4, F31 | Measured or traced waits on every frame or eight times a second. | M |
| 9 | Make the Hotkeys page work | F60 | It needs the game's button list, which can be taken from the player's own data. | M |
| 10 | Survive a lost graphics device and hidden windows | F2, F7, F8, F5, F6 | Frozen or black picture today; two possible memory errors. | L |
| 11 | Remember each copy's choices in one place, with Steam and GOG apart | F65, F61, F62, F73 | An update forgets the screen size chosen in the launcher. | M |
| 12 | Signed updates | F53, F67, F72 | Needed before the update check is switched on. | M |
| 13 | Tests for the graphics, table and match code, and shaders compiled at build time | F9, F22, F50, F75 | The safety net for everything below. | M |
| 14 | Split the two largest files, and share the repeated helpers | F23, F49, F79, F80 | After the tests exist. | L |

The findings not named here are small and can go along with the task that touches their file.

## Renderer: graphics

### F1 The final picture is scaled without smoothing, and gamma is skipped at 1:1

**Medium** · effort S · confirmed by reading (how strong the game's gamma ramp is needs a run)

`src/renderer/dd_main.c:551`, `src/renderer/d3d_device.c:1879`, `src/renderer/d3d_device.c:1892`, `src/renderer/d3d11_backend.h:341`

`quad_draw` takes a set of flags: 1 = smooth sampling, 2 = apply gamma, 4 = blend. The present call passes `linear ? 2 : 0`, treating them as one choice. Two things follow:
  - When the picture has to be scaled by a fraction (window mode at 85%, or a game resolution that does not divide the screen), it is sampled with "nearest pixel" although the code decided on smooth. Text and thin lines lose or double rows.
  - When the scale is a whole number, including the common case of game resolution = screen resolution, the flag is 0 and the game's gamma ramp is never applied. A brightness setting in the game that uses the ramp then does nothing, and the HUD parts that pre-compensate with `gamma_inverse` (`src/renderer/dd_main.c:1841`) are drawn in slightly wrong colours.

**Fix:** Pass `2 | (linear ? 1 : 0)`, name the flags with an enum, and correct the header, which still calls the parameter `linear`. This changes the look for anyone with a gamma ramp set, so mention it in the changelog.

### F2 A lost graphics device is never recovered

**Medium** · effort L · confirmed by reading

`src/renderer/dd_main.c:559` to `src/renderer/dd_main.c:563`, `src/renderer/dd_main.c:181` to `src/renderer/dd_main.c:184`

When Windows resets the graphics card (driver update, driver hang, laptop switching cards), `Present` fails. The code logs the error once and carries on. Nothing asks for the removal reason, rebuilds the device or tells the player, and `backend_init` refuses to run twice. The game keeps running with a frozen or black picture until it is closed.

**Fix:** First step, detect the "device removed" codes, log the reason and show a plain message so the player can save or quit. Later, rebuild the device: every texture already has a system-memory copy, so a rebuild is feasible.

### F3 Restoring the picture under the cursor makes the CPU wait for the graphics card

**Medium** · effort S · confirmed by reading; how often the game does it needs a run

`src/renderer/dd_main.c:1382`, `src/renderer/dd_main.c:1227` to `src/renderer/dd_main.c:1245`, `src/renderer/dd_main.c:1260`, `src/renderer/dd_main.c:1361` to `src/renderer/dd_main.c:1373`

Saving a piece of the screen into an off-screen surface is done quickly on the card (`gpu_newer = 1`). When that surface is drawn back to the screen, `s_Blt` first calls `plain_pull`, which creates a new staging texture, copies, and maps it for reading. That blocks until the card has finished all queued work, under the backend lock, so the other game thread waits too. The result is not needed: `plain_srv` can already use the card's copy directly.

**Fix:** Skip `plain_pull(s)` when the target is the front or back buffer and no colour key is used. Also keep one staging texture instead of creating one per call. Measure with the existing debug timers.

### F4 The sharper minimap costs about 5 + 7 ms of CPU, eight times a second

**Medium** · effort M · the cost was measured outside the game; the visible stutter is plausible, needs a run

`src/renderer/dd_main.c:709`, `src/renderer/dd_main.c:715`, `src/renderer/dd_main.c:765` to `src/renderer/dd_main.c:789`

The 64 and 128 pixel minimap textures are each enlarged to 512 x 512 in plain C on the drawing thread. The filter code, copied out and compiled with `-O2`, took 5.3 ms (64) and 7.4 ms (128) per update on an i7-7700. That was a 64-bit test build using old-style x87 maths, close to but not the same as the shipped 32-bit build. Both updates can fall in the same frame, which is longer than a whole frame at 144 Hz.

**Fix:** Do the filter in a small pixel shader (upload the original texture, draw it into a 512 x 512 target). Cheaper stop-gap: update the two textures in different frames and skip the update when the source has not changed.

### F5 Shadow casters keep texture pointers without holding a reference

**Medium** · effort S · plausible, needs a run

`src/renderer/d3d_device.c:1845`, `src/renderer/d3d_device.c:1853`, `src/renderer/shadow.c:379`, `src/renderer/shadow.c:547`, `src/renderer/dd_main.c:686`, `src/renderer/dd_main.c:908`

Each unit, building and tree draw stores its texture view for the shadow pass later in the frame. If the game frees that texture, or changes it so that it is created again, between the draw and the shadow pass, the stored pointer is dead and `PSSetShaderResources` uses freed memory. `EndScene` and `Present` both run the pass, so the window is only the 3D part of one scene, and only cut-out textures (trees, fences) use the pointer.

**Fix:** `AddRef` the view when recording a caster and release it in `shadow_frame_end`.

### F6 Changing the resolution can leave the front buffer's memory too small

**Medium** · effort S · plausible, needs a run

`src/renderer/dd_main.c:2189` to `src/renderer/dd_main.c:2197`, `src/renderer/dd_main.c:674`, `src/renderer/dd_main.c:974`, `src/renderer/dd_main.c:1385`

`SetDisplayMode` updates the size and pitch of the existing primary surface but frees only the back buffer's memory. The primary gets its own memory when it is copied on the slow path (a blit from it that is scaled, colour-keyed or partly off screen, such as saving under a cursor at the screen edge). If the game then switches to a larger mode without recreating the surfaces, `surf_alloc` keeps the old block, and the next slow-path copy writes past its end.

**Fix:** Free and clear `p->mem` in the same place as `b->mem`.

### F7 After about 30 hidden frames the game drops to the slower presentation model for good

**Medium** · effort S · confirmed by reading; which everyday actions trigger it needs a run

`src/renderer/dd_main.c:564` to `src/renderer/dd_main.c:582`, `src/renderer/dd_main.c:402`

When Windows reports 30 frames in a row as "occluded", `g_no_flip` is set and the swap chain is rebuilt in the old blit model until the game is restarted. The rule was added for add-on windows lying over the game. It only excludes a minimised window, so it can also fire when the player switches to another full-size window or locks the PC. From then on the smooth, low-delay frame pacing from 3.8 is gone.

**Fix:** Count hidden frames only while the game's window is in the foreground, and try the flip model again when the window becomes active.

### F8 The cursor thread can create the swap chain while holding the lock (possible freeze)

**Medium** · effort M · plausible, needs a run

`src/renderer/dd_main.c:1393`, `src/renderer/dd_main.c:589` to `src/renderer/dd_main.c:594`, `src/renderer/dd_main.c:382`, `src/renderer/dd_main.c:418`, `src/renderer/dd_main.c:1311`

When the game's cursor thread draws the cursor, `show_front` runs inside the backend lock. If no swap chain exists yet (before the first frame, or just after F7 dropped it) or the window size changed, that thread creates or resizes it. Windows may need the window's own thread to answer messages during these calls. If that thread is waiting for the same lock at that moment, neither can continue. The project already carries a freeze detector (`diag.c`) for unexplained freezes.

**Fix:** Let only the thread that owns the window create or resize the swap chain. `show_front` should do nothing when there is no swap chain of the right size.

### F9 No test covers the graphics code

**Medium** · effort M · confirmed by reading

`tests/c/test_launcher.c:1`, `tests/c/test_net.c:1` (the only C tests); untested code such as `src/renderer/dd_main.c:122`, `src/renderer/dd_main.c:1170`, `src/renderer/d3d_device.c:1062`, `src/renderer/text.c:147`

About 7,700 lines have no automatic check. F1 is the kind of slip a small test catches. The shaders are strings compiled on the player's PC, and most shader failures only write a log line and switch a feature off.

**Fix:** Test the parts that need no graphics card (pixel format conversion, vertex layouts, blit clipping, epoch detection, letterbox rectangle and flags), and compile every shader, for each anti-aliasing level, during the build.

### F10 The vertex shader can keep another draw's colour settings

**Low** · effort S · confirmed by reading; a visible effect needs a run

`src/renderer/d3d_device.c:1049` to `src/renderer/d3d_device.c:1055`

`last_fvf` is only updated in the "nothing changed" branch. Draw layout A, change a state and draw layout B, then draw A with no state change: the code thinks A is still loaded and uses B's settings, so A's vertex colours can be ignored or wrongly used.

**Fix:** Store the layout inside `update_vs`, next to `last_rhw`.

### F11 Too much work for every draw call

**Low** · effort M · confirmed by reading; the gain needs measuring

`src/renderer/d3d_device.c:1056`, `src/renderer/d3d_device.c:932`, `src/renderer/d3d_device.c:2345` to `src/renderer/d3d_device.c:2348`, `src/renderer/d3d_device.c:452`, `src/renderer/d3d_device.c:1724`

The pixel shader settings are rebuilt and uploaded for every draw (`ps_dirty` is set in several places but never read). Any render state change, even one only the pixel side uses, re-uploads the 1,440-byte vertex block. Five linear searches find the state objects, and every vertex is converted and copied again each frame, also from vertex buffers that did not change.

**Fix:** Upload only when the block differs from the last one (a `memcmp` is enough), and set `vs_dirty` only for the states `update_vs` reads. Consider caching static vertex buffers after measuring.

### F12 The text atlas can scramble text for one frame when it fills up

**Low** · effort S · confirmed by reading

`src/renderer/text.c:188`, `src/renderer/text.c:202` to `src/renderer/text.c:206`, `src/renderer/text.c:153`, `src/renderer/text.c:420`

When the atlas or its table is full, it restarts at once. Text already queued in this session has not been drawn yet, so its quads now point at places being overwritten. Strings whose key is longer than 512 bytes are never cached and use new atlas space every frame, which fills it much faster if the game draws any.

**Fix:** Call `text_flush()` before `cache_reset()`, and draw very long strings in pieces.

### F13 The age is recognised only from English text

**Low** · effort M · confirmed by reading

`src/renderer/post.c:478` to `src/renderer/post.c:491`

`g_epoch` is set by searching the top bar for words like "Bronze" and "Age". With a Language.dll in another language it stays 0: no colour per age, no top-bar match time, and the other features that read `g_epoch` have no age either.

**Fix:** Read the player's age from game memory, or compare with the names in the loaded Language.dll.

### F14 Colour-keyed objects would cast solid shadows

**Low** · effort S · confirmed by reading; needs a run to see whether the game has such objects

`src/renderer/d3d_device.c:1852`, `src/renderer/dd_main.c:900` to `src/renderer/dd_main.c:966`, `src/renderer/dd_main.c:1270`

The shadow code checks `t->keyed` to cut out transparent pixels, but `surf_upload` never sets it for textures; only off-screen surfaces get it. The check never fires.

**Fix:** Test `t->has_ckey` instead.

### F15 The HUD protection table is never cleared

**Low** · effort S · confirmed by reading

`src/renderer/d3d_device.c:1356` to `src/renderer/d3d_device.c:1367`, `src/renderer/d3d_device.c:1453`

It has 4 slots, one per rectangle the game protects (two per resolution). After a third resolution in one session no slot is free, and the 3D view can again draw over the wider unit panel.

**Fix:** Clear `g_zprot` when the game resolution changes.

### F16 CPU blits do not check their rectangles

**Low** · effort S · plausible, needs a run

`src/renderer/dd_main.c:1182`, `src/renderer/dd_main.c:1186`, `src/renderer/dd_main.c:1192`

`cpu_blit` reads a whole row from the source and target even if the rectangle starts left of the surface or ends beyond it, so it reads outside the block. A target rectangle partly outside is then not drawn at all. Real DirectDraw refuses such rectangles, so a well-behaved caller avoids this, but nothing here enforces it.

**Fix:** Clip both rectangles at the start of `cpu_blit`, adjusting the source to match.

### F17 Failed render targets lead to calls with empty pointers

**Low** · effort S · plausible, needs a run

`src/renderer/dd_main.c:260`, `src/renderer/dd_main.c:1966`, `src/renderer/d3d_device.c:2209`, `src/renderer/d3d_device.c:2227`, `src/renderer/dd_main.c:380` to `src/renderer/dd_main.c:383`, `src/renderer/dd_main.c:536`

If the game's targets cannot be made (out of video memory), `CreateSurface` ignores the failure and `Clear` later passes NULL views to Direct3D. In the same way, after a failed swap chain resize, a window that goes back to its old size makes `ensure_swapchain` report success with no target view.

**Fix:** Return an error from `CreateSurface`, check `G.rtv` / `G.dsv` in `v_Clear`, and require `G.sc_rtv` before `ensure_swapchain` returns 1.

### F18 Subclassing a second window breaks the first one

**Low** · effort S · plausible, needs a run (the log lists every window under "cooperative level")

`src/renderer/dd_main.c:336` to `src/renderer/dd_main.c:340`, `src/renderer/dd_main.c:353` to `src/renderer/dd_main.c:356`, `src/renderer/dd_main.c:328`

Only one old window procedure is remembered. If the game goes full screen on window A, then B, then A again, `sub_proc` is stored as its own "old" procedure and calls itself until the stack runs out.

**Fix:** Keep the old procedure per window (a window property), and never store `sub_proc` itself.

### F19 Released DirectDraw objects are still used by their surfaces

**Low** · effort S · plausible, needs a run

`src/renderer/dd_main.c:1082`, `src/renderer/dd_main.c:1917` to `src/renderer/dd_main.c:1928`, `src/renderer/dd_main.c:662`

Surfaces keep a plain pointer to the DirectDraw object without a reference. If the game releases DirectDraw first and surfaces later (real DirectDraw 7 allows that), the last surface release reads, and possibly writes, freed memory. This would show at exit or when switching renderer.

**Fix:** Let each root surface hold a reference on its `DDraw`.

### F20 State blocks keep textures without a reference

**Low** · effort S · plausible; the game may never use state blocks (the debug log says "call Device::BeginStateBlock" if it does)

`src/renderer/d3d_device.c:2413`, `src/renderer/d3d_device.c:2606`, `src/renderer/d3d_device.c:2396`

A texture released after it was captured is used again when the block is applied.

**Fix:** Add a reference when storing a texture in a block and release it when the block is replaced or deleted.

### F21 Memory problems are not handled, and some retry every frame

**Low** · effort M · confirmed by reading; only matters when memory is short

`src/renderer/dd_main.c:657`, `src/renderer/dd_main.c:1653`, `src/renderer/d3d_device.c:2439`, `src/renderer/d3d_device.c:2491`, `src/renderer/d3d_device.c:2844`, `src/renderer/text.c:193`, `src/renderer/text.c:242`, `src/renderer/post.c:473`, `src/renderer/shadow.c:249`, `src/renderer/dd_main.c:915`

Several allocations are used without a check, so running out of address space (this is a 32-bit process that also keeps a copy of every texture) becomes a crash. When video memory runs out, the glow targets, shadow map and textures are tried again on every frame or draw, and each try writes a log line, which opens and closes the log file.

**Fix:** Return `DDERR_OUTOFMEMORY` from the create calls, and after a failed target switch the feature off until the next settings or resolution change.

### F22 Shaders are compiled in the middle of the game

**Low** · effort M · confirmed by reading; the length of the hitch needs a run

`src/renderer/d3d_device.c:951` to `src/renderer/d3d_device.c:968`, `src/renderer/d3d_device.c:1027`, `src/renderer/post.c:426` to `src/renderer/post.c:443`, `src/renderer/post.c:588`, `src/renderer/d3d_device.c:345`

The soft-smoke shader is compiled when the first smoke sprite is drawn, and the five world-look shaders in the first 3D frame, both at the highest optimisation level and under the backend lock. All shaders are compiled again at every start.

**Fix:** Ship shaders compiled at build time (this also gives the shader check in F9), or compile everything at start-up and keep the result on disk.

### F23 Very large functions with debug code mixed in

**Low** · effort L · confirmed by reading

`src/renderer/d3d_device.c:1571` (`draw_`, about 295 lines), `src/renderer/post.c:557` (`post_apply`, about 250 lines), `src/renderer/shadow.c:439` (`resolve`, about 185 lines), `src/renderer/dd_main.c:222` to `src/renderer/dd_main.c:239`, `src/renderer/post.c:560` to `src/renderer/post.c:564`
- What goes wrong:
  - More than a third of `draw_` is trace and dump code. The same matrix and bounding-box loop appears there several times and again in `screen_box`.
  - `dd_main.c` declares functions of other files inside its own functions with `extern`, so the compiler cannot notice when a signature changes.
  - Game knowledge (exact HUD colours, epoch names, exe addresses for the minimap at `src/renderer/dd_main.c:2008`) is spread through the drawing code.
  - Even in normal play the code looks for an `eeplus_reload` file on disk every 24 frames with a 3D view



**Fix:** Move tracing into its own file behind one check, put the shared declarations in headers, and split out the dialog restyling, HUD protection, selection rings and minimap.

## Renderer: in the match and online

### F24 A bad router reply can overwrite memory while you host

**High** · effort S · overflow confirmed; running code plausible

`src/renderer/net.c:660`, `src/renderer/net.c:669`, `src/renderer/net.c:687`

When you host, EE+ asks the local network for a router and stores the addresses it gets in a list of 8 (`locs[8][256]`, on the stack). "Fewer than 8" is tested once per reply packet (line 669), but one packet can hold many `LOCATION:` lines, and line 687 stores every one. The ninth is written past the end of the list.

When: any device on the same network can answer this question, and the sender is not checked. It happens during normal hosting, because `AutoOpenPort=1` is the default. An ordinary router sends one line, so it needs a hostile or broken device. The result is a crash of the game, and possibly running the sender's code: up to about 1.8 KB of chosen text can be written past the list, the build has no stack protection option (`Makefile:49`), and the Steam exe is marked for neither DEP nor ASLR.

Proof: lines 678-690, copied unchanged into a small native test program, wrote past the array (AddressSanitizer: stack-buffer-overflow) with a 283-byte reply holding 12 `LOCATION:` lines. Running code this way was not tried.

**Fix:** Add `nl < 8` to the test on line 687, and take one LOCATION per reply. Move the parser into its own function with a test. Consider `-fstack-protector-strong`.

### F25 Changing the HUD size or hotkeys in the launcher can break multiplayer until the next start

**Medium** · effort S · order confirmed; that the game adds up the files after this point is taken from the code's own comment

`src/renderer/eeplus_renderer.c:526`, `src/renderer/eeplus_renderer.c:528`, `src/renderer/net.c:965-980`, `src/launcher/launcher.c:985`, `src/launcher/launcher.c:1561-1564`, `src/launcher/hotkeys.inc:191`

The game adds up its data files into a number that all players must share. EE+ works out how much its own menu files add (`net_early`), then opens the launcher. If the launcher now copies another set of `dbui*.dat` files or writes `dbButtons.dat`, the game adds up the new files while EE+ takes off the amount for the old ones. The later correction does not repair it, because it trusts the first value (`src/renderer/net.c:993`, `src/renderer/net.c:999`).

When: the game is started directly (for example Steam's own Play button), the launcher opens from the game, and the player changes the HUD size or hotkeys and presses Play. Only a new screen size or the Engineer setting restarts the game. Players then see a "you need version ..." refusal.

**Fix:** Call `net_early` after `run_launcher`, or work the amount out again there.

### F26 A game mode stays switched on after its match

**Medium** · effort S · plausible, needs a run

`src/renderer/gamemodes.c:517`, `src/renderer/gamemodes.c:523`, `src/renderer/gamemodes.c:207`, `src/renderer/gamemodes.c:220-238`, `src/renderer/gamemodes.c:21-32`

The mode is set at Start and cleared only when a game setup screen opens. The end of a match clears the kings, not the mode.

When: play Regicide, then start a campaign, scenario or early saved game in the same session. A hero found in the first 15-20 seconds is taken for a king; when he dies, that player is put out or you resign. The file redirect also has no network check. EE+'s own changelog says the "single player" event does not fire on every way into a game (`CHANGELOG.md:1680-1684`).

**Fix:** Clear the mode when the match ends and when a network game is seen; arm it only for the match just started.

### F27 "Not known" is treated as single player by features that change the game

**Medium** · effort M · design confirmed; no real case found, needs a run

`src/renderer/net.c:337-359`, `src/renderer/net.c:226-232`, `src/renderer/net.c:509-514`, `src/renderer/computer.c:301`, `src/renderer/computer.c:408-409`, `src/renderer/computer.c:336-348`, `src/renderer/gamemodes.c:214`

`net_role()` answers 0 for single player and also when it did not see the network connections. A failed hook is only a number in the log, and the table drops connections after 64. On 0, EE+ moves resources between players, sends a flare and resigns computer players on this PC only.

When: a network game that EE+ fails to recognise. This PC then differs from the others and the match goes out of sync.

**Fix:** Add an "unknown" answer and allow these features only when single player is positively known.

### F28 The single player / host / join watch never works, and the log blames the exe

**Medium** · effort S · confirmed, and seen in a run of the Steam copy

`src/renderer/gamemodes.c:542-544`, `src/renderer/eeplus_renderer.c:527`, `src/renderer/net.c:317-319`, `src/renderer/net.c:353`

Gamemodes.c replaces three entries in the game's tables at start-up. net.c later expects the original values there, does not find them, writes "game mode not watched (another game build)" and gives up.

When: every start with `[Modes] Enabled=1`, the default. The host/join fallback in `net_role()` never works, which makes F27 more likely. The message is wrong and will mislead anyone checking the Steam copy.

**Fix:** One owner for these hooks; gamemodes.c tells net.c the mode.

### F29 Router ports can stay open after the game is closed

**Medium** · effort M · confirmed

`src/renderer/net.c:847`, `src/renderer/net.c:852`, `src/renderer/net.c:786`, `src/renderer/net.c:12-13`, `src/renderer/eeplus_renderer.c:700`

Ports are closed by a background thread about 8 seconds after hosting ends. Closing the game stops that thread first, and the exit code does not close ports.

When: you quit the game while hosting or just after. Normally the router drops the rule within an hour. Routers that only accept permanent rules (error 725) keep it for good, although the comment promises an hour at most.

**Fix:** Write the open ports to a small file and remove them at the next start; also try on a normal exit.

### F30 The problem report says it has no names, but can carry names, chat and internet addresses

**Medium** · effort S · confirmed

`src/launcher/report.inc:162-163`, `src/launcher/report.inc:201`, `src/renderer/net.c:282`, `src/renderer/net.c:60`, `src/renderer/net.c:802`, `src/renderer/net.c:779`, `src/renderer/graphs.c:271`, `src/renderer/computer.c:425`, `src/renderer/diag.c:104`, `src/renderer/diag.c:135`, `src/launcher/report.inc:101`, `src/launcher/report.inc:172`

The log keeps the addresses of hosts you connect to, your own internet address, your home network address, player names, your chat text in games with computer players, and names of other programs in front of the game. The report adds the last 500 log lines and removes only the Windows user name and PC name. It then tells the user "It has no names from this PC".

When: any report made after an online game and posted in public.

**Fix:** Hide addresses, names and chat when the report is made, and correct the sentence.

### F31 The unit list is walked several times per picture, with system calls for every unit

**Medium** · effort M · code path confirmed; the cost in 3.10 needs a run

`src/renderer/matchinfo.c:70-76`, `src/renderer/matchinfo.c:102-117`, `src/renderer/matchinfo.c:720`, `src/renderer/matchinfo.c:1023`, `src/renderer/matchinfo.c:1591`, `src/renderer/matchinfo.c:670-682`, `src/renderer/d3d_device.c:1499`, `src/renderer/matchinfo.c:238-244`

Counting idle citizens runs twice per frame and finding selected units once more. Each unit costs 2 to 6 `VirtualQuery` system calls.

When: large matches; hundreds of units mean thousands of system calls per frame. The original author later made this same change: once per frame, idle count four times a second, memory checks remembered (`CHANGELOG.md:1352-1355`). A user's log there showed 100-120 frames/s with 3.13 and 20-40 with 3.15-3.17, so 3.10 itself may still feel fine on a fast PC.

**Fix:** One shared walk 4 to 10 times a second, and remember checked memory regions briefly.

### F32 On-screen notices may stop after the multiplayer room closes

**Medium** · effort S · plausible, needs a run

`src/renderer/net.c:160`, `src/renderer/net.c:174-178`

The notice window is created once and belongs to whichever game window is in front. The room is a window of its own. When Windows destroys the room, it also destroys windows that belong to it. EE+ keeps the dead handle and never makes a new one.

When: the first notice of the session ("Hosting: ...") appears in the room. Later notices, such as game speed or attacks, would not show.

**Fix:** Give the window no owner, or check `IsWindow(w)` and create it again.

### F33 The mode list uses the wrong mouse position

**Low** · effort S · confirmed

`src/renderer/gamemodes.c:490`, `src/renderer/gamemodes.c:504`

The hit test moves to Windows' pointer, but the row still comes from the game's cursor, so the wrong mode is picked when the two differ. Use `p.y`.

### F34 "Our Capitol has fallen" is sometimes not said

**Low** · effort S · confirmed

`src/renderer/computer.c:270`, `src/renderer/computer.c:273`

The old value is overwritten before it is compared, so the line is dropped if that player spoke recently. Compare first.

### F35 "Not this game build" can stick

**Low** · effort S · plausible

`src/renderer/computer.c:62-79`, `src/renderer/computer.c:101`

If the table is checked before the game has filled it, the feature stays off for the session. Check `loaded()` first.

### F36 The settings file is rewritten in place

**Low** · effort S · confirmed

`src/renderer/panel.c:329-346`, `src/renderer/panel.c:423`, `src/renderer/panel.c:489`

A crash during the write, or a failed read, loses the other settings; memory allocation is not checked. Any panel change also replaces custom shadow values. Write a temporary file, then rename.

### F37 No size check when "Epoch" becomes "Age"

**Low** · effort S · confirmed

`src/renderer/lang.c:66`, `src/renderer/lang.c:76-81`

A text block over 32 KB in an unusual Language.dll overflows a fixed buffer. Skip such blocks.

### F38 Any device's router address is trusted

**Low** · effort S · confirmed

`src/renderer/net.c:682-697`

The PC will fetch any http address a device names, also outside the home network, and later sends its local address there. Accept only an address equal to the sender's.

### F39 Slow router replies have no overall limit

**Low** · effort S · confirmed

`src/renderer/net.c:571-575`

A device that sends one byte every few seconds holds the thread, so ports are not closed. Add a total limit.

### F40 An unanswered router call reads leftover memory

**Low** · effort S · confirmed

`src/renderer/net.c:547-555`, `src/renderer/net.c:710-714`, `src/renderer/net.c:721`, `src/renderer/net.c:731`

If the connection fails, the reply buffer is never filled but is still searched for an error code. The notice can show a wrong error. Set `out[0] = 0` first.

### F41 Lease renewal always reports success

**Low** · effort S · confirmed

`src/renderer/net.c:854-856`

If the router refuses, the log still says "renewed" and players may lose access. Check the result.

### F42 The router search uses one network card only

**Low** · effort M · plausible

`src/renderer/net.c:651-667`

With a VPN or virtual adapter as the default, the router may not be found. Ask on each private adapter.

### F43 The lock is set up on first use

**Low** · effort S · plausible

`src/renderer/net.c:34`

Two threads arriving together could set it up twice and hang. Very small chance. Set it up in `DllMain`.

### F44 The notice picture is deleted while in use

**Low** · effort S · plausible

`src/renderer/net.c:100`, `src/renderer/net.c:195-197`

May leak one bitmap per notice. Select the old bitmap back first.

### F45 A damaged original plugin crashes on the second call

**Low** · effort S · confirmed

`src/renderer/eeplus_renderer.c:198`, `src/renderer/eeplus_renderer.c:220`, `src/renderer/eeplus_renderer.c:599`, `src/renderer/eeplus_renderer.c:608`

After "exports missing" the next call counts as loaded and calls an empty pointer. Clear `g_orig`.

### F46 The match report repeats work while hovering

**Low** · effort S · confirmed; cost needs a run

`src/renderer/graphs.c:323-330`, `src/renderer/graphs.c:521-531`, `src/renderer/graphs.c:1099`

Slow after very long matches with defeated players. Work out each player's end time once.

### F47 The Discord thread reads game memory while the game changes it

**Low** · effort S · plausible

`src/renderer/discord.c:97-99`, `src/renderer/matchinfo.c:694-702`

Could crash as a match ends. Discord is off as shipped (empty `ClientId`, `src/renderer/eeplus_renderer.ini:233`). Pass the time from the game's thread.

### F48 Research and demo code is shipped; the log grows without limit

**Low** · effort S · confirmed

`src/renderer/matchinfo.c:1085`, `src/renderer/matchinfo.c:1151`, `src/renderer/graphs.c:938`, `src/renderer/eeplus_renderer.c:48-66`

Debug settings only: a memory scanner that can read before a region's start, and a hard-coded player name. The log is only ever added to, and is opened and closed per line. Remove the probe; start a new log at a set size.

### F49 Repeated code

**Low** · effort M · confirmed

`src/renderer/matchinfo.c:70`, `src/renderer/graphs.c:85`, `src/renderer/gamemodes.c:121`, `src/renderer/computer.c:121`, `src/renderer/diag.c:41`

The memory check exists five times, and drawing helpers and game addresses are repeated per file.

**Fix:** Share the helpers.

### F50 Few tests for this area

**Low** · effort M · confirmed

`tests/c/test_net.c:1-27`

Only address parsing, tag reading and private addresses are tested. Not tested: the router reply (F24), router description, data-check amount (F25), settings writer, text patch, mode redirect, match report sums, and expected bytes against an exe.

## Launcher, Setup and install scripts

### F51 If the first install stops while copying, running it again overwrites the backup of the player's own files

**High** · effort M · confirmed by reading

`src/installer/eeplus_install.ps1:106`, `src/installer/eeplus_install.ps1:109`, `src/installer/eeplus_install.ps1:122`, `src/installer/eeplus_install.ps1:135`, `src/setup/setup.nsi:748`, `src/setup/setup.nsi:791`

The list of installed files (`manifest.txt`) is written only after every file has been copied. If copying stops part-way (full disk, a file held by the antivirus, power loss), there is no list. On the next run each file already copied looks like "someone else's file", so EE+'s own version is copied over the good backup. The game's own `WONLobby.cfg` and `_LobbySkin.cfg` are lost this way. A later uninstall then "restores" EE+'s menu tables, launcher and renderer instead of removing them. Setup tells the player the opposite: "Nothing that was already copied is lost: running Setup again continues it."

Also: Between the two runs the game has EE+'s menu tables but an unpatched exe, and there is no uninstaller or Apps entry yet. Setup has no folder page, so NSIS never checks free space on the game's drive, and nothing checks whether the game is running.

**Fix:** Write each name to the manifest before copying that file, and never overwrite a backup that exists. Check free space and a running game or launcher first.

### F52 When uninstalling fails, Setup still deletes the uninstaller and the Apps entry

**High** · effort S · confirmed by reading

`src/setup/setup.nsi:904`, `src/setup/setup.nsi:908`, `src/setup/setup.nsi:912`, `src/installer/eeplus_uninstall.ps1:3`, `src/installer/eeplus_uninstall.ps1:16`, `src/installer/eeplus_uninstall.ps1:24`

The uninstall script stops at its first error. If the game is running, it cannot replace the exe and nothing is removed. If the launcher is open, it stops in the middle of the file list. Setup shows a message, then deletes the scripts folder, the uninstaller and the Apps entry anyway. The player has a half-removed or fully installed mod and no way to remove it, except by finding out that Setup must be run again first. The Art of Conquest branch does not look at the result at all (`src/setup/setup.nsi:892`).

**Fix:** On a non-zero exit code, keep the folder and the Apps entry and offer Retry. Check for a running game or launcher before starting.

### F53 The updater runs a downloaded Setup without checking who made it

**Medium** · effort M · confirmed by reading

`src/launcher/update.inc:226`, `src/launcher/update.inc:263`, `src/launcher/update.inc:143`, `src/installer/eeplus_install.ps1:318`

The only checks are "starts with MZ" and "larger than 1 MB". There is no hash or signature. The repository name comes from the settings file, which the installer makes writable for every signed-in user of the PC. Another user, or any program without admin rights, can point it at another repository; the launcher then offers "EE+ 99 is out", and the player approves the administrator prompt.

**Fix:** Build the repository name into the program. Publish a signed hash with each release and check it against a public key in the launcher before starting Setup.

### F54 Install and uninstall run as administrator but trust lists that every user can edit

**Medium** · effort M · confirmed by reading

`src/installer/eeplus_install.ps1:320`, `src/installer/eeplus_install.ps1:265`, `src/installer/eeplus_uninstall.ps1:16`, `src/installer/eeplus_uninstall.ps1:20`, `src/installer/eeplus_uninstall.ps1:24`

Signed-in users get change rights on the whole `EEPlus-backup` folder. That folder holds `manifest.txt`, `shortcuts.txt` and the saved original exe. The next elevated run deletes whatever `shortcuts.txt` lists, deletes or overwrites whatever `manifest.txt` lists (`..\..\` is accepted), and copies the saved exe into Program Files. Any program of any user can therefore have files deleted or replaced with administrator rights. This matters most for GOG and NeoEE under Program Files; Steam normally leaves its own folder writable for users anyway (not checked here).

**Fix:** Grant rights only on the few files the launcher writes (`hudsize.txt`, `session.txt`, the text backups). Refuse listed paths that leave the game folder, and shortcuts that are not `.lnk` files on the desktop or Start menu.

### F55 Setup starts "powershell.exe" by its bare name while elevated

**Medium** · effort S · confirmed by reading (documented CreateProcess search order)

`src/setup/setup.nsi:786`, `src/setup/setup.nsi:841`, `src/setup/setup.nsi:891`, `src/setup/setup.nsi:902`

Windows looks for a bare program name first in the folder of the program that asks, here usually Downloads or the Temp folder. A file called `powershell.exe` placed there would run as administrator.

**Fix:** Use `$SYSDIR\WindowsPowerShell\v1.0\powershell.exe`.

### F56 On an account without admin rights, the settings and shortcuts go to the administrator's account

**Medium** · effort M · confirmed by reading

`src/setup/setup.nsi:15`, `src/installer/eeplus_install.ps1:249`, `src/installer/eeplus_install.ps1:271`, `src/installer/eeplus_install.ps1:280`, `src/installer/eeplus_hudsize.ps1:101`

When a standard user types another account's administrator password, the scripts run as that account. The renderer choice, screen size, DPI setting, game picker entry and both shortcuts land there. The player sees no shortcut, and the game still uses its old renderer and resolution. If the resolution was never set for the player, the launcher assumes 2560 x 1440 (`src/launcher/launcher.c:851`) and writes that on Play.

**Fix:** Put shortcuts in the all-users folders, and let the launcher set the per-user values on its first start for a user, with the monitor's own size.

### F57 The finish page starts the launcher, and so the game, as administrator

**Medium** · effort S · confirmed by reading

`src/setup/setup.nsi:879`, `src/launcher/launcher.manifest:5`, `src/launcher/launcher.c:1597`

Setup is elevated, the launcher takes its parent's rights, and the game takes the launcher's. The first session after every install or update runs a 2001 network game with full administrator rights.

**Fix:** Start the launcher with the normal user's rights (for example StdUtils' ExecShellAsUser), or drop the tick box and point at the shortcut.

### F58 Uninstalling puts back an outdated Empire Earth.exe after NeoEE updated the game

**Medium** · effort M · confirmed by reading; the effect in the online lobby needs a run

`src/installer/eeplus_install.ps1:57`, `src/installer/eeplus_uninstall.ps1:16`, `src/launcher/repair.inc:2`

The exe is saved once, at the first install, and never again. NeoEE's updater replaces the exe (the launcher's repair page exists because of that) and the launcher patches the new one. Uninstalling still restores the first, older exe next to NeoEE's newer files, so the player may no longer match other NeoEE players.

**Fix:** On uninstall, undo the known patches in the current exe instead of copying the old file. Or refresh the backup when an unpatched, different exe is found.

### F59 On NeoEE, the Engineer rules stay behind after uninstall

**Medium** · effort S · confirmed by reading

`src/installer/eeplus_install.ps1:112`, `src/launcher/launcher.c:1043`, `src/installer/eeplus_uninstall.ps1:20`

On NeoEE the installer skips `Data\db\dbtechtree.dat` and never lists it. If the player later turns the Engineer on, the launcher creates that file. Uninstall removes only listed files, so the changed rules stay and the game keeps failing the "same version" check with other players. If another mod's file was there, the launcher overwrites it, and the copy the installer saved is never put back.

**Fix:** In the uninstaller, remove `dbtechtree.dat` when it equals `EEPlus\rules\dbtechtree.dat` (before that folder goes), and restore the saved copy if there is one.

### F60 The Hotkeys page cannot work in a normal install

**Medium** · effort S · confirmed by reading

`src/launcher/hotkeys.inc:61`, `src/launcher/hotkeys.inc:124`, `src/launcher/launcher.c:1710`, `src/renderer/net.c:928`

The page needs `EEPlus\hotkeys\dbbuttons.original.dat`, a file of the game that the package no longer ships and no script creates. The page opens empty and says "run EE+ Setup again", which can never help. It works only if another mod already placed `Data\db\dbButtons.dat`. The renderer needs the same file to keep changed keys out of the multiplayer check.

**Fix:** Have the installer or launcher take the file out of the player's own `Data\data.ssa`. Until then, hide the Hotkeys link when the file is missing.

### F61 Running Setup again undoes the screen size chosen in the launcher

**Medium** · effort S · confirmed by reading

`src/launcher/launcher.c:971`, `src/launcher/launcher.c:991`, `src/setup/setup.nsi:471`, `src/setup/setup.nsi:353`, `src/setup/setup.nsi:348`

The launcher saves a new HUD size in `hudsize.txt` but does not save a new screen size in `screen.txt`. Setup preselects the old value from `screen.txt` and installs with it, although the launcher promises that an update "keeps your settings". Two related gaps: with both a Steam/GOG and a NeoEE copy, NeoEE's sizes are used for both; and an earlier "no HD textures" choice is forgotten.

**Fix:** Let the launcher write `screen.txt` too. In Setup, pass no size for an upgraded copy unless the player changes it on the page.

### F62 The launcher can set The Art of Conquest to 2560 x 1440 on any monitor

**Medium** · effort S · the write is confirmed by reading. Whether the values are missing on a fresh Steam copy needs a run

`src/launcher/launcher.c:851`, `src/launcher/launcher.c:970`, `src/launcher/launcher.c:975`, `src/launcher/launcher.c:1159`

If the game has no saved resolution, the launcher assumes 2560 x 1440. For The Art of Conquest the screen size row is hidden, but its value is still written on Play. A player on a 1080p monitor then starts at a resolution the monitor may not have, and the launcher says the size is set in the game's own options.

**Fix:** Skip the screen size write when the row is hidden, and use the monitor's size when nothing is saved.

### F63 dgVoodoo2 is downloaded and installed without a hash check

**Medium** · effort S · confirmed by reading

`src/installer/eeplus_install.ps1:226`, `src/installer/eeplus_install.ps1:229`, `src/installer/eeplus_install.ps1:230`

The version is fixed and the address is HTTPS, but the file is not checked. It is saved under a fixed name in the user's Temp folder, unpacked, and two DLLs that the game loads are copied next to it, as administrator when Setup runs it. A replaced release file, or another program swapping the zip, goes unnoticed. In Setup this is off by default; "Install EE Plus.bat" does it by default.

**Fix:** Put the SHA-256 of the 2.87.5 zip in the script and check it with Get-FileHash before unpacking. Download into the backup folder.

### F64 No test installs, breaks off, repeats or uninstalls

**Medium** · effort M · confirmed by reading

`tools/ci/setup_check.py:148`, `tools/ci/lint.py:20`, `tests/c/test_launcher.c:41`

The new check covers refusals, `-CheckOnly` and the first two pages. Nothing copies files, compares the game folder before and after an install plus uninstall, or stops half-way. F51, F52 and F59 would all have been caught. In the launcher, only version comparison, the JSON reader and the menu table check are tested; the settings file editor (`ini_set`), the text rewriting and the report's name removal are not.

**Fix:** On made-up game folders in PowerShell 7: install then uninstall must give the same bytes back; the same with a copy error half-way and a second run. Then add C tests for `ini_set` and `scrub`.

### F65 With both a Steam and a GOG copy, Setup installs into only one of them

**Medium** · effort M · confirmed by reading

`src/setup/setup.nsi:150`

Steam and GOG share one place on Setup's list: the first copy found takes it. A copy that already has EE+ comes first, then Steam. The other copy can only be installed by choosing its folder by hand. Both copies also share the game's settings in the registry, so a renderer chosen for one is asked for by the other.

**Fix:** Give Steam and GOG their own lines in Setup and in the launcher's game picker.

### F66 An existing dgVoodoo.conf is overwritten without a backup

**Low** · effort S · confirmed by reading

`src/installer/eeplus_install.ps1:242`, `src/installer/eeplus_uninstall.ps1:87`

A player who already uses dgVoodoo keeps the DLL but loses their settings, and uninstall leaves EE+'s file. The README and the web page name this exception. Happens with "Install EE Plus.bat", or with the dgVoodoo box ticked in Setup.

**Fix:** Copy the file only when EE+ installed dgVoodoo itself, or back it up through the manifest.

### F67 A release tag of 32 characters or more can overflow a buffer in the updater

**Low** · effort S · plausible, needs a run

`src/launcher/update.inc:159`, `src/launcher/update.inc:214`

The tag may be 63 characters long but is converted into 32. When it does not fit, Windows adds no end mark, and the later `wcscpy` into another 32-character buffer runs on into the download address. It happens when the player clicks a release with a very long tag. The release's owner controls the tag, so this is a crash rather than an attack.

**Fix:** Always end the buffer with a zero, and replace the `wcscpy` with a bounded copy.

### F68 Very long folder and button names are not cut off safely

**Low** · effort S · confirmed by reading; rare

`src/launcher/launcher.c:748`, `src/launcher/launcher.c:873`, `src/launcher/launcher.c:880`, `src/launcher/hotkeys.inc:80`

`_snwprintf` adds no end mark when the text is too long. `path()` handles that; most direct uses do not. A game folder of more than about 210 characters can make the launcher read past a buffer. Button names of 40 characters or more have the same problem.

**Fix:** One small helper that always ends the text, used everywhere.

### F69 The installer says "installed" when the screen size step or the exe patches did not work

**Low** · effort S · confirmed by reading

`src/installer/eeplus_install.ps1:154`, `src/installer/eeplus_hudsize.ps1:87`, `src/installer/eeplus_install.ps1:212`, `src/installer/eeplus_install.ps1:335`

`exit 1` in `eeplus_hudsize.ps1` ends only that script, and the caller never looks at the result. Skipped exe patches are counted and printed, but the install still ends as a success, even if all 13 were skipped. That matters if Steam's exe differs from GOG's. (Checked for this audit: Steam's exe holds the expected bytes at all 13 places.)

**Fix:** Check `$LASTEXITCODE` after the call, and end with a clear warning when patches were skipped.

### F70 A game folder with square brackets in its path is "not found"

**Low** · effort S · confirmed by reading

`src/installer/eeplus_install.ps1:24`, `src/installer/eeplus_aoc.ps1:17`, `src/installer/eeplus_hudsize.ps1:25`

`Test-Path` treats `[` and `]` as a pattern. In `D:\Games [old]\Empire Earth` the script says it cannot find Empire Earth.exe, although it is there. Nothing is written. Spaces and apostrophes are fine.

**Fix:** Use `-LiteralPath` in all scripts.

### F71 The launcher window freezes while it waits for an administrator step

**Low** · effort S · confirmed by reading

`src/launcher/launcher.c:919`, `src/launcher/repair.inc:186`

The window's own thread waits up to 3 minutes for the permission change and up to 1 minute for a repair. Windows shows "Not responding", and a player may end the launcher.

**Fix:** Wait with MsgWaitForMultipleObjects and keep handling window messages, or use a thread as the updater does.

### F72 Loose ends in the updater

**Low** · effort S · confirmed by reading

`src/launcher/update.inc:264`, `src/launcher/update.inc:216`, `src/launcher/update.inc:198`, `src/launcher/repair.inc:125`

Settings changed since the window opened are not saved when Setup starts. The large downloaded Setup is never deleted from Temp; pressing Play during a download leaves a partial one. While a repair is pending, the update cannot be clicked, and choosing the game's own renderer with "Safe Renderer" counts as a pending repair each time.

**Fix:** Save before closing, delete old downloads at start, and do not count a deliberate renderer choice as damage.

### F73 Installing only The Art of Conquest ends with a wrong finish page

**Low** · effort S · confirmed by reading

`src/setup/setup.nsi:866`, `src/setup/setup.nsi:873`, `src/setup/setup.nsi:761`, `src/setup/setup.nsi:113`

`$RunDir` is set only for Empire Earth. "Open the launcher now" then shows an error, "Show the README" points nowhere, and the text names a desktop shortcut that was not made.

**Fix:** Set `$RunDir` in InstallAoc when it is empty, and create the shortcut there too.

### F74 The uninstaller deletes whatever folder it is in

**Low** · effort S · confirmed by reading; needs unusual use

`src/setup/setup.nsi:894`, `src/setup/setup.nsi:908`

`RMDir /r "$INSTDIR"` runs with no check. If someone moved "Uninstall EE Plus.exe" into the game folder or onto the desktop and ran it there, that whole folder would be deleted.

**Fix:** Stop unless `eeplus_uninstall.ps1` or `eeplus_aoc.ps1` is beside it and the folder is named `EE-Plus`.

## Build tools

### F75 The code that makes the interface tables has no test

**Medium** · effort M · confirmed by reading

`tests/python/test_data_tools.py:1`, `src/eedb.py:39`, `src/build_mod.py:125`, `src/theme/theme.py:497`

Tests cover the textures, the tech tree, the rules and the modes. For the theme, one test draws every picture with a stand-in for the browser and looks only at whether each file is made. `eedb.DB`, the layout steps in `build_mod.py` and the font steps have no test.

**Fix:** A read/write round trip for `eedb.DB` on made-up data, tests of `squeeze_ui`, `scale_hud` and `scale_fonts` on a few made-up records.

### F76 The interface data has not been built since the rename

**Medium** · effort M · confirmed: it needs the unpacked game data and tools that are not in this repository

`src/build_mod.py:1`, `src/package.py:1`

Every check here uses made-up data. The new texture names (`eepl_…`, `eeplw_…`) are no longer than the old ones and fit the game's fields, but no real package has been made with them yet. Until that is done there is no real `EE Plus Setup.exe`.

**Fix:** Unpack the Steam copy's `data.ssa`, get the DB Editor's layout files and the upscaling models, and run the steps in BUILDING.md once from start to finish.

### F77 A missing menu background is skipped without a word

**Low** · effort S · confirmed by reading

`src/build_mod.py:102`

When the first tile of a background is not in `EEP_UNPACKED`, the code assumes a demo-only screen and goes on. An incomplete unpack therefore gives a finished build where that menu keeps its old 4:3 picture, and `package.py` accepts it because it only asks for "some" `.sst` files.

**Fix:** Print each skipped name, and fail for any that is in `theme.SCREENS`.

### F78 The lobby settings can stay unchanged without an error

**Low** · effort S · confirmed by running

`src/build_mod.py:616`, `src/build_mod.py:622`, `src/build_mod.py:440`

If `DirServer:` is not in `WONLobby.cfg`, the file is copied as it is and the Multiplayer screen can hang on the closed servers, which is what the function is there to prevent. The two changed lines also lose their Windows line end.

**Fix:** Check that each replacement happened once, and match up to `\r?$`.

### F79 The `.dat` code exists twice, and the tech tree writer does not check lengths

**Low** · effort S · confirmed by reading

`src/eedb.py:48`, `src/eedb.py:69`, `src/techtree.py:13`, `src/techtree.py:40`, `src/eedb.py:97`

Both files read and write the same field types with their own loops. `eedb` refuses a text of the wrong length, `techtree.write` writes it and shifts everything after it. Both treat every number that is not 1 byte as 4 bytes, whatever the layout file says. Today's callers change only numbers, so the current output is not affected.

**Fix:** One shared pair of record functions that checks the length and uses the size from the layout.

### F80 Repeated and unused work

**Low** · effort M · confirmed by reading

`src/hdtex.py:45`, `src/widescreen.py:17`, `src/tools/gen_hdicons.py:39`, `src/theme/hudskin.py:208`, `src/build_mod.py:627`, `src/build_mod.py:703`

Loading a model, padding and upscaling is written four times. `build_mod.py` also writes a patched copy of the game's exe into each of the 13 output folders; the package never uses it, because the installer has its own patch list.

**Fix:** One upscaling helper; remove `patch_exe` from the build.

## What is good

- The renderer checks the game's bytes before it patches them, nearly everywhere, and switches a feature off when they do not match.
- The comments say why, not only what, and often name the version that changed it.
- The code compiles without a warning at `-Wall -Wextra`.
- Nothing sends the log or a report anywhere by itself.

## What was looked at and dropped

- PowerShell's `-ExecutionPolicy Bypass`: these are Setup's own scripts, and they would not run otherwise.
- Network calls that block the launcher's window: the update check and download have their own threads.
- The 32 and 64-bit views of the registry: no defect found.
- "About 70 unsafe string copies": the launcher has 9, one of them unsafe (see the updater finding); in the renderer the copies are bounded, except the router reply.

## Limits

`src/renderer/techtree.h` is generated and was only skimmed. The GOG, NeoEE and The Art of Conquest programs were not available. Pictures and fonts were not examined.
