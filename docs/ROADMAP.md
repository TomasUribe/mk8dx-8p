# Roadmap

Each milestone ends with a hardware run and a verbatim log/crash report.
Milestones are ordered so that each one is testable on its own. Estimates are
rough; the rendering work (M5) is the big unknown.

## M1: menu unlock and tracing *(built, untested)*

- Skip the "Switch 2 only" dialog for 5–8 players (`unlock`).
- Give 5–8 players the 3–4 player split setup (`split4`).
- Log: title-menu decisions, player count + split mode written to the race
  settings, `PlayerMgr::setup`, page transitions with caller offsets,
  `nn::hid::ShowControllerSupport` arguments and result.
- **Question for the run:** how far does the game get with a count of 5–8,
  and where does it fail (log + Atmosphère crash report)?

## M2: 5–8 controllers

Known: the game registers all 8 controller slots plus handheld with HID at boot
(`SetSupportedNpadIdType` with 9 ids, `main+5FBDC8`), and its player manager
iterates 12 slots. The controller-pairing applet is called with the SDK 4.4.0
argument struct, which only describes 4 players.

- Option A: for more than 4 players, skip the applet and assign the controllers
  that are already connected to players 1–N in slot order (pair them first in
  HOME → Controllers).
- Option B: open the applet ourselves with the newer 8-player argument format
  (raw IPC to the applet, as current libnx does).
- Done when: the log shows N distinct controllers mapped to N players, and
  inputs from controller 5–8 reach the game.

## M3: character and kart select for 5–8

Only `CharaS / CharaM2 / CharaM4` layouts exist.

- First pass: players 5–8 get random (or copied) character/kart picks.
- Later: a second 4-player selection round for players 5–8, reusing `CharaM4`.
- Done when: a race starts with 8 local human racers registered.

## M4: race with 8 local racers, 4 views

Get the race logic itself working before touching rendering: 8 local karts,
each driven by its own controller, with only players 1–4 on screen.

- Find where the race builds its racer list from the settings
  (`[settings+0x1FA4]` readers are listed in RE-NOTES) and where views/cameras
  are created per local player (layers `RaceView0..3`, `rc_RaceView_*P_Ml`).
- Clamp view creation to 4 while racer setup uses 8.
- Done when: 8 players finish a race, results show 8 humans.

## M5: 8 viewports

The core of the project. Candidate approaches, in order of preference:

1. **Two views per layer slot**: keep the 4 `RaceView` layers, give each two
   cameras and two sub-viewports (top/bottom halves of its quarter).
2. **Alternate frames**: render players 1–4 on even frames and 5–8 on odd
   frames into the other half of the screen (each view at half rate).
3. New layer slots `RaceView4..7`, if the layer array sizes allow it.

Needs: the camera/view object per local player, its viewport/scissor setup
(look at `nvnCommandBufferSetViewport(s)` callers), render target sizes, and
per-view culling/LOD.

## M6: HUD for 8

No 8P HUD layout exists. Reuse the 4P layout per view at half scale, or a
minimal HUD (position, lap, item) drawn by the mod.

## M7: performance

4P already runs at 30 fps on Switch 1. Levers: Horizon OC (already installed on
the test console: `atmosphere/kips/hoc.kip`), lower per-view resolution, LOD
bias, fewer effects in 8P, 30 fps cap. Measure frame time per stage in the log.

## M8: polish

Pause and results screens for 8, team modes, battle mode, menus that show 8
names, more than one race in a row (cup).

## Ground rules

- Every offset lives in `game.hpp` with the instruction expected there.
  `tools/check_sites.py` verifies them on the PC, and the mod verifies them
  again on the console before patching.
- Each risky feature sits behind a `config.txt` flag, one variable per test boot.
- Each hardware run goes into `docs/STATUS.md`: what was tested, verbatim log
  lines, and the conclusion with its confidence.
