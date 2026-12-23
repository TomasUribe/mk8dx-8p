# Hardware test procedure

One build, one boot, one result. Bring back the files, not a summary.

## Before the run

0. Once, before the first run: back up the MK8DX save with JKSV or Checkpoint.
   The mod writes no save data itself, but the game may save menu choices made
   while the mod is active.
1. `scripts/build.sh && scripts/deploy-sd.sh "/media/$USER/SWITCH SD"`
2. Check `sd:/mk8dx-8p/config.txt` holds the flags for this run. It's created
   on first launch with `unlock split4 trace`.
3. Eject the card, boot **emuMMC CFW**, stay offline.

After any run: `python3 -I tools/analyze_run.py hardware-runs/<run folder> [capture.mp4 [players]]` prints the facts
(log: version, flags, load hang detection, hud58 / grid58 / load guard lines; capture: per-cell update rates and
frozen stretches). For a stock 4-player capture add `4`. See PROTOTYPE.md.

## Automatic test (no 8 controllers needed)

The mod plays by itself: eight virtual controllers walk through the menus, race, pause, quit and go on to the next test. One real controller
(or the console in the hands) is enough, and nobody has to touch it.

1. Back up the MK8DX save (JKSV or Checkpoint). Boot emuMMC, stay offline. Charger or dock connected.
2. Put the test on the card, one of:
   - card in the PC: `scripts/build.sh`, then `scripts/deploy-sd.sh --config configs/hwtest.txt "/media/$USER/SWITCH SD"`
   - `scripts/pack-hwtest.sh` makes a zip: unpack it into the root of the card and overwrite.
3. Start Mario Kart 8 Deluxe, pick the user if asked, and put the controller down. After about 20 seconds the title screen opens by itself.
4. Watch (or film the screen). Capture saves a picture, held down the last 30 seconds. All eight tests take about 25 minutes:
   4 players, 8 players, 5, 6, 7, Balloon Battle with 8, 2 players (after a look at the 8-player screen), a whole race with 8 and the next one.
5. If the game crashes, or the picture stands still for more than 3 minutes: close the game and start it again. The test notes where it died and
   goes on with the next one (after a hang in a race load the load guard switches the newest part of the mod off and the same test is tried again).
6. It is over when the main menu stays still for a minute and your own controller works.

Hold **+ and -** for 2 seconds to stop it at any time. To run it again, start the game anew and hold them on the title screen or in the main menu.

Bring back everything in `sd:/mk8dx-8p/` that ends in `.txt` (`scripts/collect-run.sh` does it, with the crash reports). `hwtest-report.txt` is the
result: PASSED / FAILED per test, pictures per second, memory, where it died. `hwtest-log-*.txt` are the logs of the starts that died.

What it can't tell, and people have to look at: does it look right, does the sound fit, is it smooth enough to play, rumble (off in this test),
motion steering, real controllers 5-8 (wireless, single Joy-Cons), the system's controller screen (the test skips it).

Afterwards, back to normal play: `scripts/deploy-sd.sh --config configs/play-dual8.txt "/media/$USER/SWITCH SD"`, or delete the line `hwtest` from
`sd:/mk8dx-8p/config.txt` and the `#` before `rumble58`. (Once the test is over the mod plays normally even without that.)

## Run 25 (0.11.0): the next run: eight real views

```bash
scripts/build.sh && scripts/deploy-sd.sh --config configs/play-dual8.txt "/media/$USER/SWITCH SD"
```

The first console run with eight real views (no time sharing), players 5-8's 3D podiums and their own HUDs. Everything below works in the
Eden emulator; memory and frame rate on the console are the open questions.

1. Start the game and stay in the main menu for 15 seconds. If the game dies here, start it again: the boot guard switches the 3D podiums off.
2. Multiplayer -> 5 players -> VS Race. Do players 1-5 each move their own cursor? Does player 5's kart stand on its podium?
3. Race. Does it load? Are all five pictures live, with the leader's camera in the empty cell? How smooth is it? Player 5: drive, drift, use an
   item, look back; then pause with Plus. Does every player have a panel in their column, and do L / Y / R change only their own?
   Move to Resume with player 5's controller. Then pause again and quit, and start another race.
