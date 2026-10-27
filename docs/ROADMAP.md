# Roadmap

Each milestone ends with a hardware run and a verbatim log/crash report.

## The approach (changed after run 2)

The game assumes "at most 4 local players" in many independent places: a pool
of exactly 4 controller objects, slot accessors that return NULL above index 3,
4-entry arrays inside the race settings struct, `CharaM4`, `RaceView0..3`, the
4P HUD. Raising every limit means growing fixed-size structs in place. That's
dozens of hardware cycles and still fragile.

So: **8 players = the game's own 4 local players + 4 CPU karts driven by
controllers No5–No8.** A VS race already runs 12 karts; with 4 humans, 8 are
CPUs. The menus, settings, controller pool and players 1–4's HUD stay stock.
The mod has to:

1. Feed controller input into 4 chosen CPU karts instead of their AI output.
2. Give those karts cameras and screen space (the hard part).
3. Give them the basics a human gets (item use, a minimal HUD).

## M1: menu unlock *(done, runs 1–2)*

5–8 can be picked in the title menu (`unlock`, `split4`). Picking 5 used to
crash in the controller pool (run 1) and the local-slot accessors (run 2).

## M2: a stable 4+4 race and the data to build on *(done, runs 3–5)*

- `cap4`: picking 5–8 runs the game as 4 local players.
- `npad8`: keep controller slots No1–No8 alive (the game narrows to No1–No4).
- `probe`: log the kart table (which indexes are humans, which are CPUs) and
  button changes on controllers No5–No8 during the race.
- Done when: a race starts after picking 5–8, and presses on controller 5 show
  up in the log.

## M3: controllers drive CPU karts *(done, run 6, 0.4.0)*

- Find the kart input struct: what a local player's pad is turned into each
  frame (steer, accelerate, brake, drift/hop, item, look back), and where the
  AI writes the same thing (`KartDirector::CalcAI` → AI units, `13FA00`).
- For CPU karts 4..N-1 (or whichever indexes the probe shows), skip AI and
  write pad No5–No8 into that struct.
- Check items: do CPU karts honour an item button, or is item use decided only
  by AI?
- Done when: a 4+1 race where player 5 drives a kart with controller 5 (seen
  only by the existing cameras for now).

## M4: character choice for players 5–8

Found (see RE-NOTES "Racers"): racer configs 4–7 can be overwritten before the
racer manager's load phases; the game then loads the right models itself.
`copypicks` (0.5.1) is the first step (players 5–8 mirror 1–4). Next: a second
pass of the 4-player character/kart screens driven by controllers 5–8, writing
configs 4–7.

- First: players 5–8 drive whatever CPU character the game picked.
- Then: let them choose (a second pass of the 4-player character screen, or a
  small mod menu).

## M5: 8 viewports

See DESIGN-8VIEWS.md for the engine structure and the options (alternate
frames first). Run 7 tests view retargeting, half-width views and pixel
persistence.

The core of the project. The race renders `RaceView0..3`, one camera per local
player. Candidate approaches:

1. **Two views per layer slot**: keep the 4 layers, give each two cameras and
   two sub-viewports.
2. **Alternate frames**: players 1–4 on even frames, 5–8 on odd frames, each
   into its half of the screen.
3. Reuse the spectator/replay camera logic (it can follow any kart) for karts
   5–8.

Needs: the camera object per view, its viewport/scissor (`nvnCommandBufferSetViewport(s)`
callers), render target sizes, per-view culling.

## M6: HUD for 5–8

Reuse the 4P layout per extra view, or draw a minimal HUD (position, lap, item).

## M7: performance

4P already runs at 30 fps on Switch 1. Levers: Horizon OC (installed on the
test console), lower per-view resolution, LOD bias, fewer effects, 30 fps cap.

## M8: polish

Results/standings naming players 5–8, pause, cups, battle mode, teams.

## Ground rules

- Every offset lives in `game.hpp` with the instruction expected there;
  `tools/check_sites.py` verifies them on the PC and the mod verifies them
  again on the console before patching.
- Each risky feature sits behind a `config.txt` flag, one variable per test boot.
- Each hardware run goes into `docs/STATUS.md` with evidence and confidence.
