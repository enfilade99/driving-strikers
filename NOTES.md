# Driving Strikers DC99 - where we are (Dec 11 2026)

Repo: github.com/enfilade99/driving-strikers (builds automatically; artifact = 1ST_READ.BIN etc.)

Patch + copy to GDEMU (folder D:\34):
cd C:\Users\Adam\Desktop\dstrikers; python ds_cdi_patch.py DrivingStrikersDigital.cdi PERF_1ST_READ.BIN "Driving Strikers DC99.cdi" disc; if ($LASTEXITCODE -eq 0) { Copy-Item "Driving Strikers DC99.cdi" D:\34\disc.cdi -Force; "Copied to D:\34" }

Readout: on the title screen hold A and press Up Up Up Down (chime). Shows fps, stage times,
tris/calls, and a profiler list (function addresses; match them with tools\funcs.txt).

## Working
Boots, menus, online lobby login, full matches with goals; floating cars and goal freeze fixed;
3D models converted on the disc by the patcher.

## Performance findings (castle stadium, real hardware)
- 15-18 fps, about 60 ms per frame. 30 fps needs under 33 ms (vsync: 34-50 ms still shows as 20).
- ~7,000 triangles, ~85 draw calls per frame (normal - nothing drawn twice).
- Physics and game logic: near zero.
- GLdc (software OpenGL layer): ~40-45% of CPU (vertex copy/convert/transform/clip).
- Engine overhead long tail: ~45% (logging text, allocations, pointer copies, UI).
- Music is NOT the problem: in matches it's CD audio. The "music %" readout was misleading.

## Last build (tested Dec 11)
Logging fix (engine skips building log text when that level is off): 15-16 fps -> 19-20 fps on castle,
worst frame ~56-62 ms. GLdc is now ~45-55% of CPU (generate ~30%, SceneListSubmit ~15%).
Retail vs ours (red bar scaled by scoreboard width): retail ~0.94-1.21 (avg ~1.06), ours bar-only
~0.93-1.04 (avg ~0.98) = about equal to retail now. The readout/profiler itself costs ~5-10%.
Cheat once = red bar only (use for comparisons); twice = readout + profiler.
Developer (Kazade, 2022 interview) targeted ~30 fps and found it hard - 30 steady would beat retail.

## Plan
1. Engine cleanup (logging done; allocations, pointer copies, UI) - expect ~20 fps.
2. Stadium fast path: convert static stadium geometry once at load into PVR format and submit it
   directly with the SH4 matrix instruction, skipping GLdc - the step that can reach 30.
3. Same for cars/ball. Then: own servers on the Pi + netcode, VMU display, .dcp/Windows patcher,
   "DC99 presents" branding, remove debug probes and readout.
Missing vs retail (found Dec 12, fix later): voice-over clips ("Driving Strikers" on the title screen,
   team names on team select, etc.) don't play; retail connects to the network right away at boot, ours doesn't.
Open bugs: occasional huge jump; "sq_unlock" warning (harmless so far).

## Reminder: Cypress's KOS networking fixes (Dec 11)
Before the online/netcode work, ask Cypress for the link to his KOS networking changes
(libppp deadlock fix, packet retransmits, 8 KB buffer, better handshake timeouts, TLS).
Then switch our build to his KOS so modem play gets the fixes. Not pushed yet as of Dec 11.

