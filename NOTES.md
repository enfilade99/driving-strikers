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