4. The same with 8 players (or as many as there are controllers for).
5. If there are single Joy-Cons: hold one sideways as player 5 or later and try the menus, the race and the pause menu
   (their letters should be SL / d-pad / SR; the controller screen must not come up).
6. Rules page: "No COM", then a race with 5 or more players.
7. In players 5-8's pictures: drift sparks, boost flames, Lakitu's lap sign, the finish flag, and ink when a Blooper hits them. Do these slow the
   race down?
8. Character screen: do players 5-8's characters speak and wave when picked? Move one of players 5-8 onto the Mii cell and race with it.
9. Pause, player 5 or later presses Y (motion control), resume, tilt the controller: does the kart steer the right way? Also on a mirrored course.

If a race never loads, close the game and start again: the load guard switches the eight real views off first. Bring back
`sd:/mk8dx-8p/log.txt` whatever happens.

## Run 24 (dual8): all 8 players pick on one screen (the Switch 2 select screens)

`scripts/build.sh && scripts/deploy-sd.sh --config configs/play-dual8-60.txt "/media/$USER/SWITCH SD"` (the views switch every frame: ~30 pictures per player in the
emulator; if shared cells freeze or flicker, try `play-dual8-smooth.txt`, then `play-dual8.txt`). Verified in the Eden emulator for 5, 6 and 8 players
(STATUS.md 2026-10-30); console untested. Fallback: `configs/play.txt` (two select rounds, also emulator-verified).

1. Connect 5-8 controllers. Multiplayer -> 5-8 players -> VS Race (the system controller screen as usual).
2. Character screen: players 1-4 are the top two rows, players 5-8 the bottom two (red, blue, purple, orange). Every player moves their own cursor and
   presses A. Note: does every controller move only its own cursor? Does player 5-8's A lock their pick? What does B do for players 5-8?
3. Kart parts: same; players 5-8's strips in the lower rows, "Ready!" when done. Then rules / course / race as usual.
4. In the race: do players 5-8 have the character and kart they picked?
5. Bring back `sd:/mk8dx-8p/log.txt` whatever happens (lines `dual8:`).

Smoother races: `configs/play-dual8-smooth.txt` (same, `block=2 hide=1`): each shared view gets ~15 new pictures a second instead of ~10 (emulator,
8 players: 14-15 per player in every cell, no wrong pictures). The console takes a picture every other frame in 3-4 player split; if one half of a cell
freezes, press Plus on controller 5 (shifts the frame pairs by one). Note which config looked smoother. 15 a second is the most time sharing can give on
Switch 1 (Switch 2 draws 30 per player; a Switch 1 drawing 8 real views would land near 15 too, see STATUS `layers58`).

Known gaps: players 5-8 get a large character picture where the podium is (not a 3D kart: the four 3D podiums belong to players 1-4); players 5-8's selected-part boxes are shown (their colours). B on pads 5-8 un-confirms
that player; B on pads 1-4 leaves the screen as usual (players 5-8 follow).

## Run 22 (0.9.11): the next run (a working-prototype attempt plus probes)

`scripts/deploy-sd.sh --config configs/run22.txt "/media/$USER/SWITCH SD"`. (`configs/run22.txt` = `run21.txt` +
`selprobe` + `frametrace`; `configs/run21-nohud.txt` / `configs/test8.txt` are the fallbacks without the player 5-8 HUD.)

1. Start the game, go **slowly** through the menus with 5 players: title select -> players -> character -> parts ->
   rule -> course (`selprobe` logs every page: SELECTION-PLAN.md).
2. If the race load hangs, close the game and start again; the load guard drops the newest feature (the log says
   `loadguard: stage N`; stage 1 = no player 5-8 HUD). Repeat until it loads. Bring the card back whatever happens.