## Dec 23: fast path (static meshes sent straight to the graphics chip)
Test results before it (castle): stadium hidden = 26-32 fps; chunk culling alone = no gain (camera sees nearly all of it).
Now: stadiums, cars and ball are baked once into chip-format triangle strips (tools/engine/dc99_bake.h) and sent with a
hand-written SH4 loop (dc99_loop.h), skipping GLdc's copy/convert/clip. Scrolling lava/water/clouds = an offset, models
are no longer rewritten each frame. Castle 11,682 -> 6,872 vertices. Checked in Flycast: pixel-identical to old drawing.
Readout: cheat once = red bar, twice = numbers, three times = numbers + profiler list.
With the numbers on: pause, press Y, resume = flip NEW/OLD drawing in the same match (OLD doesn't animate lava/water).
CORRECTION: the old phys/logic/late/draw/gpu columns were wrong (clock ticked once a second). Fixed in this build.
Open question: ~5 ms per frame showing under _glApplyScissor; profiler now shows the exact instruction (+offset).
GDEMU folder is now D:\38.

### Hardware result, Dec 23 (castle, profiler on, same match)
NEW drawing 33 / 33 / 36 fps, OLD drawing 21 fps. Worst frame 43-51 ms (OLD 54). Time per frame (NEW):
phys 4-6 ms, logic 1.6, late 2.8, draw 14.1, send 5.2 (OLD: draw 25.9, send 10.5).
The "5 ms in _glApplyScissor" is a profiler artefact: the function runs once per frame and can't cost that; other
threads get their turn there. Ignore it.
Next: numbers without the profiler (cheat twice) on every stadium. Then trim "draw": ~85 draw calls cost 14 ms, mostly
engine bookkeeping (material state re-sent for every change, light sorting per object, UI/readout text).

### Dec 23 evening: hitches and menus
Adam's photos (fast path build, no profiler): beach 42-53 fps, lava 46-49, city 48-50. Hitches of 116 ms near goals.
Found and fixed:
- ALdc's mixer thread slept 10 ms per playing sound while holding the lock every audio call needs, so starting a
  sound (about 7 calls) stalled the game several times over. Hit crashes, goals and every menu beep.
- Every play re-uploaded the whole sound to the sound chip (goal explosion 122 KB). Short mono sounds now go up once at
  load and are shared (1 MB cache, oldest unused dropped first).
- Text and particles were one draw call per letter/particle; now joined.
- Materials: only changed settings are re-sent. Render queue: skips its ~500 empty lists.
- Huge jump: a car could count itself as ground while falling, and the "already jumped" flag was reset per drawn frame.
  Now ignores itself, 0.25 s between jumps, and upward speed is capped at 1.25x a normal jump.
Readout: "worst N = p(steps) l a d s" = physics, logic, late, draw, send of the slowest frame that second.
Emulator: old/new drawing identical on beach, lava, city; menu sounds match the wavs; worst frame 19 ms over 5 goals
(was 13-31 ms physics spikes). Emulator timing is not hardware timing.
- Whistle after a goal was silent (positional, 1 unit range); now ambient like the countdown.

### Dec 23 night: aiming for a steady 60
Hardware before this build: castle 53 fps (touching 60), worst frame 20-23 ms (phys 2.0 logic 1.6 late 2.4 draw 7.4 send 4.4).
- Timing emulator: Flycast's interpreter plus a cache timing model, close to the real console (tools/flycast/
  timing_emulator.patch, prof_all.sh, prof.py). Gives time per function without hardware tests.
- Biggest find: libstdc++ has no atomics on SH4, so every shared_ptr copy took a mutex, ~1,300 a frame, ~2.75 ms.
  Replaced in sources/dc99_atomic.cpp. Also removed: empty per-material updates, asset clean-up every frame (now every
  15th), input name lookups, scan of all 256 sound slots.
- Castle in the timing emulator: 16.4 -> 12.8 ms of work per frame.
- Camera: follow speed depended on frame rate (faster at high fps). Now fixed at retail's feel (~22 fps equivalent):
  follow_per_second in behaviours/camera.cpp.
- Whistle un-muting reverted: countdown.wav already ends with one, the second was a 7 kHz screech.
- Menus: VMU save was re-read on every Mode Select / Stadium Select; 0.5 s fades -> 0.125; 1 s pauses after picks -> 0.35.
- sh4zam: not used. The vertex loops are already SH4 assembly; matrix maths left over is ~0.26 ms a frame.
- Soak: 5 demo matches back to back, all 5 stadiums, no crash (emulator).

### Dec 23, 11 pm: LOCKED 60 on real hardware
Four castle photos, all 60 fps, worst frame 19 ms (phys 1.0-2.2 logic 0.9 late 0.5 draw 5.0-6.7; "send" now includes waiting
for the screen). Started at 15-18.
- Camera: checked against the retail disc, kickoff view is identical, retail just sits far back. Adam wants it closer:
  default is now 0.8 of retail's distance. X while paused cycles 0.8 / 0.67 / 1.0 (retail) (behaviours/camera.cpp).
  Not saved between boots yet. Seen on beach, lava, city, Lapland in the emulator; castle not yet.
- Menus: better, Adam thinks they could be faster still but is fine with it.

### Dec 24: online play on our own server
- Design: the match runs on a server (the Pi), not on one player's Dreamcast. Nobody has a host advantage and nobody needs
  port forwarding. The first player in a room is the leader and picks the settings; if they leave, the next player takes over.
- tools/server/ds_lobby.py = lobby (plain HTTP, TCP 8099). One game process per room (sources/dc99_server.cpp), UDP 30100-30103.
  About 31 MB and 2-3% of a PC core per match. install.sh / uninstall.sh for the Pi. Not compatible with retail online play.
