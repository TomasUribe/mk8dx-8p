# Where the prototype stands (2026-12-24, mod 0.12.1)

## Proven on the console (automatic test of 0.12.0, docked, 8 of 8 passed)

- 2-8 player VS races, an 8-player battle, a whole 8-player race with results and the next race; pausing and quitting by any player.
- Eight views and the 8-kart select screen fit in memory. 59-60 logic steps/s; 5 and 6 players 60 pictures/s, 7 59, 8 57-60.

**Test this on the console:**

```bash
scripts/build.sh && scripts/deploy-sd.sh --config configs/play-dual8.txt "/media/$USER/SWITCH SD"
```

Play offline, pick 5-8 players in Multiplayer -> VS Race. Bring `sd:/mk8dx-8p/log.txt` back whatever happens.

## Looked at in the Eden emulator (strict mode: a bad memory access stops the game, as on a console)

- 5-8 players pick character and kart on one screen at the same time; players 5-8's karts stand on their platforms.
  All eight can choose a character's colour. With 5 or 6 players the screens have three rows, as on Switch 2.
- Eight real views in the Switch 2 grids with a HUD each: item box, place, coins / lap on Switch 2's sides, player colours, minimap rings;
  the leader camera in the spare cell with 5 / 7 players.
- Players 5-8: characters speak when picked, Miis, motion steering, the Blooper in front of their karts, an 8-slot controller screen.
- Items, pause menu, rumble calls, the finish and the results for all eight; "No COM" races.

## Unknown until a console run

- A game with **eight real controllers**, and the frame rate in handheld mode.
- The **on/off app** (0.12.0): tested on the PC and in Eden only.
- Players 5-8's **assist buttons on the parts screen** (0.12.1): Eden only.
- What single sideways Joy-Cons feel like for players 5-8 (the mapping is unit-tested only).

## If something goes wrong

- If the game stops twice in a row during startup or a kart reload, the next start disables the extra 3D podiums.
  If players 5–8 see an empty platform or a coin, stay in the menus for at least 10 seconds, then restart the game.
- A race never loads: start it again. After two in a row the load guard switches the eight real views off (players 5-8 then have no effects such as drift sparks), then
  older features (`loadguard:` in the log). Finish loading one race that way and restart the game: everything is back on.
- `scripts/deploy-sd.sh` resets both guards at once. Stock game: `scripts/deploy-sd.sh --uninstall`.
- If wide mode is too heavy: `configs/play.txt` is the time-shared setup that has run on the console in parts.

---

# Earlier state (2026-10-27, mod 0.9.9)

Read this first when you come back. Details per run are in STATUS.md, how to run tests in TESTING.md.

## What works (proven on the console)

- 5-8 players in the title menu; the game runs as 4 local players plus 4 CPU karts driven by controllers 5-8
  (human karts: player stats, items, horn).
- Players 5-8 share a render slot with players 1-4 (time-sharing, `views58`); both players are visible and live.
- The Switch 2 grid (`grid58`): 3 x 2 cells for 5-6 players, 4 x 2 for 7-8 (run 18, 5 players).
- Character / kart picks for players 5-8 from the config (`p5=yoshi/...`), proven.
- The whole track is visible in the shared views (`noclip58`), no flicker while loading.

## What is built but not proven (needs a hardware run)

- **Freeze / flicker of shared views.** `blank58` + `steady58` (0.9.4): each half is held three frames, one of
  two shown frames is always the game's capture frame. Run 18: the 2-frame version froze one half in one
  pairing. Plus on controller 5 shifts the pairing by hand.
- **HUD for players 5-8** (`hud58`): an extra RaceView page per shared quarter, switched per frame through the
  layout root panes. Runs 18-19: the page was created but showed player 1's HUD. **Runs 20-20c: the race load
  hung** with this code (cause unknown; 0.9.8 gates the per-frame code to a live race, 0.9.9 changes nothing
  here). The load guard switches it off by itself after a hang.
- **Centred bottom row** (5 and 7 players, 0.9.9), hidden vertical divider for 5-7 players.
- **Virtual pads** (`vpad58`, `vmirror58`) and **random picks** (`randpicks58`) (0.9.8).

## What is missing

- In-game character / kart selection for players 5-8 (only config / random picks).
- A camera in the spare cell (5, 7 players): black on purpose; a fifth picture costs a player's update rate
  (see RE-NOTES "The 3-player layout's 4th cell").
- A colour per player 5-8 in the HUD (they use players 1-4's), the results screen for 5-8.
- Update rate: shared views get ~10 new pictures a second with `steady58`, unshared ~30 (Switch 2 draws 30
  everywhere). That is the "sloppy" look.

## Next hardware session (in order)

1. Eject, put the card in the laptop, deploy (`scripts/deploy-sd.sh --config configs/run21.txt "/media/$USER/SWITCH SD"`).
2. Start a 5-player VS Race. If it hangs while loading, close the game and start again: the load guard drops the
   newest feature (the log says `loadguard: stage N`) until it loads. Bring the card back whatever happens.
3. If it loads: freeze, flicker, HUDs, the centred layout, what players 5+ do with the virtual pad.
4. `tools/analyze_run.py hardware-runs/<run> [capture.mp4]` summarises a run: log facts (version, flags, hang
   detection, hud58 / grid58 / guard lines) and, with a capture, per-cell update rates and frozen stretches.

## Recovery

- Game won't load a 5-8 player race: `loadguard.txt` / `guardstage.txt` on the card (stage 1 wide mode, 2 hud58,
  3 grid / steady / blank, 4 all shared views); `scripts/deploy-sd.sh` resets it.
- Stock game: `scripts/deploy-sd.sh --uninstall` (removes the mod, keeps the config and logs).
- Bisecting several configs on one card trip: `scripts/deploy-sd.sh --bisect configs/bisect-run21.txt ...`; the
  results are in `sd:/mk8dx-8p/bisect-results.txt`.
