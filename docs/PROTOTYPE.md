# Where the prototype stands (2026-10-30)

**Test this on the console now:** `scripts/build.sh && scripts/deploy-sd.sh --config configs/play.txt "/media/$USER/SWITCH SD"`, play offline, pick 5-8 players in Multiplayer -> VS Race. Players 1-4
pick, then pads 5-8 pick in a second round of the same screens (`sel58`), then the Switch 2 grid race (3 x 2 for 5-6 players, 4 x 2 for 7-8) with a HUD per cell and `vpad58` driving players
without a pad. Verified end to end in the Eden emulator for 5, 6 and 8 players (STATUS.md, 2026-10-30). If a race load hangs the load guard drops features by itself; bring `sd:/mk8dx-8p/log.txt` back.
**Switch 2 style select screens:** `configs/play-dual8.txt` (`sel8` + `dual8`): all 8 players pick character and kart on one screen at the same time, players 5-8 in the
lower rows with their own cursors and Switch 2 colours. Emulator-verified for 5, 6 and 8 players; console untested (TESTING.md run 24).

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

- Game won't load a 5-8 player race: `loadguard.txt` / `guardstage.txt` on the card (stage 1 hud58, 2 grid / steady /
  blank, 3 all shared views); `scripts/deploy-sd.sh` resets it.
- Stock game: `scripts/deploy-sd.sh --uninstall` (removes the mod, keeps the config and logs).
- Bisecting several configs on one card trip: `scripts/deploy-sd.sh --bisect configs/bisect-run21.txt ...`; the
  results are in `sd:/mk8dx-8p/bisect-results.txt`.