- The disc file assets/dc99/server.txt holds the server address, no new build needed to change it.
- KallistiOS now has Cypress's network fixes (tools/kos, with his permission).
- Modem: current KOS never starts its network layer without a BBA; the game now starts it after the modem connects.
- Fixed from retail: about half of online jumps were lost (button checked 30x a second, press lasts one frame); "match starts" was
  sent only once; the wrong car was taken over after somebody left; a rotation packing mistake; score and clock now
  come from the server with every update.
- Playback delay adjusts itself (retail: fixed 136 ms, on an emulated modem a third of frames had nothing new to show).
- One cheat at the title shows the connection online: ping (worst), lost %, longest gap, buffer, dry (frames with no new data).
- Emulator: BBA ping ~45 ms, modem ~88 ms, 0% lost. Four players with 3% loss fine. Real hardware not tested yet.
- Next: hardware test modem and BBA; then own-car prediction so steering reacts at once; router ports and public address.

### Dec 24, morning: real hardware online, then prediction
- First real test (BBA at home): signed in at once, ping 43 ms, 0% lost, no dry frames. Felt laggier than offline, as expected:
  your car waited for the server plus the buffer, about 1/8 second.
- The Pi's own firewall (nftables, /etc/nftables.conf) needs TCP 8099 and UDP 30100-30103 open. Backup: /etc/nftables.conf.before-strikers
- Prediction (sources/scenes/game_prediction.cpp): your car, the ball and the other cars are simulated on your console with the normal
  physics; every server update says where things were, and the difference is worked in over about a tenth of a second.
- Measured with tools/server/lagtest.py (real client code, simulated bad connections). Typical own-car difference from the server:
  home 0.3 units, 140 ms ping 0.4, 240 ms ping with 6% loss about 1.
- Readout is now: ping (worst), lost, gap, lead (ms our picture is ahead of the last server update), off (worst car/ball difference that second).
- Message format changed: console and Pi must be updated together (protocol 0xDC990002).

### Dec 24, afternoon: the "everything" build (branch extras)
Everything in the online build plus the below. Same message format, so one Pi server works with both builds. Emulator only so far.
- Boot: DC99 PRESENTS, then the original logos. 16 s -> about 8 s, Start or A skips. The BBA connects during the logos; the
  title shows DC99 ONLINE (and how many are playing) once the server answers. The modem never dials by itself.
- server.txt can list several addresses, one per line; the first that answers is used (sources/networking/dc99_online.cpp).
- Connecting can't freeze the console any more (it could for 30 s when a server didn't answer).
- Modem: no fixed waits, about 6 s to get online; stays connected in the main menu, hangs up when an offline match starts.
- Slow lines: when ping shows a queue building up, both sides send half as much until it's gone (GameScene::watch_line).
  Simulated 20 kbit/s line: ping 790 -> 243 ms, typical own-car difference 2.8 -> 0.8.
- Voices: sources/voice.cpp, loaded from the disc when needed. Title, teams, stadiums, match start, and "Congratulations" for a win.
- VMU: score (your side underlined), clock, boost bar (striped while boosting). sources/scenes/vmu_screen.cpp
- VMU saves could not be read back in any earlier DC99 build (newer KOS hides the file header; O_META fixes it). Retail had a
  broken line in the save file too (missing comma).
- Camera: X while paused steps 80 / 70 / 60 / 50 / 100 (retail) / 90 %, shown on screen, saved on the VMU. Still to be picked.
- Language is saved; the flags screen is skipped once known (B in the main menu opens it).
- LOADING shows when leaving a match. The clock shows the match length before kick-off instead of 00:00.
- Lobby: empty list says so, "all rooms are busy", logging in again keeps your name, rooms stay open while somebody is joining.
  http://PI:8099/ds/status = who is playing and the last 20 results as JSON, for dc99.net.
- Stress test (tools: scratch soak script): 549 player sessions, 153 cut off without warning, 97,000 junk packets, 600 broken
  web requests: no crash, no leftover rooms, largest room 31 MB.
- Windows patcher: tools/patcher, built by the Dreamcast workflow (artifact windows-patcher). Drop a CDI on it. A folder "extras"
  next to it, laid out like the disc, adds or replaces files. Uses the public address, so it needs the router ports open first.
- .dcp: not possible, Universal Dreamcast Patcher 2 only patches GDI/CUE/CHD, and this game is a CDI.
- Before release: remove the debug readouts, pick the camera, open router ports (TCP 8099, UDP 30100-30103).