3. If it loads: drive players 1 and 5 for ~30 s. Players without a controller (5 and up) drive themselves
   (`vpad58`) and get random characters / karts (`randpicks58`); connect real controllers to drive them. Note: does any
   view freeze or flicker? Do players 5+ have a HUD of their own (position, coins, item)? The bottom row is centred;
   is the centre line gone? Pause once.
4. Quit. Afterwards: `tools/frametrace_flags.py hardware-runs/<run>/log.txt` (bits that alternate every frame = the
   game's every-other-frame rhythm); the `ui:` lines (menu flow); the `hud58: view N probe` lines (does the game
   rewrite a HUD root pane's visible flag?).

Earlier probes and variants: `configs/bisect-run21.txt` with `scripts/deploy-sd.sh --bisect ...` tries five configs
on five game starts (results in `sd:/mk8dx-8p/bisect-results.txt`).

## Run 18 (0.9.0): HUD for player 5, flicker-free pairing (replaces run 17)

Same setup (5 players, VS Race, record, player 5 = Yoshi). New: player 5
should have a HUD (position, item box, coins and lap) in the right half of
player 1's quarter. Controller 5: **Plus** shifts the pairs, **Minus**
switches blank58.

1. `scripts/deploy-sd.sh --config configs/run18.txt "/media/$USER/SWITCH SD"`
   (deploy-sd also installs the 0.9.0 build).
2. Race ~15 s: does player 1's quarter flicker? Is there a HUD in player 5's
   half? Whose position / coins does it show?
3. Pick up an item with player 5: does the item box in player 5's half show
   it (and player 1's box not)? Use it.
4. Press Plus a few times, ~5 s apart (flicker?), then pause / unpause 2-3
   times.
5. Finish the race if you can (what happens to both HUDs at the goal and on
   the results screen?).
6. Quit, power off, card back.

The layout is now Switch 2's (`grid58`): with 5 players a 3 × 2 grid,
players 1-3 on top, 4-5 below, bottom-right cell empty. Does every player
get an equal cell? What's in the empty cell?

If the game crashes when the race starts, deploy `configs/run18-nohud.txt`
instead (same as run 17) and run steps 2 and 4.

## Run 17 (0.8.1): blank58 (no flicker for either pairing?)

Same setup (5 players, VS Race, record, player 5 = Yoshi). `blank58` starts
on. Controller 5: **Plus** shifts the pairs, **Minus** switches blank58.

1. `scripts/deploy-sd.sh --config configs/run17.txt "/media/$USER/SWITCH SD"`
2. Race ~15 s: does player 1's quarter flicker? Do the halves look smooth
   enough?
3. Press Plus a few times, ~5 s apart: does any of them bring the flicker
   back?
4. Pause and unpause 2-3 times: flicker after any of them?
5. Press Minus (blank58 off): compare (it may flicker now; Plus fixes it as
   before). Minus again to switch it back on.
6. Quit, power off, card back.

## Run 16 (0.8.0): automatic pair lock

Same setup (5 players, VS Race, record, player 5 = Yoshi). Controller 5:
**Plus** shifts the frame pairs (run 15: toggles the flicker), **Minus**
switches the automatic lock on / off (starts off).

1. `scripts/deploy-sd.sh --config configs/run16.txt "/media/$USER/SWITCH SD"`
2. Race ~15 s after the start without pressing anything.
3. Press Plus, ~5 s, Plus again, ~5 s (gives clean and flickering stretches
   to compare in the log).
4. Press **Minus** (auto lock on). If it flickers, does it stop by itself
   within a second?
5. With the lock on: pause and unpause 3-4 times, and press Plus once or
   twice. Each time: does the flicker come back, and does it go away by
   itself?
6. Quit, power off, card back.

## Run 15 (0.7.6): when does the shared quarter flicker? (frametrace)

Same setup as run 14 (5 players, VS Race, record; player 5 = Yoshi). The
mod now records the order of the game's frame steps in a few short windows
and writes them to the log **while the game is paused**, so pausing is part
of the test.

1. `scripts/deploy-sd.sh --config configs/run15.txt "/media/$USER/SWITCH SD"`
2. Start the race and wait ~20 s after the karts start moving. Note whether
   player 1's quarter flickers between player 1 and player 5.
3. Pause, wait ~3 s (the log is written now), unpause. Flicker or not?
4. If it flickers, press **Minus** on controller 5 once. Does it stop? Note
   it either way (each press is logged).
5. Repeat the pause / unpause two or three more times, noting flicker after
   each.
6. Quit, power off, card back.

## Run 14 (0.7.4): whole track in shared quarters, pause-proof

Same as run 12b/13 (5+ players, VS Race, record; player 5 = Yoshi).

1. `scripts/deploy-sd.sh --config configs/run14.txt "/media/$USER/SWITCH SD"`
2. Watch the course intro (should no longer flicker), then drive player 5 a
   full lap: is the whole track there in player 5's half?
3. Pause and unpause a few times. If the two halves start flickering between
   the two players, press **Minus** (or Plus) on controller 5 once: it shifts
   the frame pairs by one (the log notes each press).
4. Quit, power off, card back.

## Run 13 (0.7.3): course visibility and a HUD for player 5

Same as run 12b (5+ players, VS Race, record; player 5 = Yoshi). New:
player 5's half should show the whole track (run 12b: a piece was missing)
and have its own HUD (rank, coins, item) in the right half of the quarter.

1. `scripts/deploy-sd.sh --config configs/run13.txt "/media/$USER/SWITCH SD"`
2. Drive player 5 around the whole lap; look for missing track pieces in
   either half, and at both halves' HUD (correct player? flickering numbers?).
3. Quit, power off, card back.

Variants: `configs/run13-cam.txt` (only the early camera; HUD as before),
`configs/run13-target.txt` (only the view target following the half).

## Run 12b (0.7.2): screens for players 5-8 (shared quarters)

Quarter i shows player i in its left half and player i+4 in its right half,
for every player 5-8 in the race (5 players: only player 1's quarter is
split; 8 players: all four). The halves take turns every two frames, so each
updates ~15 times a second (choppier than the rest). Players 1-4 keep their
HUD in their half; players 5-8 have none yet. Player 5 is **Yoshi**
(`p5=yoshi`).

1. From the project folder, with the card mounted:
   `scripts/deploy-sd.sh --config configs/run12.txt "/media/$USER/SWITCH SD"`
2. As many controllers as you have (5+), pick that many players, **VS Race**.
   Record.
3. Drive player 1 and player 5 (and any others) and look at the split
   quarter(s): left half = player i, right half = player i+4? Swapped? The
   same kart in both? Does a half flicker between two karts?
4. Quit, power off, card back to the PC.

If it's wrong, the matching variant (deploy with `--config`, same steps):

| what you see | try |
|---|---|
| each half flickers between two karts | `configs/run12-even.txt` |
| right players, wrong sides | `configs/run12-flip.txt` |
| the same kart in both halves, or a crash | `configs/run12-bind.txt` |
| works; try a HUD for the right halves too | `configs/run12-hud.txt` (experiment) |
| (diagnostic) switching every frame | `configs/run12-fast.txt` |

## Run 11 (0.5.5): items for player 5

1. From the project folder, with the card mounted:
   `scripts/deploy-sd.sh --config configs/run11.txt "/media/$USER/SWITCH SD"`
2. Same setup: 5 controllers, **5 players**, **VS Race**. Record.
3. With controller 5: pick up item boxes and use them with **L** (ZL too).
   Try a banana or shell: tap L, and hold L then release; hold the stick
   **down** while using a shell (throw backwards), **up** with a banana
   (throw forwards).
4. Quit, power off, card back to the PC.

## Run 10 (0.5.4): kart 5 as a human kart (items), alt4 paced by shown frames

1. From the project folder, with the card mounted:
   `scripts/deploy-sd.sh --config configs/run10.txt "/media/$USER/SWITCH SD"`
2. Same setup as before: 5 controllers, **5 players**, **VS Race**. Record.
3. In the race, drive kart 5 with controller 5 and:
   - pick up item boxes and press **L** (or ZL): is the item used now?
   - bottom right: does it still follow kart 5, and do **both halves** of that
     quarter update in turn now?
   - does kart 5 feel like player 1's kart (same speed / handling)?
4. Quit, power off, card back to the PC.
5. If the game crashes when the race loads, redo it with
   `configs/run10-cam58.txt` (run 9's setup plus the new alt4 pacing).

## Run 9 (0.5.3): player 4's view follows kart 5 with a real camera

1. From the project folder, with the card mounted:
   `scripts/deploy-sd.sh --config configs/run9.txt "/media/$USER/SWITCH SD"`
2. Same setup as runs 7–8: 5 controllers (controller 5 = a full controller),
   **5 players**, **VS Race**, CPUs on. Record the screen.
3. In the race, drive kart 5 with controller 5 for at least 20 s.
   - Bottom right (player 4): does it now show **kart 5 from behind**, like a
     normal player view, following it while you drive?
   - Bottom right: do **both halves** update now (left and right in turn)?
4. Quit, power off, card back to the PC.

## Run 8 (0.5.2): camera probe, alt4 per drawn frame, copypicks at the setters

1. Mount the card on the PC (hekate USB), then from the project folder:
   `scripts/deploy-sd.sh --config configs/run8.txt "/media/$USER/SWITCH SD"`
2. Same setup as run 7: 5 controllers (controller 5 = a full controller),
   **5 players**, characters for players 1–4, **VS Race**, CPUs on.
   Recording the screen again (Switch Frame Tap) is the best evidence.
3. In the race:
   - For the first ~10 s **don't touch controller 5**; then drive kart 5 with
     it for at least 20 s (the camera probe compares kart 5's position with
     its camera's).
   - Bottom right (player 4): do **both halves** now show a moving picture,
     the left and right half updating in turn?
   - Which character and kart does **kart 5** have? Player 1's would be the
     expected result.
4. Quit, power off, card back to the PC.

## Run 7 (0.5.1): view and character experiments

1. Mount the card on the PC (hekate USB), then:
   `scripts/deploy-sd.sh --config configs/run7.txt "/media/$USER/SWITCH SD"`
2. Connect 5 controllers (controller 5 = a full controller), launch Mario Kart,
   pick **5 players**, characters for players 1–4, **VS Race**, CPUs on.
3. What to look at and write down:
   - Are the 4 views **narrow columns** (left half of each quadrant)?
   - Does **player 4's view show kart 5** (the kart controller 5 drives)?
   - Player 4's view alternates between the left and right half of its
     quadrant every frame: do both halves show the game (a bit choppy), or
     does one half **flicker black**? A phone video of that quadrant helps.
   - Does kart 5 have **player 1's character and kart**?
4. Drive a bit with controller 5, quit, power off, card back to the PC.
5. If the game crashes or misbehaves, try `configs/run7-views-only.txt` and
   `configs/run7-racers-only.txt` separately (same steps).

## Run 6 (0.4.0): first driving test

1. With Mario Kart closed, connect your controllers so that **controller 5 is
   a full controller** (Pro Controller or a Joy-Con pair). Players 1–4 can be
   anything. Pressing a button on an already-paired controller connects it.
2. Launch Mario Kart, pick **5 players**. If the controller screen appears,
   connect players 1–4 there; afterwards press a button on controller 5.
3. Pick characters for players 1–4, start a **VS Race** with CPUs on.
4. **Controller 5 should now drive kart 5** (the 5th racer; it has no screen
   of its own yet, so watch the map or find it on someone's view):
   hold A to accelerate, steer with the left stick, B to brake, R to hop/drift,
   L to use an item. Say whether a kart reacts.
5. On a **full controller among players 1–4**, press A, B, X, Y, L, R, ZL, ZR
   one at a time, then the stick left/right/up/down (this checks the
   full-controller button table).
6. Quit the race, back to HOME, power off, card to the PC.

## Run 5 (0.3.1)

1. HOME → Controllers → Change Grip/Order. Connect **5 separate controllers**:
   each player needs their own entry with its own player light (a Joy-Con
   pair held together counts as **one**; hold single Joy-Cons sideways to make
   them separate). Make sure controllers 1–4 are all connected.
2. Launch Mario Kart, pick **5 players**.
   - If you go straight to character select: good.
   - If the controller screen appears, connect players 1–4 there. After it
     closes, press a button on controller 5 to wake it up again.
3. Pick characters for players 1–4, start a **VS Race** with CPUs on.
4. During the race, on **controller 1**, press each of these once, about a
   second apart: A, B, X, Y, L, R, ZL, ZR, then the stick fully left, right,
   up, down, then hold A and R together (a drift).
5. Then on **controller 5**: press A, B, L, R a few times.
6. Quit the race, back to HOME, power off, card to the PC.

## Run 4 (0.3.0)

1. HOME → Controllers → Change Grip/Order: connect **5 or more controllers**.
   Remember which one is controller 1 and which is controller 5.
2. Launch Mario Kart, pick **5 players**. The 4-player controller screen
   should now be skipped. Pick characters for players 1–4, start a **VS Race**
   with CPUs on.
3. During the race, on **controller 1**, press each of these once, about a
   second apart: A, B, X, Y, L, R, ZL, ZR, then push the stick fully left,
   right, up, down, then hold A while holding R (a drift).
4. Then on **controller 5**: press A, B, L, R a few times.
5. Quit the race, back to HOME, power off, card to the PC.

## Run 3 (0.2.0)

1. Before launching the game: HOME → Controllers → Change Grip/Order. Connect
   **5 or more controllers** (each Joy-Con held sideways counts as one). Note
   which one is number 5 (the player lights show the number).
2. Launch Mario Kart, pick **5 players**. The game now behaves like 4
   players: expect a 4-player controller screen and character select. Set up
   players 1–4 and start a **VS Race** with CPUs on (not "None").
3. During the race, on controller 5: hold A for 2 seconds, then B for 2
   seconds, then press the item button (L or R) a few times.
4. Finish or quit the race, back to HOME, power off, card to the PC.

## Run 1 (M1)

1. Launch Mario Kart 8 Deluxe. If the game doesn't start or closes with an
   error at launch, note the error code and skip to "After the run".
2. Have **5 or more controllers** ready if you can (Joy-Con count individually).
   Fewer is fine; note how many.
3. Title screen → the multiplayer player-count choice → pick **5**.
4. Write down what appears at each step: the controller screen (how many
   slots?), character select (how many cursors?), and the first error or freeze.
   A phone photo of anything unusual helps.
5. If it gets to a race, drive a little and note how many views appear.
6. If the game closes with an error, press OK, then go back to HOME.
7. Optional second boot: edit `config.txt`, remove `split4`, repeat with 5
   players. One change per boot.

## After the run

Power off, put the card in the PC, then:

```bash
scripts/collect-run.sh "/media/$USER/SWITCH SD"
```

It copies `sd:/mk8dx-8p/log*.txt` and MK8DX crash reports
(`atmosphere/crash_reports/*_0100152000022000.log`) into
`hardware-runs/<timestamp>/`. Do this before launching the game again, because
each launch rotates `log.txt` to `log.prev.txt`.

## Undo

`scripts/deploy-sd.sh --uninstall` (or delete
`atmosphere/contents/0100152000022000/exefs/`). The stock game comes back on the
next launch. Restore the save backup from step 0 if anything looks off.
