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