### Dec 24, evening: first hardware boot of the everything build, and the fixes
- Adam's console froze on LOADING once (BBA, build e50c6dd). A second try without the network cable gave a black screen. Cause of
  the freeze NOT proven: 25 cold boots of that build in the emulator were all fine.
- The black screen: KOS asks for a network address before the game starts and waits up to 60 s without a cable. Every
  earlier build did this too. Now nothing touches the network until ONLINE is picked (start_lan() in netconnect.cpp). Adam wants it
  that way: no automatic connecting.
- Found in KOS: poll() and the network thread could lock each other up for good. That build was the first to use poll().
  Fixed in tools/kos/05-poll-deadlock.patch. Worth passing on to the KOS people.
- Modem: dialling and login run on their own thread. The login had no time limit, so a bad line could freeze the game for good.
- Crash and freeze screen (sources/dc99_debug.cpp): a crash, 40 s without a picture, or boot logos over 45 s put a blue text screen
  on the TV. Look up the addresses in funcs.txt of the same build (the build number is on the screen).
  Testing: a disc file assets/dc99/test.txt holding crash, freeze or net.
- Rankings: X in the game list. Counted by the lobby from results.jsonl, only matches with people on both sides (3/1/0 points).
  http://PI:8099/ is a plain web page with who's playing, rankings and results that the Dreamcast browser can show; /ds/table is JSON.
  Names are not protected by a password, so somebody could play under another name.

### Dec 24, night: disc 4 (branch polish, on top of extras). Emulator only so far
- Loading. Emulator at real disc speed: back to the menus after a match 20.0 -> 3.2 s, loading a match about 19 -> 12 s
  (different stadiums, so roughly). The console was drawing every font from its outlines, 1.5 s each, before and after every match;
  now ready-made sheets are on the disc (assets/dc99/*.dcf, made by tools/fonts/bake.cpp, read by tools/patch_fonts.py). A new font or
  size needs a new sheet, otherwise it is drawn the slow way and the serial log says "DC99FONT not baked".
  After a match only the basics are loaded; screens fetch other pictures when opened (menu_texture() in scenes/base/menu.cpp).
- Asks for a name the first time ONLINE is picked; saved on the VMU. Change it later in OPTIONS.
- The host can pick 3, 5, 7 or 10 minutes. Travels in the top bits of car_count, so older discs still work with the new Pi server, but this disc
  NEEDS the new Pi server.
- Paused online: Y switches SMOOTH / NORMAL / DIRECT (5 / 9 / 16 in predict_step), saved. NORMAL is what discs 1-3 do.
- Checked: server killed mid-match gives a message and returns to the game list; 3 and 8 s without a connection are survived; 24 of 24 cold boots.

## Disc 5 (Dec 27)

- **Boost**: the B button climbed to full over a third of a second (and faded as slowly), and the push was `2 x boost`,
  so the first ~0.17 s of boost pushed less than plain driving. B is now on/off, and a half-pressed trigger never
  pushes less than no boost. The server has to have the same rule: update the Pi together with the disc.
- **Stick changes reach the server sooner**: every frame with a network adapter, at once on a real change by modem.
  Biggest single correction of the own car on a home line: 2.4 -> 0.3 (tools: DC99_DRIVE=2 on the Linux build).
- Console and server physics were compared with a scripted drive (test disc word `drive`): the same up to the first wall.
- **Crash backing out to the language screen after a match**: the menus forbade disc reads once loaded, so pictures
  fetched on demand failed. Lock removed; showing a missing picture is no longer fatal.
- Readout now starts with fps and "push" (how much the server changed our car's speed that second).

## Disc 6 (Dec 27): retail car speed

- Adam: "the cars are driving slow offline and online... I just remember faster cars". He was right. Measured in Flycast by
  reading car position, forces and match clock from memory, same routine on the untouched retail disc and on ours:
  1.1 s sprint 32 -> 102 on retail, 30 -> 62 on ours (28/s2 against ~65).
- Game code and every CarProfile number are the same in both. The retail disc calls `SphereCarBehaviour::fixed_update`
  twice per physics step (force on the 1000 kg car: 40000, then 80000, then the step; boost drains 0.9/s where the source
  says 0.5). The public engine we build with calls it once. Now the driving part runs twice in `fixed_update`; jump stays single.
  This doubles push, boost push, sideways grip and boost drain/refill. Physics step, gravity, ball and turn rate (200 deg/s) were already equal.
- A car facing exactly away from the stick could stay stuck against a wall for good (`PlayerControllerGlobal::steer`). Fixed.
- Pi server and disc must match, as always.

## Disc 7 (Dec 27): getting online on the first press

- Adam needed 2 or 3 tries to log in. A lost "who has this address?" question was only asked again after 5 s (KallistiOS), while
  the game gave up on a server after 4 s, so one lost packet always meant a failed login. (Found by reading both; not caught on his console.)
  Now: asked again after 1 s (tools/kos/07), and the login screen keeps trying by itself for 30 s, 50 s for the network address, B cancels.
- Checked in the emulator: server switched on 20 s late (gets in by itself), cancel and retry, modem login, 10/10 cold boots,
  a whole online match, leaving a second one, all menus and the language screen afterwards.
- Server stress test at retail speed: nothing leaves the pitch (DC99_BOUNDS=1), all rooms close cleanly.
- Server program unchanged since disc 6: no Pi update needed.

## Disc 8 (Dec 28): modem, controls, second jump. Needs the Pi update that comes with it

- **Hopping and jumping cars by modem** (Adam's first modem match on real hardware). Two causes, both ours:
  other cars were simulated with nobody at the wheel, so they slowed down between snapshots and got pulled forward again
  (snapshots now carry each car's throttle, 4 bits; `RemoteController`), and height was brought forward by the whole delay with no
  regard for the ground (`reconcile`, "Up and down needs its own rules").
  On a simulated 33.6k line (~210 ms ping): hops 404 -> 21 a minute, sliding 26 -> 15; on a home line sliding 15 -> 2..6.
  Tools: DC99_SMOOTH=1 with lagtest.py, RATE=33.
- **Steering: RC CAR** (options, or B while paused): left/right turn the car, gas R, reverse L, wheels only steer while rolling.
  The top bit of `ltrigger` tells the server. Rate and stick curve are guesses: `apply_steering` 0.8 and `steer()` 0.45/0.55.
- **Buttons** for jump, boost, gas (a second boost with normal steering) and reverse, `apply_button_map`. Same map for every pad.
- **Second jump** in the air: stick centred = higher (+24), pushed = dash (+38, never above 115). Boost meter bottom left.
- USE HTTPS and USE UPNP removed from the options: they did nothing any more.
- An out-of-date disc now gets a notice in the games list (VERSION in ds_lobby.py, `v` in the login, ONLINE_PROTOCOL_ID).
- Boost stays instant: the slow climb was the "stutter" Adam felt.

## Disc 9 (Dec 28)
- Typing a name on a Dreamcast keyboard gave every letter twice: on release, KOS reports "no key" as key 0, which the engine took for left ctrl ("press the highlighted letter"). Fixed in `tools/patch_engine.py`.
- Players outside the house could not reach the server: `webirc.dc99.net` goes through Cloudflare, which passes neither port 8099 nor UDP. The disc, lobby and installer now use `irc.dc99.net` (direct). The router must forward TCP 8099 and UDP 30100-30103 to the Pi. Never switch the Cloudflare proxy on for that name.

## Disc 10 (Dec 28)
- First real online games between houses: 4 players and 2 players, both felt good.
- Crash on the ONLINE GAMES list (photo from a player): pressing up or down before the server's first answer used a list that didn't exist yet. Fixed.
- Same screen, found while looking: with 3 or 4 rooms open, a refresh could keep the row of a closed room after deleting it. Fixed.
- No server change: disc 9 and disc 10 play together.

## Public release (Dec 28)
- `main` is now the current version. The patcher is a GitHub release; the front page links straight to the newest one, so a new
  release must carry a file called exactly `Driving-Strikers-DC99-Patcher.exe`.
- The fps/connection numbers are off unless the title screen code is entered.

## Disc 11, guess test (Dec 30, branch guess-test only)
- Modem was still poor on Adam's console and the guessing was visible even by BBA. Y while paused now switches what is guessed:
  EVERYTHING (as disc 10), ONLY MY CAR (others and the ball as they really were, a little late; the ball moves up to "now" when
  we're about to touch it) or NOTHING. Always starts on EVERYTHING; not saved. The connection numbers are always on.
- Simulated modem, two players: other cars slide 20 -> 5 units a second, hops about 20 -> 3 (45 s).
- Research: 2K's basketball ran in lockstep. The button delay would be about that of NOTHING, so NOTHING shows how lockstep would feel.
- No server change.
