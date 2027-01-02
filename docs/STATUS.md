# Status log (newest first)

## 2027-01-01 (after 0.13.0-beta.14, emulator): the stats window fits; 1-4 players after 5-8 get the game's own layout back

- **The -/+ window was cut off with 7 and 8 players** (dmagal1252-cmyk, GitHub issue 3, with the sizes, tried on a console): `FitStats` shrinks `N_Parameter_All_00` towards the banner, 75 % with four rows,
  92 % with three.
- **With 1-4 players after 5-8 in the same session the small layout stayed**: names and part strips over the karts (found in the test of the window; nobody had reported it). Players 1-4's page is the game's
  own and stays open. `KeepPlaces` remembers the 28 panes `Arrange` moves before the first time, `PutPlacesBack` puts them back when the page is shown to 4 or fewer.
- `stats.sh "4 8 4 6 3"` (one session, character and parts screen, window open): 4 and 3 players look like the first 4, 0 bad accesses. `full3.sh` and `again.sh`: all passed.

## 2027-01-01 (after 0.13.0-beta.14, emulator): the two beta 13 logs; less work for the HUD in every step

- **Logs of beta 13** (aaaaaaaaaaaaaaaaaaaa, stock clocks, 8 players, course 83; semsem, 7 players): no error, no refused or dropped sound, no lost log line. semsem's picture is the
  character bug beta 14 fixes. `drive58: kart[4] is not a CPU kart` at a race's end is harmless: the menu's karts, in every healthy log too.
- **At stock clocks 8 players leave little room**: 14.9 ms of 16.7 a step on average (118 catch-up steps in 5810 pictures). The Paris Promenade slowdown they describe is not in the log.
- **The HUD's side panes were looked up by name in every step** (`GridSides`: 6 names x 8 players, three only found in battles, so a race searched the whole trees), on the main thread and in catch-up
  steps too. Kept now until the pages go, one player's looked up again each step. In one race, both ways timed on the same steps: 198 -> 13 us; 48000 panes compared, none different.
  That is the emulator on a PC; about 1-2 % of a step, so a small gain, not the end of the slow places.
- `calcprof` counted the menus and the flight over the course as the race: it starts with the race now, and `pace::Part` times the mod's own work (1 = character screen, 2 = views and HUD).
- Measuring trap: with the laptop on battery the same race runs at 33 pictures/s instead of 60. Compare within one run, or check that it is plugged in.
- New scripts: `prof.sh` (a short race that is quit, for `calcprof`), `races.sh` (two races in a row).

## 2027-01-01 (0.13.0-beta.14, emulator): last characters, turning karts, HUD flicker with `redraw60`; Booster Courses

Reported on beta 13 by aaaaaaaaaaaaaaaaaaaa and semsem (GBAtemp, both on a console):

- **Players 5-8 started on Mario after every race** (semsem), players 1-4 on their last character. The screen's setup (4B7AF0) puts each cursor on the pick in the settings (+0x1FB4); the mod cleared
  players 5-8's when it put the kept pages back. They stay now, all of them: with only the characters kept, the karts were asked for with body and tires -1 and never loaded (caught in the test). A pick
  with -1 in it is no longer asked for. `again.sh`: 8 players, a race, Quit, in again: same characters, names and karts; then one cell on.
- **Players 5-8's menu karts turned when players 1-4 pressed "Ready!" or took it back.** Kart 4 + v got kart v's pose with its turn in it. The game keeps one angle per menu controller (+0xDC): still on the
  character screen, 0.009 a step on the parts screen (1495F4), one quick round to the front on "Ready!" (149630). Players 5-8 have the same now, by their own choices (`TurnStep`, `FaceTo`).
- **Places and item circles broke up for single frames, only with `redraw60`.** The HUD's drawing data is in two buffers and each HUD update empties and fills the next one (8BD990, switch at 8BDBC0). A
  catch-up step (`realspeed`, only below 60 pictures a second) is a second update in one picture, so it came back to the buffer the last picture was still being drawn with. All steps of one picture fill
  the same buffer now. Found by reading the code: **the emulator never showed the flicker, so only a console can say whether this was all of it.**
- **The Booster Course Pass is in the emulator now** (the update has the courses, the DLC file only unlocks them). `booster.sh`: 8 players on Paris Promenade with `redraw60`, 0 bad accesses, 42-60 pictures/s.
- Seen on a console, beta 13: the updater in the app works; 30 pictures a second with 8 players is steady apart from heavy places; with `redraw60` 30-50, also with an overclock.

## 2027-01-01 (0.13.0-beta.14, emulator): character screen, players 5-8 stuck and player 8 without a square (GitHub issue 3)

Both reported by dmagal1252-cmyk (console, beta 11), with the lines to look at. Reproduced on beta 13 with `iss3c.sh` (an A and a B key of their own for pads 5-8):

- **Player 5's B with nothing picked stopped all cursors of players 5-8**, but only from the second time the screen was open; the log showed the copied character flow going from state 4 to 6 (leaving).
  The copy's back button (437358) finds its flow when the screen comes: the copy's own the first time, players 1-4's after that. `HoldTransition` knew only the former. Players 1-4's "leave" state then
  looks page 46 up, which is the copy's while players 5-8 are worked on. Now no transition of players 1-4's character or parts page goes through from there.
- **No selection square for player 8 after a screen with 7** (the same for any place that fills up): hidden while nobody plays it, shown again only in one tick after the copy was started. Their fix.
- **And that player's name stayed "----" until the cursor moved**: the game writes a name only then. The name under the dashes is kept and put back.
- Not a bug of ours: when several players press A or B in the very same frame the game serves one (4BA71C returns after the first slot taken back). Seen with one key for pads 5-8.

## 2026-12-31 (0.13.0-beta.13, emulator): players 5-8's views take turns like players 1-4's

With `redraw60` off the game draws players 1-4's views in turns, two a frame, and shows a copy of the others. Players 5-8's were drawn in every frame: six views a frame with 8 players. The game's
function (3CD5C8) gives only views 0-3 a turn; the scene has entries for eight. `AlternateExtraViews` (share.cpp) sets the other four: four views a frame. Asked for by semsem; done because it makes
the frame rate steadier. `full58` in the config brings the old way back. Measured, 8 players, the same course, one run each:

| | new pictures/s, players 1-4 | players 5-8 | pictures/s without the emulator's limit, mean (lowest) |
|---|---|---|---|
| before | 34-35 | 55-57 | 51 (46) |
| now | 36-38 | 36-37 | 61 (48) |

(The counts include what the HUD and effects change over a copied view.) No shimmer: sharpness changes 1.4-1.6 % a frame in every view. 5 and 6 players: 32-35 new pictures/s and 0.4-1.0 % in every view.
With `redraw60` all eight still get every picture (51-54/s). Strict runs passed: races with 4, 5, 6, 7 and 8, 8 with `redraw60`, a 6-player battle. **Not on a console.** The other idea, `mk8dx-8p` inside
`config`, is left out: it makes nothing more stable.

## 2026-12-31 (0.13.0-beta.12, emulator and PC): an updater in the app, shakes and stars of players 5-8, a crash

X in the app looks for a newer release and installs it (asked for on GBAtemp); how it works is in DETAILS.md. Checked:

- On the PC (`tests/run_update_test.sh`): version order, GitHub's list, the settings file, a power cut at every step on the card, damaged and unknown zips, and a real download from GitHub over HTTPS.
- In Eden: beta 10 to beta 11 with the mod on and off, settings kept, quitting in the middle of a download. The files came from a server on the PC over HTTP: this Eden build can't make TLS connections for homebrew
  (`ISslConnection::SetSocketDescriptor` moves the socket into its backend, then finds none: 2123-0103).
- **Not checked: the HTTPS connection on a console.**
- `emu/menu.sh` stood at the main menu for good now and then (three test runs). Not the mod: Eden keeps the last write to a file in its own buffer until the next one, so when all the menu's lines
  went out in one write the script never saw them, while the game waited for a key. Reproduced every time by letting the log writer run every 300 ms; the menu ran at 60 fps and answered. The script moves
  the cursor there, which writes a line. (Its first version never did: `seen` changed the loop's counter.)

From semsem's console report on beta 10:

- **Shaking the controller did nothing for players 5-8** (only R did tricks). The pad's shake detector (7C7F3C) sets four raw buttons, the game's controllers turn them into actions 4-7 and `HumanSource::fill`
  into input bits 0x20-0x100; players 5-8's input is filled by the mod, which left them out. `motion::Update` runs the pad's calc once per race step and maps them through player 1's table.
  Checked: shakes in all four directions arrive for all four; with the bit pulsed for players 5-6 only, they did 2 tricks each over the same jumps where 7-8 did none.
- **No star sound for players 5-8.** A human's own star is music (`BGM_ITM_STAR_STATE_PL`, 83C74), kept for four players; the sound others hear (`.._EN`, AF3E4) is left out for every human. Karts 5-8 had
  neither. They start the second one now (`sounds::Star`), next to their listener like their other sounds. Checked with
  `testitem=8 sndlog`, driven by the CPU and as players.

From GitHub issue 3 (0.12.1, console, the crash report and the registers in log.prev.txt):

- **A crash on the character screen: a bug of the game's own.** 74D70 starts a menu sound; for nine of them (the cursor, decide, the pause menu's) it then notes which one it started, without asking whether
  the sound engine took it. Refused = a read at address 8 (main+75008, x22 = 0). More players = more sounds at once. A refusal returns "no sound" now, as for every other sound (`UiSoundRefused`).
  Checked by refusing on purpose at 74F10: A in the main menu stops the game with a read at 8 without the patch, and goes on with it.
- Not explained from that report: player 7's stick and player 6's buttons "not working properly" (0.12.1); a console with 8 players had no controller trouble on beta 10.

## 2026-12-31 (0.13.0-beta.11, emulator): gliders on the kart parts screen (a console report on beta 10)

A GBAtemp user with 8 players on a console confirmed beta 10: no pause lag, no sound missing, all Joy-Cons work, 30 minutes with `redraw60` and an overclock without a crash. New:

- **Players 5-8 on the glider column folded players 1-4's gliders out again**, also after their "Ready!". Players 5-8's copy of the screen called the menu karts' glider switch (14A038) for its slots 0-3, which are
  karts 1-4. Those calls are dropped now (`MenuKartGliderHook`, as with "picked" / "unpicked"); players 5-8's own gliders go by `GliderView`.
- **Players 5-8's gliders stayed out after "Ready!"**; players 1-4's fold in. `GliderView` asks for the parts flow's slot state (+0x460 + 8k = 3) too.
- Checked with 8 players, by pictures: players 1-4 ready first, players 5-8 ready first, a "Ready!" taken back, back from the rules, back to the characters and in again.
- Open from the same report: with 8 players at stock clocks views 1-4 fall below 30 pictures a second in heavy places while views 5-8 stay at 60.

## 2026-12-30 (0.13.0-beta.10, emulator): start camera, picked characters, pause lag and late panels (semsem's beta 9 report)

semsem confirmed beta 9's four fixes (road arrows, horn, pause cursor, sounds after a finish) on a console. New points, from the log and four videos:

- **Start camera of players 5-8.** `StartSweep` held view 4+v on view v's camera until GO, so kart v's rocket start pulled it along and it jumped back. Now it goes over to the kart's own camera (30 frames)
  as soon as the sweep has arrived behind the kart, about a second before "3". Not before the sweep has been away from there: at the race's first frames both are the same.
- **A character picked before its model was there** (players 5-8): the wave and voice (E1B34) went to the model still on the podium and were cut off by the change. They wait now until the kart was loaded
  for the pick that counts and is idle (at most 600 frames); a pick taken back drops them.
- **Lag at a pause / resume: the mod's own log.** Every line was written and flushed on the game's thread: 110-180 ms after a quiet moment, once 711 ms, in semsem's log. From the 300th frame on the lines
  go into a ring in memory and a thread of its own writes them (`sd_log.cpp`, `GoAsync`); the abort hook flushes. A crash that isn't an nn::diag abort can lose the last 20 ms.
  Once in the tests (a 6-player battle) that thread stopped for good while the game ran on; cause not found, not seen again in at least 6 starts. `Watch` (every frame) hands the writing back to the loggers when
  nothing was written for 3 s, unless the writer is in the middle of a write; tried with a writer that ends on purpose: no line lost.
- **Players 5-8's panels stayed a moment after "Resume" and stood there before the menu at the next pause.** Their page (+0x51E = 1) skips the game's fade (54FC24), which also left the group marked as
  shown, so the next way-in didn't play either. It now closes with the second half of the game's page and fades with it.
- **Sounds "a bit off" for players 5-6.** Checked with `sndlog`: karts 5-6 start the same sounds as karts 2-4, and the race's own (countdown, roulette, rank, lap, final lap, goal) play for them. What was missing:
  everything around them that isn't a player's kart (item boxes, items and hits, computer players going by, the course). The game hears from players 1-4's cameras only. `HearFrom` (75A0E8, every playing
  sound with a place, once per calc and listener) now puts a sound that is nearer to one of players 5-8's cameras than to any listener where a listener hears it the same way; computer players' karts get it for their position.
  That alone was not enough: a source starts its sounds only within its range of a listener (A689C, squared distances +0xEC, the shortest +0x10C). `InRange` counts players 5-8's cameras there. Measured with players 1-4 parked
  and 5-6 driving: such sounds at 0.72 of full volume instead of 0.27, and the item boxes they drive through start their sound now. `sndlog` marks a refused sound "(not started)".

## 2026-12-30 (0.13.0-beta.9, emulator): horn, pause cursor, sounds after a finish (semsem's beta 8 report)

- **Horn together with the item (players 5-8).** The item button is the horn too; the game mutes it in the player's controller while an item is ready or in use (3FC70 sets the mark +0x370 bit 0:
  the first item slot +0x58 says ready, or owner +0x70 >= 0, or +0xD8; 7C8B60 takes the horn bit away, for the rest of that press as well). Players 5-8 have no such controller, and the mod always
  passed the horn (input +7). `drive58.cpp` now asks the same three things (`s_ItemReady`) and keeps a press that began with an item silent until it is let go.
- **The pause menu's cursor in the pausing player's colour.** Players 5-8 pause as slot 0, whose cursor is yellow. `selscreen::TintPauseCursor` gives it the player's colour (that of their select
  screens' cursors) while they run the menu and puts the game's own back after it.
- **Sounds gone after the first finish.** The goal (A0994 -> 76CD4) fades out the finished player's listener within 2 s. In a 4-player race that is only their own: players 2-4 keep everything
  (recorded). Players 5-8 are heard through the same four listeners, so player 5 went silent with player 1, player 6 with player 2, and so on. Now they go to the next listener that is still on, and the
  last one stays on until players 5-8 are through (`MuteListener`). A finished player 5-8's kart is heard from where it is, as players 1-4's.
- Emulator: horn / item presses and pauses by players 5, 6 and 1 (6 players); whole races with 4, 6 and 8 players, also with players 1-4 through first while 5-6 drive on, and the other way round; quit 6,
  races 8 / 6 / 5 / 4 and battle 6 without a bad access. **Not on the console yet.**
- Kart sounds of players 5-6: heard on the console, closed. `sndprobe` reports the sounds more often and with any number of players.

## 2026-12-30 (0.13.0-beta.9, emulator): the course's arrows for players 5-8

- **Tour courses' road arrows missing for players 5-6** (semsem, Paris Promenade). They are effects ("Arrow", "Light") of an object with one emitter per view: four of them, with the view masks 1, 2, 4
  and 8 (emitter's user +0xF8, read every frame at 78F000), each started and stopped by "is the object in view v" (19BEDC). The earlier mask fix (`SetViews`) only widens masks of all four views. Four object
  types are built like that: the road arrow (2FE8B0, emitters +0x458), the animated one (300210, +0x440), item boxes that belong to one lap (2955C8, +0x598: their light and pick-up effect) and
  `DL_RainbowArrow` (1EEAAC, +0x440: by the kart's place in an area, not by lap).
- Emitter v now serves view 4 + v too (`effects.cpp`: `CourseObject`, `SharedShown`, `RainbowArrow`): it runs when either view should show the object and its mask names those that should. The road
  arrow makes way for a kart that comes close: the closer of the two (`NearKart`).
- **Proven on SNES Rainbow Road, 8 players**: the arrows are in all eight views, each by its own player's place (masks 11, 1, 10 in the log). The three other types are on Booster Courses only, which
  the emulator doesn't have: **not tested**.
- The hook table (`JitSize`, 163 places) was full with the test words on: the game stopped at boot. Now 245.
- `emu/menu.sh`: `CUP` / `COURSE` wait for the cup screen (page 54).


## 2026-12-30 (0.13.0-beta.8, emulator): select screens, from semsem's beta 7 report

- **Rules, back to the kart parts: players 5-8 stayed "Ready!", B did nothing, and going on back to the characters crashed the console a few seconds later** (semsem; the first two reproduced, the
  crash not). `s_Phase` stayed 2 after "on to the rules", so nothing of players 5-8 was set up again, `BackToCharaB` was skipped, and the next way to the parts started on the old state.
  `BackToPartsB` (page 22 shown in phase 2) now folds their plates (47A290, as the game does for players 1-4 in 4C3360) and lets `StartPartsB` run again. They start on the column players 1-4
  start on (the glider), with that column's name under the kart (4C1FE0).
- **An empty window with OK on the character screen** (semsem, "only happened once"; reproduced: characters, parts, back, B). The character flow's setup (4B74A4) reads +0x8C5 as "ask before leaving"; we set
  it for the cursors' places and call the setup again on the way back, so players 1-4's back button got the question's state (+0x398) as its target instead of +0x220. Cleared around the call, and
  a +0x398 that players 1-4's own screen has not set up goes to +0x220.
- **No white square behind players 5-8's characters** (semsem): the glow (cell vtable +0xF8 / +0x100) played on their own copy of the grid, which isn't drawn. `GlowB` lights players 1-4's cells for them.
  Checked with players 2 and 5 on Mario: on while either holds him, whoever takes back first, off after both.
- **Player 6's cursor silent over player 5's character** (semsem): a chosen cell ignores cursors for +0x162 ticks (1), and nothing counted them down on the copy. `GlowB` does. With `sndlog`:
  the "Select" sound starts when player 6 comes back over Mario, chosen by player 5.
- **Kart parts windows "a bit off when spawning"** (semsem, not sure): in the video all six fade in and grow together. Nothing changed.
- **Players 5 / 6 silent on the console: still open, or fixed.** semsem's report doesn't say. The console's `sounds:` lines (5 players, player 5 driving) match the emulator's: up to 72 sounds
  started per 15 s for kart 5, none refused or dropped, same listener, volumes and flags. To ask.
- **Tests on this build (emulator, strict):** semsem's steps (rules, parts, characters, parts, rules, race) with 6 players; races with 4, 5, 6 and 8 players, a 6-player Balloon Battle, 6 players with a
  pause, the results and Quit: all passed, 0 bad accesses. Unit tests and code sites. **Not on a console.**

## 2026-12-30 (0.13.0-beta.7, emulator): fixes from semsem's beta 6 report

- **The cameras of players 5-8 wobbled in the countdown** (semsem). Not the auto-accelerate: it is enough that player v+1 holds the accelerator. `StartSweep` carries view v's
  camera over from kart v to kart v+4 with both karts' poses, and a revving kart trembles. Filmed at 30 pictures/s with players 1-4 holding A, change of the background from picture to
  picture: views 1-4 about 3, views 5 / 6 about 20; now 3-4. The poses are now those of the countdown's first frame. A kart gets its live pose back once it is 20 units away, so a kart
  that burns out on the grid (player 2's tipped player 6's view over at GO) doesn't move the camera either.
- **Burnout with auto-accelerate on:** the game's own rule. 173FE4 charges the start (unit +0x1E0) while A is held in the countdown and only looks at the auto-accelerate flag after GO, for
  every player. With nothing held, players 5 / 6 start with charge 0.
- **Blue cursors in the middle of the screen for about 0.7 s after VS Race** (semsem): players 5-8's cursors, shown before they had their places. They are hidden until 4 ticks after.
- **Pause with only lights on grey** (semsem: "very dark sometimes"). The picture behind the menu is the last one drawn: the game pauses, draws once more, and the models are switched off a step
  later. A catch-up step (`realspeed`) in between took them out of that last picture. So it needs a rate below 60, and it does not matter who pauses. 6 players at `fpscap=40`, 20 pauses: 4 bad with
  player 5 pausing, 3 with player 1. A pause asked for in a catch-up step now waits for the picture's own step (`RacePauseHook`, `LatePause`), and nothing is caught up while it lasts. Again: 0 of 20
  at 40 (player 5), 0 of 20 at 30 (player 1).
- **Boo made players 5-8 invisible to themselves** (semsem). Three things stopped at view 3: the kart's own see-through opacity landed on entry 0 (69D738), its show / hide per view (16D500), and
  the shader's pick of the view's opacity (6FDAE4, camera block +0x18, all zero for views 4-7). Karts 5-8 now share the entry of view v-4, with the kart hidden from that other view meanwhile.
  24 pictures with 6 players: players 5 and 6 see their kart see-through like player 1, nobody else sees it. Anything else that fades now fades for players 5-8, too.
- **Objects of all laps at once for players 5-8** (semsem, tour courses): the per-lap show / hide (112F5C) runs for views 0-3 only; now for 4-7 as well, by their own kart's lap (`LapObjects`).
  **Not checked:** the emulator's game has no DLC courses and no course with such objects was found in it.
- **Kart parts windows:** players 5-8's were fully drawn two pictures before the others faded in, in the wrong colours, and vanished 0.5 s before the others on the way back. They now take players
  1-4's opacity and size every picture (`WideReels`), and go back when players 1-4's have closed (`s_BackPending`). Until they open they are
  hidden by flag as well (`HideWhileClosed`): the first picture is drawn before `PerFrame` sees it. Filmed at 60 pictures/s with 6 players, and 8 going on to the rules.
- **"Double press" on the parts screen's assists** (semsem): in the console's log every press switched twice, by `pause58` and 6 ms later by the parts screen. The select screens' copies borrow
  free page ids, and the parts cursor's (page 14) is the race page's, 0x69: `RacePage()` took it for a race, and a byte of it read as "paused" on that console (129, not paused, in the emulator).
  It now wants the race page's vtable (1287160, the only class). With that byte forced to 1: before, two switches per press as in the log; now one.
- **Players 5 / 6 silent on the console (semsem, beta 6): open, not reproduced.** The console's log has both `sound58` lines, so they get their listeners there. In the emulator they are heard (player 5
  Luigi, alone: 50-60 dB driving, 32 otherwise), and with all six karts driving themselves they start as many sounds (55, 59) as players 1-4 (46-90): engine, drift, boosts, landing, voices. No voice
  refused or dropped, 29 of 96 in use at most. (With `autodrive14` karts 5-8 stand still: no use for this.) The log now has a `sounds:` report every 15 s of a race (12 at most) with 5-8 players:
  voices used, refused and dropped with their priority, karts 1 and 5-8's listener and sounds started (kart 1's always 0: its sounds have another user), the listeners' volumes and mute flags.
- **Tests on this build (emulator, strict):** races with 4, 5, 6 and 8 players (6 also from the parts screen back to the characters and in again, twice), a 6-player Balloon Battle, 6 players with
  a pause, the results and Quit: all passed, 0 bad accesses. Unit tests and code sites. **Not on a console.**

## 2026-12-29 (0.13.0-beta.6, emulator): Quit after a race, 60 fps switch in the app, a pause that came back

- **App:** Y (or a touch) switches `redraw60` in `mk8dx-8p/config.txt`, asked for by semsem on GBAtemp. It takes the `#` off or puts it back and changes nothing else in the file
  (`fps60_set`; the new file is complete on the card before the old one goes). The app also shows the whole version, "-beta.N" included. Checked on the PC (`tests/run_app_test.sh`) and in the emulator.
- **Paused again right after the resume:** a Plus of players 5-8 during a pause, or two of them pressing it at once, stayed queued until the race went on. Requests now count
  only while the race runs, and not in the first 10 ticks after a resume (the game's own cooldown).
- **Quit after a race with 5-8 players did nothing** (semsem: "the menu froze but the gameplay in the background continued"; reproduced, every time, with 6). The "Are you sure you
  want to quit?" dialog opens only when every page before it on the active list is in state 4 or 5 (8BD480). Players 1-4's HUD and FINISH pages are in 4, players 5-8's stayed in 2.
  For that question they now count as 4 (`hud::PagesSettled`). With 6 players: dialog, Yes, main menu. The same run with 4 players always worked.
- New log lines "ui: page N has open pages above it" with the active list. New test words: `turbo` (nine logic steps a picture, a race takes about a minute), `nobgm` (no music and no
  course sounds), `sndsolo=N` (of the karts' sounds only kart N's start).
- **Players 5-8's karts went silent** (semsem: "audio is still completely missing from p5 and 6 except for when you collect an item"). Reproduced: with only kart 5's sounds on, idle and
  the first 2 s of driving are heard, then nothing for the rest of the recording, although its LOOP and IDLE sounds start. The game asks a kart for the listener that is its own
  (KartSound +0x1628, set by AA208, -1 for karts 5-8) at every playing sound (BB4E4): with one, BC09C plays it at its own volume; without, the sound goes through the 3D path, which
  silenced it once the kart was some way from the start. `sound58`'s moved position (KartSound +0x38) did not prevent that. AfterViews now gives karts 5-8 the listener they
  are placed in front of. Recorded again: kart 5's engine revs up and falls back to idle like kart 2's (same Standard Kart), twice in a row. Only before its first
  drive is its idling quieter than kart 2's (about 32 against 46 dB in the same recording); why is not known.
- **Parts screen, players 5-8's windows late** (semsem's video, about 0.8 s): `StartPartsB` waited for players 1-4's flow to reach state 4. It now starts in their state 3 and takes their
  state over once more when they reach 4. Players 5-6's windows start 5 ms after the page shows (before: 0.6 s).
- Rumble of players 5-6 works on semsem's console (beta 5).
- `emu/eden.sh stop` ended every Eden on the computer; now only the one that runs this folder's game. `emu/regress.sh` looks at that one, too.
- **Tests on this build (emulator, strict): all passed**, 0 bad accesses: races with 4, 5, 6 and 8 players, a 6-player Balloon Battle, 6 players with a pause, the results and the next race; Quit
  after a race with 5 and 8 players; with 6 also Quit from the pause menu, View Highlight Reel, and from the parts screen back to the characters and in again, twice. Loudness with six karts driving:
  peak -11 dB. Unit tests and code sites. **Not on a console.**
- `emu/menu.sh`: `BACK="0 2"` goes back from the parts screen and in again. `touch $MK8P_EMU/hold` makes `emu/eden.sh start` wait until the file is gone.
- Emulator: the app with its real font (switch on, off, on: the settings file ends up as it was), one pause and one resume with Plus, races with 8 players and with 6 and `redraw60`.

## 2026-12-29 (0.13.0-beta.5, emulator): the two GBAtemp reports on beta 3 and beta 4

- **Players 5-8's effects** (boost flames, stars, slipstream, coins lost): each effect set gets a 16-bit view mask every frame (78F000) and the kart code only
  fills in views 1-4. `effects::SetViews` widens the full mask to all eight while a race has extra views.
- **Auto-accelerate of players 5-8** held the accelerator through the countdown (wobble, failed rocket start). It is now the kart unit's own flag (`unit[0xEF]`), as for 1-4.
- **Slow countdown away from its sound**: `realspeed` ran in race states 6 and 7 only. 6 starts at GO; 2 is the flight over the course, 3-5 the countdown. Those
  followed the picture rate, although the 2026-12-23 entry says "from the countdown on". Now 2-7. Measured with `fpscap=30`: 60 steps/s in states 2-6 (before: 30 in 2).
- **Pause panels of players 5-8** grey and frozen from the second pause on: the game's own page goes on the active list again at each pause, above theirs, so
  they lay under its veil and were ticked as "a page above has the input". Now they go on top at every pause and off the list once closed. Reproduced and checked with
  6 pauses in a row.
- **Parts screen**: players 5-8's panel page was twice on the active list (ticked twice, drawn twice, one entry left behind). Now once; one press switches once;
  the arrows are yellow, letters and words in the player's colour.
- **Controller screen** comes by itself when one of controllers 5-8 is missing (checked: 6 players, No6 unplugged). The check stopped at player 4.
- **Character screen coming in**: no layout sample text on players 5-8's name plates, no small parked kart in player 6's view.
- **semsem's log** (beta 4, 6 players, No5 and No6 single Joy-Cons, player 6 paused once): everything is set up as in the emulator, no catch-up steps needed. With single
  right Joy-Cons emulated, the patterns reach the motors of No5 and No6 (GetActualVibration on the game's own targets, `motion::RumbleProbe`). So the missing rumble is
  still unexplained; a line "rumble58: motor ... ran" per player 5-8 is now in every log. The CPU never rumbles (`autodrive58` runs show none).
- semsem "stuck on the next race screen", ZL still used the items of players 1-4: not reproduced (6 players, a pause, results, next race: fine). The log ends 31 s after 5 and 6
  finished; if players 1-4 still stood at the start, the race was waiting for them.
- **Tests on the final build (emulator, strict): all passed**, 0 bad accesses: races with 4, 5, 6 and 8 players, a 6-player Balloon Battle, 6 players with a pause, the results and
  the next race, the parts screen's windows; unit tests and code sites. **Not on a console.**
- Open, not reproduced: no kart sounds for players 5-6 on that console; player 5's Joy-Cons dead on the character screen and a crash after about 30 minutes, both with raised
  clocks and `redraw60`; players 5-6's panels a second late; Tour courses' road arrows (the Booster Courses aren't in the emulator, nothing tested; if they are effects,
  the view mask fix covers views 5-8). Seen once in about 18 pauses, right after GO: while paused, players 1, 3, 4 and 6 had particles only and player 5 player 2's picture.

## 2026-12-28 (0.13.0-beta.4, emulator): "Mario and the character I am on, overlapping"

- **Report** (GBAtemp, semsem, 0.12.1, 5 players on a console), reproduced: every new podium kart is on in all views until its first load is done. Kart 5 (built as Mario)
  stands at the point where players 1-4 each see their own kart, so all of them had Mario inside their character. The load has to wait for the controller window and for
  players 1-4's own loads, so the time varies: 4 s in the emulator (hidden while everybody is still on Mario), longer on a slow SD card or while somebody keeps scrolling.
- Karts 5-8 are now off in views 1-4 from the first frame (`MenuKartViews`), which also removes a second Mario sliding in when the screen opens (1/3 s, every time).
- Checked by holding that first load back: the old code shows Luigi and Mario in one kart for players 2-4, the fixed one Luigi alone.
- Races with 4, 5 and 8 players passed (0 bad accesses), the opening is clean frame by frame, 8 players scrolling quickly show one character each. **Not on a console.**

## 2026-12-28 (0.13.0-beta.3, emulator): shimmer with 5 and 6 players fixed; `redraw60`, off by default

- **Shimmer, docked, 5 and 6 players, in every version with the 3-column grid up to beta 2:** players 1-4's views changed sharpness by 26-33 % and moved a quarter of a pixel in
  every other frame. The game draws those views every other frame and shows a copy in between; the grid's edges were whole pixels of 1280 (427, 853) but not of 1920
  (640.5, 1279.5), so the copy lay half a pixel off. Edges are even numbers now (`layout::Snap`). Filmed, 5 and 6 players: 0.4-0.6 %, as with 8; borders without gaps.
- **`redraw60`** (asked for in issue 1, place found by Palawizard, MIT): one instruction, no copies, so every view is drawn in every frame. Filmed in the emulator, share of
  the 60 pictures a second in which a view is new, off -> on, and pictures/s:

  | players | 1-4 | 5-8 | pictures/s |
  |---|---|---|---|
  | 4 | 53 % -> 99 % | - | 60 -> 60 |
  | 6 | 50 % -> 86 % | 99 % -> 86 % | 59 -> 52 |
  | 8 | 52 % -> 73 % | 93 % -> 74 % | 58 -> 43 |

  All views get equally many pictures with it, but with 5-8 players the whole game gets fewer. **Not on a console**, whose graphics chip decides.
- An 8-player race, 6 players and 4 players with it passed the strict run.

## 2026-12-28 (0.13.0-beta.2, emulator): stuck in the reduced mode, real rumble, players 5-8 hear their karts

- **Report** (GBAtemp, semsem, 0.12.1, 5 players on a console): no drift sparks, glider wind, lightning or trick effects for player 5, none of their kart's sounds, no
  rumble except a strong one while gliding, a wiggling camera at the start, "Ready!" staying on the screen, two players' assists mixed up, overlapping characters.
- **The effects and the camera: the load guard's reduced mode** (most likely; no log yet). Closing the game from HOME in the 2 s of a race load looked like a hang,
  switched the eight views off **for good**, and only `deploy-sd.sh` undid that. Worse, the podiums stayed on and the character screen then crashed (read at 0x230).
  Now: one retry first, the podiums go together with the views, and a race that loads takes the guard back a stage. The podiums' own guards: PR 2 by brendongl.
- **Rumble**: the game's own patterns. 7C9284 plays them for all karts and asks for a controller by index; players 5-8 get stand-in controllers (0x40 + slot) with the pad
  objects that motion steering made. Same patterns at the same moments as players 1-4 (log), and the game's rumble setting counts. The old constant buzz is gone.
- **Sounds** (`sound58`): the game listens at the points players 1-4's cameras look at, so karts 5-8 were silent unless near one. Their sounds are now placed relative to a
  listener as the kart is to its own camera, and the kart counts as watched (all its sounds, and those only its own player hears).
- **Kart screen**: going back to the characters left "Ready!" plates over the grid and player 5's glider out; a connected controller without a player could press "Ready!"
  on an empty place. All three fixed.
- Emulator, strict, all passed: 5 players stuck at stage 1 (heals itself), the start after it (eight views again), two interrupted loads in a row, races with 2, 4, 5, 7
  and 8, 8-player battle; 5 and 8 players driven by hand for the rumble (2 motors each, like player 1's) and the sounds. **Not on a console**, and nobody has felt the
  rumble or listened to the mix yet. What happens near players 5-8 without being their own kart (items, rivals) still sounds from players 1-4's places.
- The automatic test on the final build: 8 of 8 passed. Part 8 first failed its speed check (0 pictures at the slowest) when the laptop's display was switched off in
  the middle of it; repeated whole with the display off all the time it passed (59 steps/s).
- **Assists of players 1 and 5 on the kart screen, reproduced**: with both Plus / Minus windows open, the game hands a press to every open switch of that local slot, so
  player 1's button switched their setting there and back and turned player 5's picture around (same for 2 / 6, 3 / 7, 4 / 8). 0.12.1 and the beta have this; its check
  only ever had one window open. Now a press counts only for its own player's window (`PauseSwitchPress`), and hwtest opens both.
- Not reproduced: slower 4-player races. (Overlapping characters: see the entry above.)

## 2026-12-25 (0.13.0-beta.1, emulator): 3 and 4 players per console in wireless / LAN play

- `lan4`, on in the everyday settings: 1p to 4p on the main menu's wireless row; podium, Mii and name tag for players 3 and 4. How and what: `LAN-NOTES.md`.
- Two emulators over LAN: 4 + 4 and 4 + 1 up to the race start, 4 + 3 a whole race, results and the next vote. Never on real consoles.
- **Crash fixed:** a race with exactly 4 racers (also local: 4 players, VS race, "No COM") crashed while loading; 0.12.1 has this bug.
- The normal game again: 4-player race, 8-player race and 8-player battle of the automatic test passed.

## 2026-12-24 (0.12.1, emulator): the parts screen's assist buttons switched another player's settings

- **Report** (GBAtemp, Nandru, 6 players on a console, stock clocks): on the kart screen, controllers 3 and 6 switch each other's assists.
- **Reproduced, but as player 6 -> 2 and 5 -> 1** (7 -> 3, 8 -> 4 by the same rule): auto-accelerate went to the local slot's own player; smart steering went to a copy
  the race never read; motion (Y) did nothing. 3 <-> 6 itself was not seen; the report doesn't say which 8-player mod it was.
- **Fix**: the slots' Players hold players 5-8's settings while their copy of the screen is switched in (`pause::AssistsIn` / `AssistsOut`), the same ones the pause menu
  and the race use. Y is passed on. The window's bars have the player's colour, its motion picture shows their own controller.
- The pause menu in a race was right already. hwtest now checks both with one player pressing at a time (before, everybody pressed at once, which hid this).
- Whole test on 0.12.1, strict, 2-8 players: 8 of 8 passed. The battle first failed the new check: the game has no auto-accelerate in battles, for anybody, which the
  check now expects (a test-only change, then the battle and 2 players again). Left: the button letters in the window keep the local slot's colour.

## 2026-12-24 (0.12.0): the on/off app; release

- `app/`: a homebrew app that switches the mod on and off by renaming its two files (DETAILS.md). Order: main.npdm goes on first and off last, so the code never
  stands there without it; a failed second rename puts the first one back.
- PC test (address and undefined-behaviour checkers): every state, a switch cut short by power loss, a failing rename, another mod's files, 300 damaged files.
  Eden: ten presses, nine switched (the first came with the window's focus); then the game itself, on: "mk8dx-8p 0.12.0 loaded", off: no mod log. **Not on a console.**
- The TV picture's fourth view once spilled 3 pixels over the frame while sliding, and stayed there: the PC test now checks that nothing is painted outside.
- The mod's code is the console-tested one; only the version number changed. The user reports the loud noise gone on the console.
- The console's card is back as it was before the first test (no mod installed, the old October config and logs).

## 2026-12-24 (console, automatic test of `spread58` + `wind58`): 7 and 8 players at 59-60 pictures a second, one race with a dip

- **8 of 8 passed, no crash** (docked), 59-60 logic steps/s everywhere. Pictures/s, 9b5cd18 -> this build (slowest 2 s): **7 players 50 (44) -> 59 (59); whole 8-player
  race 56 (48) -> 60 (59), the race after it 56 (49) -> 60 (59); short 8-player race (test 2) 46 (39) -> 57 (46)**; battle 59 (53) -> 60 (59); 2, 4, 5, 6 players 59-60.
- Open: the dip in test 2. A video capture was being saved during that race, which may or may not be the cause; the report has no times for the slow stretch.
- `wind58` acted in test 2: up to 3 slipstream and 4 passing winds at once, turned down. The user heard no loud noise any more.
  The two new captures (character screen; the start of test 2) show no picture faults. They don't contain a stretch that proves the noise gone.
- The colour check that lost a press last time passed.

## 2026-12-24 (emulator; console result above): the loud noise found and fixed (`wind58`); eight views on three cores (`spread58`)

- **The noise is the wind of a slipstream**, `SE_KT_SLIP_STREAM_DASH`: a loop of hiss up to 16.8 kHz that players 1-4 each hold at full volume; in a pack it adds up.
  Played on purpose in an 8-player race: 4 copies raise 6-14 kHz by 8.5 dB (console captures: about 8), one copy by 1.7, 4 at half volume are as loud as one in the
  15-16.8 kHz band (6.5 / 6.7 dB). `wind58`: n copies at 1/sqrt(n), 5-8 players only; one alone is untouched. The passing wind (`SE_KT_SLASH_WIND`) gets the same.
- Checked with `windtest` (4-6 copies, `wind58` off and on in one race): the band drops by typically 4-6 dB when on, not in every phase. 3 at once also came up naturally.
- Wrong on the way: the kart sound's own slipstream loop (AF53C) looked like the culprit but never plays; a wall-riding player 1 makes no noise.
- **`spread58`**: players 5-8's views were all recorded on player 1's core, because their commands were otherwise painted over the HUD. The real reason was the sort key;
  with keys of their own they run on all cores. The longest view takes 2.6 ms instead of 9.6 (8 players) and 3.1 instead of 10.5 (7); in an earlier pair of runs the
  calc per picture went from 16.5 to 12.6 ms.
- **Pictures/s, same build, off / on, nothing else running: 7 players 55 / 58 (slowest 46 / 52), 8 players 54 / 54 (47 / 46).** One run each; runs differ by up to 5.
  In the emulator something else holds 8 players back. A console is limited by the processor (18-20 ms a step), so it should gain more there: to be measured.
- Whole test, strict, 2-8 players: 8 passed, 0 failed, no crash. All 32 kept flagged frames looked at: menu fades and explosions at the camera. After it only `windtest` and
  a log line were added; 4, 7 and 8 players passed again on the final build. On in `play-dual8.txt`, `play-dual8-wide.txt`, `hwtest.txt`.

## 2026-12-24 (console, automatic test of 9b5cd18): full speed proven on a Switch; why 8 players don't look smooth

- **`realspeed` works on the console** (docked): 59-60 logic steps/s in every race. Pictures/s: 8 players 46 (slowest 39), whole 8-player race 56 (48), 7 players
  50 (44), 2-6 players and the battle 59-60. Before it, 8 players ran at 50 pictures/s and 50 steps/s: it costs about 4 pictures/s there. No crash, 7 of 8 passed.
- The one failure (test 2, players 5-8's colours) is the script's: a press was lost as the screen opened, so players 5 and 8 stood one column off, on characters
  without colours. The other four 5-8 player tests passed it. Player 1 drives little in all console runs, the first one, too (stuck at walls).
- **Not smooth:** at 46-56 pictures/s some pictures stay for one screen refresh and some for two. The processor is the limit: an 8-player step with its
  picture takes 18-20 ms on the console, 60 pictures/s allow 16.7.
- `calcprof` (new, testing) logs where a step's time goes. Emulator, 8 players, 16.3 ms: scene logic 4.7, menus / models / particles about 3.5, **recording the draw
  commands of the eight views (`RenderDisplay::draw` jobs, the last stage of calcFrame) 7.5**. The whole calcFrame is 11.4 ms with 8 players, 4.4 with 4.
- **Loud noise** (user's report). In the captures the race has no jump that isn't an explosion, a boost or many karts together; in the emulator 8 players are 1-2 LU
  louder than 4. On the character screen the sound jumps 17 LU over the music whenever several players press A in the same frame: the same chime once per player, exactly
  on top of each other (not fixed). The noise in races was something else: the entry above.

## 2026-12-23 (emulator, after 0.11.4, not released): full game speed below 60 pictures a second (`realspeed`)

- The game runs one logic step per picture and measures no time, so 8 players at 50 pictures/s played at 5/6 speed. Now a clock counts the steps real time is
  owed, and a race runs the missing ones right before the next picture, without preparing a picture for them (`pace.cpp`; frame loop in RE-NOTES.md). Up to 2 a
  picture: full speed down to 20 pictures/s; a longer hitch (loading) is not caught up. The controllers are read in every step.
- Effects and model animations take their time while the picture is prepared: that picture gets the time of all its steps (the engine has a time step for both).
- **Same build, 8 players, off / on (emulator): 50 / 48 pictures/s, 50 / 59 logic steps/s**, karts drive about 20 % further in the same time.
- Two things broke first. (1) Menu and HUD updates are jobs started inside the picture step (`calcUI`): left out, a button first seen in a catch-up step was lost. A
  catch-up step runs those jobs, too. (2) Catch-up steps in the menus (a race runs behind them) broke the scene switch, and the race never loaded. They run in real races
  only, from the countdown to the results; menus and the course intro still follow the picture rate.
- Whole test, strict, 2-8 players: **8 passed, 0 failed, twice**, no crash: held at 40 pictures/s by `fpscap=40`, and at the natural rate (8 players 46-55,
  7 players 48, the rest 59). 59 steps/s in every part. 8 players also passed at 30 pictures/s. Flagged frames looked at: menu fades and explosions at the camera.
- On in `play-dual8.txt`, `play-dual8-wide.txt` and `hwtest.txt` (which now checks for 57-62 steps/s). **Not on a console yet.** Open there: what the extra steps cost
  its slower CPU. In the emulator one takes about 7 ms, against 17 ms for a whole 8-player step with its picture; it works as long as a step takes well under 16.7 ms.

## 2026-12-23 (emulator, 0.11.4, first public release): cursor colours, the parts screen's closing, showcase video

- **Eight different cursors.** Players 5 and 8's character cursors came out nearly the same red as each other and close to player 3's; players 5-8's cursor
  colours (`Cursor58`, selscreen.cpp) are now a dark red, blue, violet and orange, checked on the 8-player character screen.
- **The parts screen closes as one.** Filmed at 60 pictures/s, two faults showed for players 5-8. (1) Each of their views also drew the other three platforms,
  hidden at the same place until the closing moved them apart: a view now shows only its own (share.cpp). (2) The game animates page 22 only, so the
  copy with players 5-8's panels stayed up while players 1-4's slid and faded: the panes above the player groups now follow page 22's every frame
  (`FollowPanes`). They trail it by about one picture.
- **docs/media**: the showcase video (filmed in the emulator with this build) and its preview. It opens with what the mod does; the footage doesn't move with
  the music. The speeds shown are the console's (0.11.1).
- Tests on this build with the release's settings (emulator, strict): all 8 parts passed, no crash; 8 players 53-55 pictures/s, 7 players 50, the rest 59. Every flagged
  frame of the 5-8 player parts was a menu fade or an explosion at the camera. Parts screen closing looked at with 5, 6, 7 and 8 players. Not on the console yet.
- `scripts/pack-release.sh`: the zip for players (built mod + `configs/play-dual8.txt`).

## 2026-12-23 (emulator, 0.11.3): colours for players 5-8, three rows with 5 and 6 players

- **Players 5-8 choose a character's colour** like players 1-4: A on Yoshi, Shy Guy, Birdo, the Inklings, Link, Villager or Metal / Gold opens the list, A
  takes one, B closes it. (The list for several Miis stays closed for them: they get the user's own Mii.) The game's own list pages do it, a copy for
  each of players 5-8 (`HoldTransition` lets B's flow go to +0x660 + 0x28 * slot; `UpdateB` ticks them; during the scene's own update
  they own no input). The pages are ids **40-43** (0x28 + slot), not 41-44 as the entry below says. The kart on the platform and the
  race get the colour, too (`BColour`; the load used colour 0 before).
- **The lists sit over the player's own kart** as on Switch 2, for all eight. The game writes the root pane's x and the next pane's scale every
  frame, so the mod sets the other one of each; the cursor frame is put on the chosen colour after the game placed it (`PlaceLists`).
- **5 and 6 players: three rows instead of four** (`Metrics`, selscreen.cpp), measured in Switch 2 footage with 6 players (TARGET-LAYOUT.md). No empty
  row any more. 5 players have one empty slot (not seen in footage: assumed from how 7 players look), 7 keep four rows with one.
- Found by the whole test only: the select pages are kept between games, so 5 players after 8 had players 5-8's panels at the old four-row places, over player 3's
  and 4's strips. A pane moved by hand needs its matrix flag (`PaneFlags` bit 4); it is set now whenever the number of rows changes.
- Same cause, other side: reopening the kept pages puts the saved pane sizes back, which are the first game's; the strips' cut was not put back with them, so
  7 players after 6 had players 5-7's strips thinner than 1-4's. `CutStrips` goes back to the saved cut first.
- Two characters in one cell (Link, Villager, Metal / Gold Mario, the Inklings): the platform shows the one chosen in the list (`SameCell`). Tried with Link.
- **Players 3 and 4's karts were missing on the parts screen with 6 players** (0.11.2 has it, too). Players 5-8's copy of the screen
  asks "show slot k's kart, by whether it has picked" (`14A7AC`) for its empty slots, too, and that is player k+1's kart. Not passed on any more.
- **DLC characters this console does not have**: players 5-8 could pick them (seen: Birdo without the Booster Course Pass). The pick is taken back now;
  players 1-4 get the shop from the game.
- `hwtest` tries all of it: player 8 on Birdo, lists closed with B, then a second colour for players 2, 4, 5 and 8, and a check that the colour arrived.
- The colour check compares with the colour before now: the game remembers the last one and the list goes round, so "not colour 0" failed once by chance.
- **Emulator, final 0.11.3 build, whole test in strict mode: 8 passed, 0 failed**, no crash. The parts screens of 5, 6, 7 and 8 players, one after the other, are
  right. Pictures/s: 8 players 48 (slowest 44), 7 players 48, 5 and 6 players 59, battle 59, whole 8-player race 53-55. No broken colours seen: flagged frames were
  menu fades, explosions, and two moments (1 and 5 frames) with something large right at the camera of players 3 and 4. Not run on the console yet.

## 2026-12-23 (console and emulator, 0.11.2): first console run, broken colours in players 2-4's cells

**The automatic test (0.11.1) on a real Switch, docked: 8 of 8 passed**, no crash. Pictures/s: 4 players 60, 5 and 6 players 60, 7 players 51, 8 players 50
(slowest 46), battle 59, 2 players 60, a whole 8-player race 55 (slowest 50). The game logic runs at the same rate, so 7-8 players are slower than the
game's 60. Memory 3140 of 3189 MB used. The pictures showed two faults the test did not notice:

- **Cells of players 2-4 turned pink or white in 8-player races** (console and emulator). The scene is right, a smooth layer of wrong colour lies over
  it. Emulator: no real hit in an 8-player race that is the first race of a session (about 4500 frames), but after a 4-player race 87 of 3916
  different frames. **Cause:** the renderer's texture descriptors come from a ring of 8192 slots (`6290BC`; the game asks for 8492 descriptors). A
  released slot is free at once, although the GPU may still draw with it; it is only safe because the cursor has to move half the ring before the
  slot is used again. In the 8-player race after a 4-player race about 7995 slots are in use, so the cursor moves 2500-7000 slots per frame and a slot
  comes back within the frame. **Proof:** with all but 60 slots held on purpose the first race breaks too (75-142 frames per 15 s, same cells).
  **Fix** (`gpupool.cpp`): the ring is made 32768 slots large when the game sets up its graphics (about 1.2 MB).
  With 16384 slots the same race had 0 broken frames of about 4600, but half of that ring is hardly more than the 8050 slots in use.
  Tried first and **not the cause**: the three CPU cores' texture heaps share the same memory; a separate part for each core changed nothing.
- **Player 8's parts strip had empty boxes** (Birdo in the emulator; kart and glider). Cause (proven, log): players 5-8's copy of the Player
  pick fields (`PlPickSize`) ended before the colour byte (+0x14), so the icons were requested for a stray colour (0x70) while the strip looked
  up colour 0. The console showed Birdo complete, so the stray value was harmless there. Fixed: the copy is 0x18 bytes, and the colour goes on
  into the race (`SetExtraPick`, racers.cpp). An earlier version of this entry blamed the icon memory: wrong; 57 of 58 fitted.
  The larger icon memory (`IconHeapSize`: 13.5 MB / 128 entries instead of 6.8 MB / 64, only if 16 MB in one piece stay free) is kept: 8 players
  with 8 different characters ask for more than 64. The hardware test now checks that every kart and glider box has its picture (`EmptyBoxes`).
- **Colours of players 5-8 were players 1-4's** (found in the code: settings +0x2014..+0x2084, 7 arrays of 4 words, one per character with colours).
  Players 5-8 now have their own copy of them. Known gap (closed in 0.11.3): they still cannot *choose* a colour. A on Yoshi, Shy Guy, Birdo ... opens the list for players
  1-4 (4BBD18 -> transition of the flow page to +0x660 + 0x28 * slot, pages 41-44); `HoldTransition` blocks that for players 5-8's copies.
- **White areas in the two top kart views of the character and parts screens** (console only, always there with 5-8 players). Those two views ended 7 px above
  the screen. All kart views are 5 % smaller now and on whole pixels (`ViewScale`, selscreen.cpp). Not confirmed: the emulator never showed the fault.
- Player 1 drove much less than the others on the console (3132 of about 15000), not in the emulator (8196 of about 9000): probably that console's saved
  driving settings for player 1 (smart steering off or tilt steering on).
- **Emulator, final 0.11.2 build, whole test in strict mode: 8 passed, 0 failed.** Every shown frame of tests 2-6 and 8 (5-8 players) was watched.
  No broken colours: flagged frames were menu fades, a Bob-omb in front of player 2 (10 frames) and one frame of white smoke in player 8's cell
  (probably an effect at the camera). Slots: 32768, at most 8147 in use and 110 taken per frame. Not run on the console yet.
- The 0.11.1 test passed in runs with broken colours. New check: "enough free texture slots for all views" (a released slot waits at least three frames).

## 2026-12-23 (emulator, 0.11.1): an automatic test for the console (`hwtest`)

For a console without eight controllers (`hwtest.cpp`, TESTING.md "Automatic test"). The controller reads answer with eight virtual full
controllers; a script follows the pages the game shows and writes `hwtest-report.txt`; `hwtest-state.txt` lets it go on after a crash.

- **Why skipping the controller screen froze the menu (run 4, `skipapplet`)**, proven in the code: before the applet the game switches players
  1-4's input off (7C6218: bit 8 at controller +0x270 / +0x610); when the applet is gone and the game has the focus again PlayerMgr +0x204 is
  set, and only then its calc (86B0BC) hands the controllers to the players (86ADEC) and switches the input on (7C62BC). Without the
  applet nothing sets it. The test sets it itself; it is needed once per start (until then only player 1 has a controller). `skipapplet` is unchanged.
- The pause menu takes an A that is already held as "Resume": the virtual drivers let go before pausing.

Playing several races in one session, the test found three crashes and a stuck pause menu in the mod (all in code a console runs too):

- **The third character screen with 5-8 players ran out of menu memory.** The menu scene and its pages live for the whole session, also during
  a race; the copies for players 5-8 were dropped from the page table before a race and made anew afterwards (5 MB each time, never given
  back). They are kept now and put back as they were when new: flow state, picture textures (the part icons' heap is emptied
  for a race: freed textures were drawn), the kart windows' panes ("Ready!" stayed up) (`KeptPages`, selscreen.cpp).
- **The character screen after a race**: its copies use ids 100-105, which are the HUD pages' ids in a race, so the HUD code took them for the last
  race's HUD (`RealView`, hud.cpp). It checks the page's class now.
- **Back from the 5-8 player character screen, then a race with 2-4 players: the pause menu's "Quit" did nothing.** The copy of the parts cursor
  page stayed on the scene's active list in state 1, above the pause page. The game opens a dialog only when all pages above the one with the input are
  in state 4 or 5 (8BD480), so the "Quit?" question never came. The copies now leave the active list with the select screen (`LeaveActiveList`,
  selscreen.cpp, the game's own 8BD26C). Seen only after an earlier 5-8 player race in the same session (the reused copies).
- **Crash in the load of the next race after a results board** (now and then): the code that paints players 5-8's rows (`RowsTick`, hud.cpp) kept
  the rows of a closed scene and followed them into reused memory. Rows, map icons and the race page are forgotten when their scene closes
  (`hud::OnSceneClose`). The same for the Blooper's models of a race that was left with ink on the screens (blooper.cpp; found by reading, never seen).
- Final run of this build from a fresh start (strict mode, one controller): all eight tests passed, 0 unmapped accesses; 8 players 50-55 pictures/s,
  7 players 50, the others 59. play-dual8.txt (plus selprobe) still reaches an 8-player race. Nothing has run on a console yet.
- The copies also gave their ids back only for races with 5-8 players; pages 103 and 104 were still menu pages in the others (`AfterUiSetup`, hud.cpp).

## 2026-12-22 (emulator, 0.11.0): Blooper, voices, motion steering, Miis and the controller screen for players 5-8

Emulator only, strict mode, like the entry below.

- **The Blooper floats in front of players 5-8** (`blooper.cpp`). The item (one object a race) makes one model per view, four at most; players
  5-8's karts get four more of the same models, drawn in their own cells, with the game's own path. Seen: it reaches players 5, 6 and 7 as
  it does player 2, then the ink lands; nothing in the cells of players it doesn't attack.
- **Players 5-8's characters speak and wave when picked.** The menu's voice files are small (30-60 KB; the "28-55 MB" below were the race
  sounds): they load now, the race ones are still skipped. The game's "picked" call (149B28, controller state 4) came from players 5-8's copy of
  the screen for karts 1-4, so **players 1-4's characters reacted to players 5-8's picks**, and theirs stayed still when players 1-4 picked
  afterwards. In players 5-8's half it goes to karts 5-8 now (`share::PodiumReact`), "unpicked" (149C08) nowhere.
- **Motion steering for players 5-8** (`motion.cpp`), switched in the pause menu (Y). The pad manager has blocks for No1-No8 but polled only
  four controllers (+0x28), and only players 1-4 have the object that turns gravity into a steering angle. Both exist for 5-8 now. The objects
  must be built at boot: their filter allocates, and in a race that aborted (no heap on the kart threads). Tested with four virtual
  pads tilted by 30 degrees (`emu/motion-server.py`): full lock, right and left. Untested: a mirrored course.
- **Miis for players 5-8**: on the podium and in the race. Three causes: karts 5-8 have no racer entry in the menu (the game read the
  Mii's data from address 0: **a console would have crashed when players 5-8 moved onto the Mii cell**), their race entries had no
  Mii, and the cell only stores the pick for players 1-4 (player 8 raced as the character hovered before). They use the console user's Mii.
- **The controller screen asks for 5-8 players** with the players' frame colours. The hooks existed but were only installed with `trace`.
- **Eight different characters crashed the character screen** (found while filming; every earlier run had most players on Mario). The kart
  files live in a fixed number of slots (5 MB a character, 5.2 MB a body and character), enough for the game's 4 karts x 2 sets
  (current and previous); 8 players needed up to 16. Out of slots, a kart was built without its body: null model in 68E9F4, then an endless
  loading screen (on a console: a crash). Fixes: the previous set of every idle kart is given back before each load
  (`racers::FreeSpareRecords`); players 5-8's loads go through the game's own request 88259C with its rules (every kart idle, loader not
  busy at +0x5050) instead of the bare message, which lost one of two overlapping loads (a kart waiting forever); only the
  racer whose kart waits joins a load step. The setup that failed 7 times out of 7 now makes all 32 loads (20 before) and races.
- **1-7 players: a crash after changing characters** (also found while filming; 0.10.0 and every earlier build with `podium58` have it).
  The menu always has 8 podium karts. Those without a player (never shown) were built from players 1-4's files; when such a player
  changed character twice the files were given back, and the hidden kart's materials read them (69D5F4: seen with 6 players and in an ordinary
  4-player game). They now load a fixed set of their own as soon as a character screen is up, with any number of players
  (`racers::PodiumPick`, `sel::KartsUp`; single player's screens are pages 44 and 47). With 1-3 players the first version of this read
  through a missing player (null + 0x230): `KartPlayerInfoHook` asks for the kart's own record first now. The podium guard switches
  `podium58` off together with `podium8chars`, which can't go without it.
- **Before the start, players 5-8's cameras circle their karts** like players 1-4's (`StartSweep`); they stood still behind the kart before.
  The game's sweep is a sead::DirectCamera (view matrix at +0x38), not the kart camera's LookAtCamera. Players 5-8 start with smart steering on, like players 1-4.
- **The ink was stretched** in the tall cells of 5-8 players: the 2D effect layers use a camera made for a 16:9 view. Their cached device
  matrix is corrected to the cell's shape while they draw (`effects::InkShape`, all eight players), so the blots are round and still cover the cell.
- **Item box, place, coins and lap sit where Switch 2 has them, at its size** (`hud::GridSides`, `HudSize`; numbers in
  TARGET-LAYOUT.md). The small second slot is on the outer side: right for players 3, 4, 7 and 8. The game picks the side from its own four
  quadrants (510A68), which had it wrong for players 2, 3, 6 and 7.
- **Colours of players 5-8, compared pixel by pixel** with the same course on Switch 2: vertex colours are linear light, and ours had been given
  as screen colours, so everything tinted was pale. Corrected: item rings, parts frames, cursors. Place numbers use the game's own textures:
  the teams' red and blue for players 5 and 6, silver tinted violet for 7, yellow tinted orange for 8. Minimap rings of 7 and 8 likewise.
- **Results board**: the bars of players 5-8 are painted in Switch 2's colours with dark names, like players 1-4's.
- **Minimap**: Switch 2's is two thirds of the 4-player one, about the screen centre (`hud::AfterMapParams`, hook 533368).
- **Character icons looked washed out**: players 5-8's copy of the screen drew a second glass panel (`W_GlassBoard_00`) over them. Hidden.
- **Players 5-8's place numbers** showed before the countdown; now a moment after GO like everyone's (a forced "show" was not needed).
- **"Missing" item slots**: checked with `slotprobe` (the shown box against the kart's items, all players) and the film's pixels: a box is
  missing only while that player holds no item. That is the original's rule and Switch 2 footage shows the same.
- Test aids: `testitem=N` (player 1's item boxes always give item N), `emu/film.sh` (film the window with sound), `emu/solo-pads.py` (a cursor key per
  player), `emu/motion-server.py` (tilted controllers), `PICKS=`, `CUP=` and `COURSE=` in `emu/menu.sh`, `slotprobe` (item boxes to the log).

Checked in strict mode, 0 bad accesses in each:

- **Final build:** a full 3-lap 8-player race from the menu to the results; races with 2, 3 and 4 players; race, quit to the
  menu and the character screen again with 1 and 8 players.
- **The build just before it** (it differs only in the results bars' colours of players 5 and 6 and their dark names): 8 players with the pause
  menu, all assists and tilted controllers; 7-, 6- and 5-player races on Mario Circuit and Sunshine Airport; 8-player Balloon Battle. In all of them
  every held item had its ring on the film, and the log agreed (its only flags are after a player's finish, when the game hides the box).
- Not checked: online and wireless play, a Grand Prix to its award ceremony.

Known gaps: nothing of this has run on a console (memory and frame rate with eight views, their effects, voices and Miis are unknown); no Switch 2
footage for the battle HUD and for the pause menu with 5-7 players.

## 2026-12-22 (emulator, 0.10.0): audit: boot null reads solved, "No COM" races, lap counters, Switch 2 HUD sides

Everything in this entry is emulator-only; no build since 0.9.9 has run on a console.

- **Strict mode found what weeks of runs hid.** Eden by default returns 0 for a bad read and goes on; with `cpuopt_ignore_memory_aborts`
  off it stops there with a backtrace, as a console would crash. **That alone isn't reliable**: with Eden's fast memory path on, the same null
  read (a debug log line in battles) stopped a 5-player battle and passed silently in 7- and 8-player ones. Strict mode now also turns
  fast memory off (which needs CPU accuracy "Debugging"); the control run with the same build then stopped. It is the default of
  `emu/eden.sh start` (`STRICT=0` = Eden's defaults).
- **Boot null reads: two real causes** (the "timing race" conclusion below was wrong; "0 of 14 with the GDB stub" was misleading):
  1. three lists of the menu scene parts (+0x218, +0x228, +0x240) have 4 entries, and podium58's karts 5-8 indexed past them;
  2. the UI controllers of menu karts 5-8 belong to player -1; their first state (148444) looks up that player's kart, gets null and
     reads +0x362. It only happens when a player count is picked before the state was entered: 20 strict boots in a row missed it, one
     run into the race hit it. Those controllers never run now. The mod puts present players' karts on their platforms itself
     (`share::PlatformKart`) and absent players' out of sight (`share::ParkKart`; kart 8 stood behind the rules page before).
- **"No COM" races with 5-8 players**: players 5-8 drive karts the game makes for CPU racers, and with that rule it makes none: they had
  no kart, then (first fix, in the race setup) one with player 1's character that nobody drove. Now the missing ones are enabled among
  the game's 16 Players before the setup is written from them (869A14), the way the game adds its own CPU players, so setup, racer
  records, icons and driver units all agree.
- **Grand Prix and Battle: players 5-8 could lose their karts.** The mod took the character screens as open until a VS rules or course page
  came; those modes use other pages, so the menu's podium setup (racers 5-8 typed human) could reach the race's load, depending on timing
  (5-player battle: "kart[4] is not a CPU kart"). The race setup now ends that state. `emu/regress.sh` fails when a player 5-8 has no kart.
- **Lap counters of players 5-8** showed 0/3 in lap 1, and the total stayed 3 on every course: the lap part's race reset (512A30) isn't run
  for the extra HUD pages. It is now. (Same cause as the battle scores' "99" earlier.)
- **HUD against Switch 2 frames** (xyrQfoJ_hqw 2:45, 1YMfV90srJQ 0:40): in the 4-column layout coins / lap are on the place number's side;
  counters have a dark background for all; minimap icons of players 5-8 have rings in their colours; players 1-4 without a partner below
  (5 and 7 players) no longer have a squashed HUD.
- **Battle HUD**: scores, coin counts and prison counters follow the same sides (players 2 and 3's scores were behind the minimap), with the
  "You hit ..." message on the inner side. No Switch 2 battle footage was compared.
- **3-column grid**: cell edges are on whole pixels (a bright one-pixel column showed between columns 2 and 3).
- **Podiums**: the gold-coin placeholder no longer covers players 5-8's karts.
- **Controllers**: a single sideways Joy-Con is turned into the normal button layout in one place (`npad_layout.hpp`, unit-tested), so menus,
  pause and race agree. Not tried with a real one.
- **Pause**: quitting from a pause menu opened by player 5-8 gives player 1 their own assist settings back.
- **Guards**: the boot guard is lifted after 10 s of menu frames (was 30). Unknown config words are reported in the log.
- Dead code, unused code sites and the `hudswap` / `alt4` flags removed; per-frame and per-button log lines only with `verbose`.
- **Tools**: `emu/regress.sh` (title to race in strict mode, any player count, `MODE=gp|battle`, `RULES=`), `emu/bootcheck.sh`, `emu/mirror.sh`
  (writable copy when the work drive is read-only). `emu/xtest.py` now only talks to windows of Eden's class: its title search once matched
  another application, so a few test key presses and screenshots went there. `eden.sh` waits for free memory: an Eden killed by the kernel
  had looked like a crash.

- **Pause menu as on Switch 2** (footage: TARGET-LAYOUT.md). Eight assist panels, one per column and row, in the players' colours. Players
  5-8's are a second copy of the pause page (id 129). What it took: the scene's page update goes from the top page down and stops at the
  first input owner, so a second pause page that owned input kept the game's own from ever opening: ours doesn't own any and is opened,
  closed and ticked with page 111 (`pause::DrivePanels`). The layout has eight copies of each button letter, one per colour, and the game
  animates copies 0-3: on our page copies k and k + 4 change names before the switches look them up, so SL / SR and the d-pad icon work.
- **Pause menu run by another kind of controller**: with player 1 on a Pro Controller and player 5 on a sideways Joy-Con, controller No1
  changed kind when the menu was handed over, and the game showed the controller screen over and over. No1 now keeps its own kind and
  connection; only buttons and stick come from the menu player, turned back into No1's raw layout (`npad::HandOver`, unit-tested).
- **HUD of players 5-8**: all HUD objects run for them now, FINISH banner included (extra FINISH pages; the game's page ids ran out, more are
  taken from unused ones); hidden while paused. A next race is recognised as a new one.
- **Podiums**: on the parts screen players 5-8's karts open their glider and turn like players 1-4's and show their own body, tires and
  glider (each has a copy of the menu controller's state). Same size and spacing for all eight.
- **Character / parts screens**: reels at Switch 2's measured place and width, button hints in the players' colours.

- **Particle effects of players 5-8** (`effects.cpp`): their views showed none (no drift sparks, boosts, dust, hits). The game lists the effect
  groups each view draws every frame, for views 0-3 only (108A2C, 1093E4); views 4-7 get their lists now: own kart and the nearest one ahead.
  The lists hold 32 entries and must be emptied every frame, on the menus too (an overflow stopped the character screen once).
- `scripts/build.sh` fails when the compile fails (it returned success and the old build was tested).

- **Blooper ink and speed lines of players 5-8.** Ink is drawn by a 2D effect layer per view (3C8C1C), and there are four: view 0's is drawn
  again in each extra cell with that kart's group (31 + kart). The Blooper itself (283A4) also inked only the karts of local players 1-4: in a
  Grand Prix players 5 and 6 had black karts and a clean screen; karts 5-8 pass that check now (283F8). Seen on all eight screens by calling the
  Blooper's own ink function in a race, stronger for the karts further ahead, as the game does. Speed lines start only for a kart found in the game's 4-view table (14E7D4), so karts 5-8 look themselves up as view 0's.
- **Lakitu for players 5-8** (`lakitu.cpp`): start lights, lap sign, finish flag. One object per view, made from the view table (7E9D40);
  players 5-8 get one each, tied to views 4-7. The game's own view setter (10F120) switches views above 3 off.

- **Pause menu with 5 / 6 players**: player 4's panel lay on player 1's (their picture is in the bottom row of the 3-column grid); panels follow the
  grid's rows now. `emu/podtest.sh` fails when it never reaches the character screen (it reported "0 crashes" from the title screen).

Checked in the emulator in strict mode, with no stop and no bad access: VS races with 5, 6, 7 and 8 players, an 8-player one to the results with
FINISH and Lakitu's flag for all eight; battles with 5, 6 and 8; 7 players with "No COM"; a 6-player Grand Prix into its second race; the pause
menu with 5, 6, 7 and 8; quit by player 5, then a single-player Grand Prix; the podium test; repeated boots.

Known gaps then: see the entry above.

## 2026-12-13 (emulator): players 1-4's parts-screen karts with 5-7 players fixed; boot null reads narrowed down

- **Fixed: players 1-4's karts missing on the parts screen with 5-7 players** (player k+1's kart when player k+5 isn't playing). Cause:
  the UI controllers (1481C8, kart +0x30) of podium58's menu karts 5-8 belong to player -1; the one of an absent player's podium kart took
  player k+1's kart off its platform when the parts screen came up (bisected: with every player -1 controller stopped the karts stayed in
  every run; the earlier "skip B's reel fill / page show" bisect only looked like it, those runs had that hook). Now the controllers of the
  podium karts of absent players don't run (8-kart menu director only); present players 5-8's run (stopping them all gave their podium
  karts the menu's gold-coin placeholder). Emulator: 5, 6, 7, 8 players: every kart on its platform, players 5-8 in their characters;
  a 7-player race after it clean.
- **Boot null reads (SOLVED 2026-12-22, see the top entry; the "timing race" conclusion below was wrong)**: not a regression (the last commit does it too, 1 of 8 boots); podium58 alone
  2 of 10, podium58 without wide mode 2 of 12, without podium58 0 of 10; with Eden's GDB stub attached 0 of 14 (the stub slows the boot:
  a timing race). Same state in good and bad boots: the menu karts' states, masks, controllers, player infos, the karts' and units' null
  fields and their sub-objects (kart +0x10..+0x40, unit +0x50..+0x78); not the sound loads; not the extra layers' cameras. Static scans for
  the read offsets found nothing kart-related. Stopping every player -1 menu controller only removed the 0x362 reads. Failed heap
  allocations (ExpHeap::tryAlloc 605BD4 returning null) are the same two in good and bad boots (0x10E0 / 0x10F0-0x1130 from 7524D8).

## 2026-12-13 (emulator): more Switch 2 comparisons: parts icons of players 5-8, empty slots, boot null reads

Frames from three more Switch 2 videos (the 7/8-player GP video IMZ9pAVPI2s, the 8-player guide 0M7p36sg6rs, the update tour
apuW25CqRZs; contact sheets drawn in the in-app browser) against Eden screenshots of ours:
- **Parts screen: players 5-8's boxes were empty** for parts drawn in the character's colours (Standard Kart, Super Glider ...: Luigi's
  green). Those icons are loaded per character in batches by the icon holder (settings 8BF0B0(3) +0x1B0): begin 40C360 (drops all),
  request 4104A8(holder, &character, variant = 41FFD8(&picks)) per decided local player, commit 40C29C; only players 1-4 were
  requested. Now (hook on the commit, dual8) players 5-8's are requested too. The request list holds 64 (players 1-4 fill it, and
  4104A8 past the end overwrote entry 0), so it points at a list of 128 in the mod; the texture heap (+0x10, 7.1 MB) holds ~64 icons
  (100-115 KB each, measured), so players 5-8 are added while the distinct icons stay within 64 (repeats dropped; shared characters /
  colour groups cost nothing). A player 5-8 that doesn't fit gets player 1's colours (their reels' lookup character +0x278 is set to
  player 1's each frame) instead of empty boxes. Emulator: 7 players (Morton, Mario, Luigi): 37 icons, players 5-7 in Luigi's green;
  `iconstress` (test flag, 4 more characters): 57 icons, 2.9 -> 0.6 MB left, the 4th one in player 1's colours.
  (A hook on the lookup 41071C for this caused null reads; dropped.) Also B's reel item slots start marked "nothing shown" (473F50
  skips an item equal to the one it shows; new reels "showed" item 0).
- **Empty slots (5-7 players)**: Switch 2 keeps the absent player's panel as a grey "----" banner (character screen) and a grey empty
  strip + banner (parts screen); ours hid them. Now the game's empty slot shows (B's group not hidden), greyed (TintTree hue -1, the
  banner included), and the character screen's name text set to "----" (8ADC54 = TextBox SetString with a UTF-16 string).
- **Open (fixed: see the entry above): players 1-4's karts on the parts screen with 5-7 players**: the kart of player k+1 whose B slot (player k+5) is empty shows
  an empty platform on the parts screen (5 players: players 2-4; 7 players: player 4), also without podium58. Ruled out: kart state,
  view mask (+0x362), per-view switches (16D07C -> 173448, mode), menu controller states (14A31C), racer record loads (none at the
  switch), B's picks for those slots (mirroring player k+1's into B changed nothing). A new pick (any part) brings the kart back.
  Re-requesting a load (state 4 + 618DD0) left it waiting for a record: reverted.
- **Boot null reads, intermittent (SOLVED 2026-12-22, see the top entry)**: in some boots (same build: ~1 in 5-8; podium58 alone does it,
  2 of 10; without podium58 / podium8chars 0 of 10) about 2500 null reads a second start in the first frames of the menu's 8-view scene
  (right after the extra layers are bound to views 4-7) and go on in the menus: 0x58 x5, 0x9C x4, 0x41 x4, 0x610 / 0x42C / 0x108 / 0x48C
  x1 per frame (+ 0x362 x4 at the start). Not racers 5-8's sound loads (none happen in those boots before the title demo); not the
  extra layers' cameras. Eden takes no watchpoint on unmapped addresses (E01) and with the GDB stub the bad boots didn't happen in 8 tries.
  The 0x362 reads come from the menu karts 5-8's UI controllers (player -1: 148444 reads the null kart's +0x362); see the entry above.
  The sound skip identifies the racer by its record's slot too. **On a console these reads
  would crash**, so a boot guard (config.cpp): with podium58, bootguard.txt is written at the start and removed after ~30 s of menu
  frames; still there at the next start -> bootoff.txt, podium58 and podium8chars off until scripts/deploy-sd.sh / emu/install-mod.sh
  remove it. Emulator: a normal start removes it after 30 s; a planted one switched podium58 off.

## 2026-12-13 (emulator): compared with Switch 2 footage again: spare cell, HUD sides, 5-7 player selection fix

Reference frames taken from the two videos TARGET-LAYOUT.md cites (opened in the in-app browser, video pinned over the page, seeked
frame by frame). Differences found and what changed:
- **5 / 7 players' spare cell** (`spare58`, in play-dual8.txt / play-dual8-wide.txt): Switch 2 starts the bottom row at the left and
  shows a chase camera on a kart in the empty bottom-right cell; we centred the row with black sides (0.9.9, when there was no render
  path for it). Wide mode has a free extra layer (index Extra()): it is placed in the last cell (layout::GridCell `spare`), with a copy
  of the leader's kart camera (racer list 7E7434(4)+0x1B0 -> +0x218, [kart] +0x40 = rank, 0 = first). CPU karts' cameras are built
  inactive (117DE8 with the unit's CPU flag), so views.cpp builds every kart's camera as a player camera when spare58 applies (the
  cam58 trick, now for karts 4-11). The dividers stay as for 6 / 8 players. Emulator: 5 and 7 players, the cell follows the leader
  (kart 0 -> 11 -> 10 in the log), 0 crashes, 0 unmapped accesses.
- **HUD sides** (grid58, hud::GridSides): our cells use the game's quadrant HUDs, whose item box, place and coins all sit on the
  quadrant's outer side (players 1 / 3 left, 2 / 4 right; 5-8 copy 1-4). Switch 2: coins / lap bottom left everywhere; 3 columns:
  item box left, place right; 4 columns: item box and place on the screen's outer side. Each RaceView page holds them in position panes
  (N_ItemBoxPos_00 x -218 / 218, N_RankPos_00 -235 / 235, N_LapCoinPos_00 -201 / 223; pane dump of pages 101-104), set per frame
  by the cell's column. The pages' roots come from the view objects (players 1-4: the race page's list; 5-8: hud58's own; page +0x3D0
  held the root for players 1 / 3 / 4 but not 2, and the list didn't reach player 8). Emulator: 6, 7 and 8 players match the frames.
- **Bug fixed: a 5-7 player selection with podium8chars never finished**: the podium code asked for a podium load for each of B's
  slots with a pick, unused ones included (B's absent players still hold a default pick); the game's load step only loads players in
  the game, so karts of absent players waited for a record forever (state 4) and the select flow waited for them. Requests now only
  for players in the game. Emulator: 5 players reach the race again (they didn't since podium8chars).
- Matches already (checked): 4 x 2 / 3 x 2 grids, player order, colours (HUD, results rows, select banners), minimap at the centre,
  results board over the running views, 8-panel character / parts screens.
- Not matchable: the 8-slot controller screen (Switch 1 uses the system applet; it does show 8 slots since 0.11.0). Unknown then: Switch 2's pause menu with 5-8 players (since found: see the top entry).
- Eden: `configs/emu-spare.txt` (everyday + autodrive58 + selprobe + spare58); `podium58: menu karts` state line with selprobe; the
  stateprobe pause dump also lists pages 101-104.

## 2026-12-13 (emulator): players 5-8's assists show in the pause menu

- The pause page (53C9EC) builds four switch objects per player panel L_SwitchBtns_0<slot> (51C088: +0xC8 slot, +0xCC kind 0 smart
  steering / 1 motion / 2 auto-accelerate / 3 ?); their per-frame update (51C440 with flag 0, from 51CA10) reads LocalSlot::get(slot)
  -> getPlayer (8BE068): Player +0x20C, controller +0x394, +0x209, and only redraws when the flag is 1 or the game's own state
  changed. The layout has those four panels only (pane dump of page 111 with stateprobe: N_Multi_00 / L_SwitchBtns_00..03 at the
  quarter corners, N_Single_00 for one player), so there is nowhere to put four more.
- So (pause58): when player 5-8 switches an assist with L / R while paused, the panel of player 1-4 in the same column (player 5 ->
  panel 1, ...) shows player 5-8's switches for ~3 s (180 frames): the hook swaps their values into that Player for the update call
  only and forces a redraw whenever what is shown changes (start, another press, end); a press of the panel's own player ends it.
  The menu owner's panel (player 1's, which holds the owner's settings during the pause) is unchanged.
- Emulator (everyday config + autodrive58, Eden pads 5-8's L / R moved to O / P so they no longer press pads 1-4's): player 5 paused,
  players 6-8's L / R flipped panels 2-4 to their values and they went back after ~3 s; two pauses, 0 crashes, 0 unmapped accesses.
- README: pause58 smart steering is applied since the 1728A0 fix (the "not yet" note was stale).

## 2026-12-13 (emulator): wide races with podium58 fixed (players 5-8 raced as players 1-4); load guard for wide mode and the podium

- With podium58 in the config, a wide race showed players 1-4's pictures in players 5-8's cells and players 5-8 raced as players 1-4's
  characters: the race director's init (12 karts) ran while s_Podium8 still held "the menu's 8-kart podium", so KartPlayerInfoHook gave
  karts 4-7 players 1-4's info. s_Podium8 is now set before the init. Emulator: players 5-8 on their own grid places with their own
  picks again (in a GP only the first race was affected).
- Load guard (config.cpp), for the first console runs:
  - race loads: with layers58 in the config, stage 1 switches wide mode off (layers58 wide58 podium8: back to the time-shared views
    the config also has); the old stages follow one later. Emulator: simulated hang -> stage 1 -> the next race ran time-shared.
  - podium guard (new): sd:/mk8dx-8p/podiumguard.txt is written while players 5-8's podium karts reload and removed when they are idle
    again; still there at the next start -> podiumoff.txt, podium8chars (since 0.11.0 podium58, too) off until scripts/deploy-sd.sh removes it. Emulator: a normal
    podium test leaves no file; a planted one switched podium8chars off.
  - emu/install-mod.sh also clears the podium files (KEEPGUARD=1 keeps all guard files, for guard tests).
- GP regression (everyday config + autodrive58): 4 races to the menus, 0 crashes, 0 unmapped accesses.

## 2026-12-13 (emulator): null reads from boot to the race with podium8chars fixed (racers 5-8's sound loads)

- A battle with the everyday config + podium8chars logged ~400k null reads (0x58 / 0x9C / 0x41 / 0x610 / 0x42C / 0x108, ~2500 a second)
  from the boot (7 s) until the race's director replaced the menu's. Bisected: podium58 alone 0, with podium8chars 400k. Racers 4-7's
  records (typed human for the menu director's init, which happens at the boot and is reused by the character screen) loaded their
  sound (Driver / Body SE) at the boot too; the skip only covered the character screen. Their sound heaps don't fit in the racer
  manager's heap (~1 MB free after the records), so the loads wrote to address 0 and the sound update read through null every frame.
  The skip now covers the whole time the 8-kart menu director is up (never a race). Battle, VS race and a 6-change podium test: 0
  unmapped accesses, 0 crashes. (The GP run's "autodrive58" reads were most likely the same thing.)
- Tried and dropped: typing racers 4-7 as humans only around the record setup 884BD8 instead of the whole director init (375k null
  reads in the podium test).
- Players 5-8's voices on the character screen would need ~28-55 MB for their sound heaps, which the menu doesn't have (wrong: those are the race sounds; solved in 0.11.0).

## 2026-12-13 (emulator): players 5-8's podium characters work; in the everyday config

- Round 9, the last pieces after round 8's heap-overflow fix:
  - Kart::playerInfo (89FC4C) is the current record of the kart's racer (884B50 with the Player's +0x230). Giving karts 4-7 racer k's
    own record only inside the character load (16EDDC) built the new driver model from it while the rest of the build looked its bones
    up by player k-4's character: index -1 into the model's table at +0x38 (crash at E0284 / F37AC, the "animation" crash). Now every
    caller gets racer k's own record once it is loaded (+0xD60, character >= 0), player k-4's before.
  - Karts 4-7 keep their menu controller (+0x30); detaching it left them on the menu's gold-coin placeholder.
  - The settle / animation skips of rounds 1-4 are gone (they were workarounds for the corruption): karts 5-8 animate like 1-4.
  - The load-step functor wrappers are gone: racers 4-7 get their own records at the director's init and go through the director's own
    filter / swap / load callbacks (13E2AC / 13E2E8 / 13E30C) like players 1-4; a pick change sets the kart waiting (state 4) and asks
    for step 5 with karts 4-7 idle.
  - Still skipped: racers 4-7's sound loads (Driver / Body SE): loaded, they write megabytes to address 0 (a console crash); players
    5-8's characters don't speak on the character screen.
- Emulator: everyday config + podium58 podium8chars: 10-12 pick changes in a row (Mario ... Birdo), a heavy-character run (Yoshi, Metal
  Mario, Wario, Waluigi, DK, Bowser, Dry Bones, Bowser Jr, Dry Bowser ...), each kart showing its player's character at 44-48 fps,
  0 crashes, 0 unmapped accesses; the race after the screen starts normally (0 / 0). `podium58` + `podium8chars` are now in
  configs/play-dual8.txt / play-dual8-wide.txt. emu/podtest.sh: the podium test (pick changes, screenshots, crash / unmapped counts).
- Grand Prix regression (everyday config + autodrive58, MODE=gp): 4 races, standings, back to the character screen, 0 crashes. Eden
  logged ~680k null reads (0x58 / 0x9C / 0x41 / 0x610 / 0x42C / 0x108) in that run, from autodrive58 (the test-only switch of the
  players' karts to the CPU): the same GP without it, and the podium / VS runs, have none.

## 2026-12-12 (emulator): podium8chars round 8: the 7-round "freeze" found (a double load overflowing a kart heap); null accesses fixed

- Root cause of rounds 1-7: with `own8`, the mod's load-step filter wrapper accepted racers 4-7 in every step (players 1-4 go through
  the director's filter 13E2AC: kart state 4 only). Each kart 4-7 was loaded and swapped twice in a row, the second reload building
  into the set heap the first one was still filling. Its 1.5 MB set heap (podium58 halves the game's 3 MB) overflowed: operator new
  (5FA960) returned null for the Piranha Plant's effect user (13461C, 0x278 B), and setting up a null xlink2 user (8CAB08) corrupted the
  effect system -> jump to 0 in 780574 (0 fps). Found with tools/gdbcrash.py (new: waits for the stub's exception stop, dumps registers
  and memory) and a probe on 8CAB08 (last call: user 0x0) and on operator new (current heap 1.5 MB, free 0x240).
- Fixed in docs/wip/podium8chars-round8.patch: own8 uses the director's filter; a pick change of players 5-8 sets the kart to state 4
  ("waiting for its record", as the menu's 3DEF38 does for 1-4) and asks for the step only with karts 4-7 idle (state 3); racer k's
  own record only once loaded (+0xD60, character >= 0), player k-4's info before (the first build from the empty record showed the
  menu's gold-coin placeholder). Result: each kart 4-7 now loads once per change, no overflow, the screen keeps 45-47 fps after the
  first reloads and the name plates follow players 5-8's picks.
- Still open: the second pick change crashes in the kart's menu animation update (F37AC / E0284 under E0024: an animation index kept
  on the kart's persistent animation objects (+0x898, +0x860) runs past the new model's table at model +0x38); skipping ED7C0 / EDFC8
  for those objects is not enough. Players 6-8's podiums still show the gold coin, player 5's borrows player 1's character.
- Heaps (measured): the menu kart director's heap (13DA54, ~25 MB) comes from a 210 MB game heap with ~120 MB free at that point, but
  the 100 MB stage heap is taken from it later, so the director can't simply grow by 24 MB (the stage heap then failed). With the
  double load gone, players 1-4's (and 5-8's) reloads fit in the halved 1.5 MB sets (a set uses ~1.25 MB).
- Everyday build fixes: Kart::setViewMask (16F060) is skipped for a null kart (the menu UI asked for player -1's kart and wrote to address
  0x362: a console crash); pause::RaceState / RacingNow reject a bogus race info pointer (1 on the character screen; the stateprobe log
  read address 0x39). Emulator, play config through a race: 0 unmapped accesses, 0 exceptions (was 8484).

## 2026-12-12 (emulator): results rows of players 7 / 8 are purple / orange

- The results board's row bar is the window pane W_BG_00 (vtable 12BF8E8) of each row (RankingRow::set 5205CC: row, &character,
  racer; layout at row +0x30 -> +0x10 -> root +0x18; ui::findPane on row +0x30 finds nothing, so the mod walks the tree). Its four
  vertex colours (+0xF0, RGBA bytes, top two lighter, alpha 0xDC) are written each frame by the highlight animation: e.g. player 3's
  coral ff6464 / ff1e1e, player 1's yellow ffff00 / ffaa00, the CPU's 000000 / 0a0a0a at alpha 0xB4. Frames 10 / 11 just repeat 8 / 9.
- Players 7 / 8 now take frames 3 / 1 and hud::RowsTick (scene update) writes purple b450ff / 781ec8 and orange ffa032 / e66400 over
  them, only for rows whose frame RowHighlight replaced (team races keep their team colours). Emulator: all eight rows in their own
  colour (1-4 yellow / cyan / coral / green, 5-8 red / blue / purple / orange).

## 2026-12-12 (emulator): podium8chars round 7: the crash is in the karts' effect user setup during the reload

- Round 6 rebuilt on f57a2d8 (docs/wip/podium8chars-round7.patch: round 6 + an ExpHeap::tryAlloc probe). On this base the boot-time
  null reads and the 2.8 MB write to address 0 are gone (1 unmapped read, 0 writes), and no sead::ExpHeap allocation of 64 KB or more
  fails (hook on ExpHeap::tryAlloc, main+605BD4 = vtable 12AF078 slot 6; getSize / getFreeSize slots 14 / 15). Still 0 fps as the
  character screen opens: Eden's crash report (dynarmic "Cannot execute instruction at unmapped address 0" + backtrace) gives the path:
  record load step on the racer manager's thread (RacerLoadPhase) -> 8830D8 -> swap callback 16F100 -> KartLoadHook -> 16EE3C ->
  16DFE4 -> the driver unit ctor -> 17050C -> 122A8C -> 122CB8: the kart's Piranha Plant item object (0x218 B, 13461C, TS_PolicePackun
  model) -> 8CAB08(obj +0x190, 0, model): its xlink2 (effect) user -> 78C564 -> 78033C -> 780574, where an event object's vtable is
  garbage (0x80000000000). So the effect system is already corrupt when kart 4 rebuilds its parts.
- Ruled out: memory (no failed ExpHeap allocations), human58's unit hook (passes through in the menu), the sound loads (skipped).
  85E744 (end of the record's model load) only builds the record's audio paths (Audio/Driver/Driver_%s.bars,
  Audio/DriverMenu/MenuDriver_%s.bars). No calls from the record loader (85A000-89A000) into xlink2 (770000-7A0000).
- Still consistent with every round: reloading kart 4-7 with a character that one of players 1-4's records already holds works;
  a character loaded only into racers 4-7's records corrupts the effect system. Next: what the effect users of a kart's driver /
  kart models look up per character (xlink2 user resources by name) and where those come from for racers 4-7's records; or find
  the corrupted event list's owner with a GDB write watch on it (the crash gives x19's object: watch its vtable word from boot).

## 2026-12-12 (emulator): config files over 2 KB were cut off; pause58 in the everyday config

- config.cpp read at most 0x800 bytes of the SD config: play-dual8.txt had grown to 2139 bytes, so its last flags were silently
  ignored (seen when selprobe / pause58 appended at the end parsed as 0 and the menu script never saw the title). Buffer now 0x4000.
  Configs over 2 KB before this fix: listed in the commit; on a console with an older build, keep configs under 2 KB.
- pause58 added to play-dual8.txt / play-dual8-wide.txt. Emulator (wide): pad 5's Plus pauses, pad 5 runs the menu, its A resumes,
  and player 1's assists come back ("controller No1 is player 1's again"). The pause menu still shows players 1-4's four assist
  panels only (in the 4 x 2 grid they sit in the corner cells); the owner's switches act through player 1's panel.

## 2026-12-12 (emulator): CPU-driven players 5-8 use their items (battle scores); wide-mode battle regression

- Balloon Battle with configs/emu-play.txt (wide, autodrive58): all 8 cells right through the battle and the results board. But
  players 5-8 (driven by the CPU after autodrive's switch, like 1-4) scored 0 while players 1-4 scored 3-6: items58 kept forcing
  their item button from pads 5-8, so their AI never used an item. Fixed: no override while the unit is a CPU's (+0xD3, also
  padcpu58's dropped pads). Rerun: players 5-8 scored 4, 4, 3, 2.
- Results rows of players 7 / 8 (still the extra blue / red highlight frames 8 / 9): the results board's rows are set up by 5205CC
  (row, &character, racer, ...; layout at row +0x30, panes P_Base_00 (the bar), P_Line_00, P_RankingIconChara_00, T_PlayerName_00 ...;
  the map icons' 50A858 and 50541C also call the highlight frame function 420DA0). The bar's colour comes from the highlight
  animation's material colours, so a vertex-colour multiply (as for the item box) would only darken the red / blue: left as is.

## 2026-12-12 (emulator): wide mode: course intro and goal camera fixed; tests restore the save

- Regression with the new everyday config (configs/emu-play.txt = play-dual8 + selprobe + autodrive58 + stateprobe): VS race to the
  results, all 12 rows, players 5-8 in their colours, every cell its own player behind the board.
- Bug found: in the next race's course intro the game draws view 0 full screen (slot rect 1) and hides views 1-3 (rect 0), so
  PlaceLayers placed nothing and returned early ("another render engine"), leaving the four extra layers drawn over the intro
  (four start-line pictures in the bottom half). Fixed: in a live race the extra layers are hidden when nothing is placed (log:
  `layers58 intro: ... extra vis 0`).
- The extra layers now always draw kart v+4's camera (UpdateExtraCameras already falls back to view v's own camera when that kart
  camera isn't active): before, once player v+1 finished, view v's goal camera was copied into player v+5's cell too.
- emu/eden.sh start restores the test save (save-backup-2026-12-12; KEEPSAVE=1 keeps the current one): finished races earn coins
  and the unlock popups stopped the menu script.

## 2026-12-12 (emulator): smart steering for players 5-8 works (the assist fields were mislabelled)

- The Player's assist fields were wrong in this mod: +0x208 (and its controller's +0x394, set by 7CE99C) is **motion steering**:
  HumanSource::fill copies controller +0x35C (= the Player controller's +0x394; the Player's controller pointer is controller
  object - 0x38) into input byte 4, and HumanSource::stick (179EC8) then adds the gyro (7C8924, controller vfunc +0x80).
  **+0x20C is smart steering**: the driver unit setup 1728A0 turns it into unit +0x1CC bit 0x2000 and the kart's assist object
  (150C30 on unit +0xA0). +0x209 auto-accelerate (unit +0xEF). Found with GDB read watchpoints (tools/gdbwatch.py WATCH_KIND=3):
  nothing in a race reads +0x208 / controller +0x394; the input's byte 4 is read only in the stick code.
- 1728A0's second argument is "player index < 4" (call at 1726E8), so for players 5-8 the game always switched smart steering off.
  drive58 now runs 1728A0(unit, true) whenever a player 5-8 unit's bit disagrees with the player's setting (race start, respawn, a
  switch); racers.cpp writes +0x20C (and leaves +0x208 motion off: their pads give no gyro); pause.cpp swaps the fields with their
  real meanings.
- Emulator (configs/emu-smart-wide.txt: assist58 = smart steering + auto-accelerate for 5-8, wide mode, no input): before, players
  5-8 drove straight into the wall by the start; now they drive the course on their own (2nd-6th place 35 s in, on the track
  through the first turns, the smart steering antenna on their karts) while players 1-4 (no assists) stay on the grid.

## 2026-12-12 (emulator): the everyday config is now wide mode; time-shared views are wrong in Eden (races too)

- Battle with time-shared views pinned down: with the shared views held on kart v+4's camera (`camhalf1` test flag) every cell
  shows players 5-8 correctly, so the camera switch works. Without `blank58` all 8 cells are right but about one shot in 8 shows a
  wrong player in a cell (the flicker blank58 is for). With blank58, every pattern tried (shown frame shifted, `block=2 hide=1`,
  hidden frames keeping the layer in its last shown cell, a tiny rect instead of hiding, which crashed Eden below one pixel) and the
  camera switched in the render sync instead of the camera calc: both rows of a column show the same picture.
- The same happens in VS races (same star Mario, same particles in both rows; only the HUDs differ), and with the 2026-10-31 build
  in today's Eden, so it isn't a regression of the mod: time sharing doesn't come out right in this Eden setup. On the console
  `steady58` never had a working run (runs 20-20c hung loading).
- Wide mode (layers58 + wide58) is right everywhere tested: VS race and Balloon Battle, 8 shots each, every cell its own player
  (Eden ~27 fps vs ~43 for time sharing). **configs/play-dual8.txt is now the wide setup** (same as play-dual8-wide.txt); the
  time-shared one is configs/play-dual8-shared.txt.
- `widebattle58` (new): with layers58 + wide58 + the views58 flags, battles are drawn with the eight real views and races stay
  time-shared (race info +0x8: 3 battle, 1 VS race). Emulator: battle all 8 cells right; the race used time sharing (43 fps).
- emu/eden.sh: TITLE_WAIT (seconds to wait for the title; with the GDB stub on boot is slow). tools/gdbwatch.py: WATCH_KIND
  (3 read, 4 access watchpoints; Eden accepts 4-byte read watches), WATCH_REGEX / WATCH_OFF (take the address from a log line).

## 2026-12-12 (emulator): podium8chars round 6: the "GPU freeze" is memory corruption from racers 5-8's record loads

- Round 5 (own8) rebuilt on HEAD (docs/wip/podium8chars-round6.patch: round 5 + the test hooks below). Eden's own log
  (xdg/data/eden/log/eden_log.txt) shows what the mod log never did: the own8 build does ~2500 null-pointer reads per second from
  boot (Read64 @0x58, Read32 @0x9C, Read8 @0x41 / 0x610 / 0x42C, Read32 @0x48C / 0x108: a per-frame loop reaching through a null
  object, likely racers 4-7 typed as humans without a player; a normal build has none). Eden logs them and returns 0; a console
  would crash. Then, when the character screen opens and racers 4-7's records load (before any pick change), a write to 0x8 / 0x10
  (an object built at address 0) followed by ~2.8 MB of data written from 0 up to 0x2C2000: a buffer whose allocation returned null.
- With Eden's HW.Memory errors muted (log_filter "*:Info HW.Memory:Critical") it still stops: the game thread jumps to address 0
  (dynarmic "Cannot execute instruction at unmapped address 0", 3 times) in xlink2's EventELink (main+780564: ldr x8,[x19];
  ldr x8,[x8,#0x18]; blr x8, with a garbage vtable 0x80000000000), right after kart 4's reload steps (16EF8C). Same crash with the GDB
  stub attached. So the "GPU freeze" of rounds 1-5 was the game crashing on memory that the records' load had corrupted.
- Ruled out this round: the records' sound loads (Driver SE at record +0x2C0 via 89708C, Body SE +0x360 via 897FB4, both skipped
  for menu racers 4-7: same corruption and crash); the record heaps' parent (all 8 racers' holders come from one heap, evenly spaced).
  The holders (record +0xD38, vtable 12602B8; 891984 names them DriverModelResource%d / EmblemTexResource%d / TireModelResource%d /
  BodyModelResource%d / WingModelResource%d / ArmModelResource%d / DriverSEResource%d / BodySEResource%d) differ in one word:
  +0x18 = 6 for racer 4's, 0 for racer 0's.
- Next: find the failing allocation (a hook on the heap allocator logging null results with the caller, or the null-read loop's
  code first, since it starts at boot), then the ELink user for karts 4-7. tools/gdbdump.py fixed (Eden sends a second stop reply
  after the interrupt, which shifted every answer by one); with the stub on, `emu/eden.sh menu` misses the title (too slow).

## 2026-12-12 (emulator): team races with 8 players; players 5-8's smart steering blocked

- Battle with time-shared views (play-dual8 + `stateprobe` + `autodrive58`, configs/emu-battle.txt, MODE=battle): still wrong, now
  pinned down further. With the karts driving, both rows of a column show the same 3D picture (players 1-4's) while the HUDs differ
  (scores, item rings), so the cells and HUD halves do alternate. Not the cause: karts 4-7's cameras (built by cam58 at the battle's
  start, active, each following its own kart), the camera / rect half pairing (camprobe: 0 mismatches), the phase (without `phase58`
  the same), the camera data at draw time (view 0's output camera, which is also its 3D layer's camera +0x68, alternates between kart
  0's and kart 4's positions in step with the half, logged per frame). So in battle the renderer takes the view matrix from somewhere
  or at some time the race doesn't. Until that's found, battles need wide mode (play-dual8-wide: all 8 views correct); layers58 is set
  up at boot, so a per-mode switch isn't a quick change.

- Team VS race (VS Race, Teams: Team Game, configs/emu-wait58all.txt, menus by hand): the team page lists players 1-4 only, but the
  race splits all 12 racers 6 / 6 and players 5-8 get their team's colours (place number, coin / lap counter, kart flags; here 5 / 7
  blue, 6 / 8 red). The team score screen counts all 12 (red 37, blue 45 with players 5-8's points) and the game returns to course
  select for the next race. Nothing to fix.
- Auto-accelerate for players 5-8 confirmed in the game's own place: the driver unit's +0xEF (set at unit init 1728A0 from the
  Player's +0x209) is 1 for units 4-7 with `assist58`.
- Smart steering for players 5-8: **blocked**. It is per controller (Controller +0x394, set by 7CE99C; the Player's +0x208 is only
  the menu's copy, read for the unit nowhere), and players 5-8's karts' human sources all point at controller 0 (player 1's; logged
  with `stateprobe`: "controller 0 = ..."). Writing the flag there would switch player 1's. The kart-side reader of +0x394 was not
  found (byte loads of +0x394 are all UI / menu code: 41FBA4 "any local player smart?", 3FE040, 55211C); the unit's +0x28 object's
  +0x208 is something else (0 -> 1 during the race for all karts). Next step if wanted: give karts 4-7 controllers of their own
  (human source +8) or find the reader by hooking ControllerByIndex (8ACF3C) callers during a race.

## 2026-12-12 (emulator): race end for players 5-8, rumble, dropped pads, Mii, players 7 / 8's colours

- Race end (`autodrive14`: players 1-4 driven by the CPU, 5-8 idle on the grid): the race ends once players 1-4 and the CPUs are done;
  players 5-8 are placed 9-12 without racing. So slower players 5-8 are cut off today. Not the cause: the Player entries' racer
  type (+0x44 = 0 for 5-8, `wait58`, no change). The race state (race page +0x2E8 -> +0x38, 6 racing, 7 finished) is a small state
  machine (86C208: the current state +0x38 takes the pending one +0x3C); a GDB write watchpoint caught the write at 86C298 (x8 = 7).
  A second watchpoint on the pending state (+0x3C) caught the request at 39C078 (39BEFC, the sequence's update): in state 6 it asks
  the object's vtable +0xC8 (the live vtable starts at 1260858, one slot before the symbol + 0x10: 86D17C). **86D17C = "race over?"**:
  past 9:59.999 yes; else every racer whose race-info type (+0x44) is 0 or 2 must have its finished bit (racer state
  (7E7434(4)+0x1B0 -> +0x218 -> +0x68)[i] +0x3C bit 2); players 5-8's racers are type 1, so they never counted. **Fixed (`wait58`)**:
  a hook also requires racers 4-7's finished bits (within the time limit). Emulator, players 5-8 idle on the grid: the race no longer
  ends after players 1-4 and the CPUs are done (it used to go to the results); with everyone driving it still ends and shows the
  results. On in both play configs.
- `rumble58`: the game's human input fill (179990) computes a rumble level per frame from the unit flags (+0x1CC: hit / spin 0x18,
  boost 0x800080) and hands it to the controller (7C8904); karts 4-7 skip that fill, so drive58 computes the same level and sends it
  to pads No5-8 (nn::hid GetVibrationDeviceHandles / SendVibrationValue; a watchdog on the UI scene update stops the motors when the
  race input stops). Emulator: each pad reports 2 motors, no side effects; the feel needs a console.
- `padcpu58`: a player 5-8 whose pad is gone for 3 s gets the CPU to drive (Kart::setCpu); back with the pad (DriverUnit::setCpu 0).
  Not run (needs a pad unplugged mid-race).
- A Mii picked by players 5-8 (dual8 grid) keeps the slot's character (their CPU slots have no Mii data; solved in 0.11.0).
- Players 7 / 8 with hudcol58: item box frames (P_Frame_00, P_Slot2_Frame_00 / 01, picture panes, names at +0xB8) tinted purple /
  orange through vertex colours; player 8 starts from player 1's yellow frame. Emulator: player 8's ring orange.

## 2026-12-12 (emulator): podium8chars round 5, `own8`: players 5-8 fully independent of 1-4 (user's idea); still freezes

- Idea (as in a race): racers 4-7 get their own resource records and karts 4-7 never use players 1-4's data. Done by typing racers
  4-7 as humans while the menu director initialises (13D778 calls the record setup 884BD8 with the director's kart count, 8 with
  podium58): the game itself then makes both records of racers 4-7 with heaps (1.5 size factor, current heap) and the boot survives
  (records logged). Karts 4-7 no longer borrow players 1-4's player info (KartPlayerInfoHook kart - 4 remap off): built from their
  own empty records they show the default Mario, 47 fps.
- The load step's three scene callbacks are the director's own (13E2AC filter: kart state == 4; 13E2E8 swap: 16F08C(kart);
  13E30C load: 16F12C(kart) = load-finished flag +0x361). They index the director's karts, so they work for ids 4-7 with 8 karts.
- Results: karts reloaded through the game's playerInfo (which still resolved to player 1's record) ran fine for 5+ rounds
  (kart 4 included) but showed player 1's Morton. Reloaded from racers 4-7's own records (our override, or the game's own swap /
  load callbacks) they freeze (0 fps) at once. So whatever is in racers 4-7's records once loaded is what hangs, also with records
  the game made itself. Untested lead: per-character resources the menu sets up for 4 players only (audio: the race had a 4-slot
  human audio list; human58's race guard never fired in the menu).
- Code: docs/wip/podium8chars-round5-own8.patch (flag own8; on top of the round-3 code, includes main.cpp's part).

## 2026-12-12 (emulator, overnight): players 5-8's assists; podium8chars round 4 (animation calc skipped: still freezes)

- Assists: players 5-8's smart steering / auto-accelerate (pause58 L / R, or `assist58` for a test start with both on) now also go to
  their Player objects 4-7 (+0x208 / +0x209, where the game keeps players 1-4's), every race frame. Emulator, `assist58`, no input:
  players 5-8's karts drive off the grid by themselves (auto-accelerate), players 1-4's stay. Smart steering not judged (it only keeps
  a kart from falling off; nothing seen yet).
- podium8chars round 4 (docs/wip/podium8chars-round4.patch, on top of the round-3 code): the karts' animation objects are class
  D4918 (base ctor, from the set builder 16E0BC; D173C derives from it) whose update is ED7C0 (vtable slot); objects made while kart
  4-7 runs its load state step (16E8D4) are recorded and their ED7C0 skipped. Still freezes (0 fps) after the 2nd / 3rd round of
  reloads, and immediately when kart 4 reloads. A GDB snapshot at the freeze (fixed tools/gdbdump.py: GDB_WAIT, needs
  use_gdbstub=true AND use_gdbstub\default=false) caught the game thread running normal code (16F060, from 148540), so the
  freeze is likely on the GPU side (drawing the reloaded models), not a CPU hang. With wide58 added the same freeze, and players
  6-8's cells showed the menu's gold coin.

## 2026-12-12 (emulator): Balloon Battle with 8 players; wide mode needed there

- MODE=battle (emu/eden.sh menu: Battle, Balloon Battle, first arena). 8 players, no CPUs: the battle runs, players 5-8 have their
  own balloon colours (red / blue / purple / orange) and HUDs.
- Time-shared views (play-dual8): wrong in battle. In each column both cells show the same camera (players 1 / 2's in columns 1-2,
  players 7 / 8's in columns 3-4), every view is on its kart camera; the pairing of camera and cell is off in this mode (not chased).
- Wide mode (play-dual8-wide flags): all 8 cells correct, each player's own kart and balloons.
- Players 5-7's battle score counter shows 99 (player 8's counts: 1, 2). Their parts (RaceView page +0x208, 0x468 bytes, update 514804)
  read their own score objects (part +0xB8, player +0xC8 = 4..7; object vtable +0x80 = the score, 0 at the start). **Fixed**: the part
  redraws only when the score differs from the last shown (+0xCC, 0 at creation) and its init (514694, draws the first "0") only runs for
  players 1-4's pages; hud58 runs it once for the extra pages (checked against the part's vtable 1284DA0). Counters now start at 0.

## 2026-12-12 (emulator): wide mode (layers58 + wide58) survives a whole 8-player Grand Prix

- configs/emu-wide-autodrive.txt (autodrive58 + layers58 + wide58 + podium8), MODE=gp: all 4 Mushroom Cup races with 8 real 3D views
  (each cell its own camera every frame; Eden runs at ~27 fps against ~45 with time sharing), every cell's HUD in shape, results,
  standings, ceremony and trophy page; no hang or crash in ~35 min. Player 6 won the cup in that run and was listed first in blue.
- New configs/play-dual8-wide.txt = play-dual8 + layers58 wide58 podium8, for a console test: the open question is memory (8 model view
  slots per model, see 2026-12-11 wide58). Players 6 / 8's item rings keep players 2 / 4's colours (cyan / green).

## 2026-12-12 (emulator): podium8chars, round 3: holder size factor and load-done signal are not the cause

- 891984 takes a float first (s0): the menu's own call (884BD8) passes 1.5, a size factor for the records' heaps; the stage-heap patch
  called it with whatever s0 held. Fixed to 1.5, and the kart reload now also waits for the load step's "racer loaded" report (the
  wrapped load functor) besides +0xD60 (which stays 1 from the previous load while a new one fills the record). Karts 5-7 then reload
  with players 6-8's picks (characters 0, 1, 2 seen in the log) but Eden still freezes (0 fps) by the third round of reloads, and the
  podium images kept showing Mario. Code: docs/wip/podium8chars-round3.patch (on top of 913bf18; main.cpp also needs
  racers::AfterLoadPhase after the load step's Orig and the RacerLoadPhase hook installed for podium8chars).
- Note: podium8 (players 5-8's 3D podiums) only runs with `layers58` (PlaceMenuPodiums is in the layers path); the everyday play-dual8
  config doesn't have it, so players 5-8 have no 3D podium there.

## 2026-12-12 (emulator): 8-player races finish; results show players 5-8; HUD keeps its shape again; pause58 ported

- Test mode `autodrive58` (configs/emu-autodrive.txt): 25 s into a race every player's kart becomes a CPU through the game's own
  Kart::setCpu (16D9AC, reached from vtable 11BA6D8: returns if unit+0xD2, else ends a Bullet Bill, sets +0xD2 / +0xD3 and resets the
  kart's CPU driver kart+0x18 via 71570), so races end and the results come up unattended. What did not work: +0xD3 alone (players
  parked: the CPU driver is never reset), the finish-line / Bullet Bill auto drive 175F08 (Bills stuck at the start), switching during
  the intro (no player kart ever moved), clearing +0xD2 again after setCpu (kart 1 drove but its laps never counted, stuck on 1/3).
  Unit+0x28 -> +0x308 is a direction, not a position (a stuck-kart watchdog built on it fired all the time: removed).
- Race results rows of players 5-8 showed the CPU's character (icon and name) and no colour. The results take the rows from the
  PlayerMgr's 16 Player objects (8ACE28 +0x58; +0x4C player index, +0x1A0 UTF-16 name, +0x21C character, +0x220 variant, +0x22C kart),
  built at race load (icons then; names are read live). racers.cpp now gives players 5-8's picks to the racer manager's table (+0x4D1C),
  both race infos (86F7BC / 86F7D4 +0x30, same 0x1C records: map icons) and those Player objects (character, variant, name from a live
  Player with the same character or an English table), at pick time and every race frame. Row colours: 420DA0(entry) is the frame of
  the row's RaceHilightChange animation: 1-4 players 1-4, 5 CPU, 6 red / 7 blue (team; Switch 2's players 5 / 6), 8 / 9 another blue /
  red. Hooked (hud58): players 5-8 get 6 / 7 / 8 / 9 (7 and 8 have no purple / orange frame yet).
- HUD squeeze (seen again in these emulator screenshots): the per-element unsquish only ran in the layers58 path; the everyday views58 /
  grid58 path (play-dual8) never called it. hud::KeepShape now runs there, measured against the quadrant the pages are laid out for
  (half of Rect 1 each way; the slot's own rect is already the cell). Place numbers, coin / lap counter and item rings keep their shape.
- pause58 (from the research branch, c744961, without hudcol58) ported: Plus / Minus on pads 5-8 pause the race and that pad runs the
  pause menu. Players 5-8's assists: the menu's switches (51CD34) edit Player 1 while one of players 5-8 owns the menu (Player +0x208
  smart steering, also Controller::setSmartSteer 7CE99C -> ctrl+0x394; +0x209 auto-accelerate; +0x20C motion), so pause.cpp swaps that
  player's settings into Player 1 for the pause and back on resume; drive58 holds Accelerate for auto-accelerate. Smart steering and
  motion steering for 5-8 are stored but not applied yet (their karts take input from drive58, not a controller). Emulator
  (configs/emu-pause.txt, K = Plus of pads 5-8): player 6 paused, pad 6 ran the menu (pad 1's Down / A ignored), resume with pad 6's
  A restored player 1's settings. Players 1-4 have an assist panel each in the pause menu (L smart steering, R auto-accelerate);
  players 5-8 have none yet, so while paused each of them except the menu's owner switches their own with L / R (logged; no panel).
- Grand Prix with 8 players (emulator, MODE=gp emu/test.sh, 50cc Mushroom Cup, autodrive58 resetting per race): all 4 races,
  the results and standings after each race, the final standings, the award ceremony and the "Congratulations" trophy page run
  through without a crash or hang; players 5-8 are listed with their own characters and colours everywhere, and the game returns to
  the menus. Players 7 / 8 share the red / blue team frames with 5 / 6 (no purple / orange frame; tinting the row would need its
  pane, not looked at).
- dual8 bug found: when the game shows a "new parts" present on entering the parts screen (mn_Page_Present_Parts, after coin unlocks),
  players 1-4's cursors start on the new part's column and players 5-8's flow, started from A's state, never accepts A (runs j, d).
  Open: moving B's cursors to A's column (tried, run m, reproducible with save-backup-2026-12-12/old-60coins) does not help; B's body
  reel stays empty, so B's reels after a present are the next thing to look at. Also ruled out (present runs pr, logs in the work
  drive's scratch): B's parts cursor page state (both 4), clearing the low 4 bits of B's flow flags +0x1A8 (8000001F vs A's 80000010
  only after a present), copying A's present-only words (+0x184, +0x228 / +0x22C = the new parts 0x31 / 0x27, +0x490..+0x498) into B
  at its start, a second present for B (none is opened). Possible way round: keep the present from showing in 5-8 player sessions.
  **Done (workaround)**: the parts flow opens the present (4C2700..) when a reel's +0x324 (index of a new part, -1 none) is set; a hook
  on the reel fill (4C0490) drops it for dual8 with 5-8 players. Run with the present save: no present, all 8 decided, on to the course.
  The present stays pending in the save and shows in a later session with up to 4 players. Emulator save backups for tests:
  mk8dx-work/emu/save-backup-2026-12-12 on the work drive (the race tests earn coins, whose unlock popups block the menu script).

## 2026-12-12 (emulator): podium8chars, round 2: models-loaded flag found; reloads still crash after a while

- Racer record +0xD60 = the record's models finished loading (both records of a loaded racer have 1; a never-loaded one 0). With the
  stage-heap patch, waiting for it before 16F08C: karts 5-7 reload with players 6-8's picks (seen: Mario -> Luigi -> Peach), but
  Eden still stops after some reloads, and kart 4's first reload always crashes (kart animation calc ED7C0 / F37AC, vtable +0x78 of a
  missing animation object; per-object trace: the update runs on the new kart objects with sane values right after the reload, so the
  crash comes later). Things tried that did not fix it: racers 8-11 instead of 4-7, kart index +0x40 set to 8-11, skipping the old
  set's teardown (16DDC8, 13D58C), giving bone-slot-255 objects a safe slot during ED7C0, a boot-time load of racers 4-7 (no stage heap
  at boot and the default heap has no room). Karts 4-7 being built at boot from players 1-4's records (their models later replaced by
  those players' loads) remains the main suspect.
- docs/wip/podium8chars-loadedflag.patch: the code of this round (on top of the stage-heap patch). tools/gdbdump.py needs care: with
  the stub on, boot is slow enough that `emu/eden.sh menu` misses the title, and Eden rewrites qt-config on exit (restore the stub
  setting only after Eden has stopped).

## 2026-12-12 (emulator): podium8chars with the stage heap: racers 5-8 load, the reloaded karts crash (null animation)

- The menu stage's 100 MB "HeapResident" heap (398898()+0x270 -> +0x50, 425C70) had 0xAD0600 free on the character screen. Giving
  racers 4-7's records resource holders from it (891984(rec, heap, 0), from a wrapped filter functor on the racer manager's loader
  thread) works: the load step then loads them like players 1-4's (spare record, RacerSetInfoSwap / RacerSetInfoLoad), the wrapped
  load functor (+0x4F08) reports them, and 16F08C reloads karts 4-7 from them. The 8 holders leave 0x9D840 (630 KB) free.
- The reloaded karts crash: kart animation calc ED7C0 (at F37AC) calls vtable +0x78 of an animation object taken from model +0x38
  [index +0x89A..] that has no vtable (pc 4). Without the settle skip the same calc runs inside 16DC0C, which is where the earlier
  "hang in 16DC0C" came from. So the new set's animation objects were never built: next suspects are the holders (made by hand, one
  per record, sizes fixed by 891984) or resources the scene loads per racer besides the record (menu animations).
- Code of this attempt: docs/wip/podium8chars-stageheap.patch (on top of a51e16c; plus main.cpp: racers::AfterLoadPhase after the
  load step's Orig, RacerLoadPhase hook installed for podium8chars).
- New tool: tools/gdbdump.py, a minimal GDB remote client for Eden's GDB stub (qt-config use_gdbstub=true, port 6543): start it
  before Eden, touch the trigger file when the game hangs, it prints the stopped thread's pc / sp / lr (the stop reply; main's base
  changes every boot, see the log's "main loaded at"). Turn the stub off again afterwards (Eden waits for a client at boot).

## 2026-12-12 (emulator): why players 5-8's podium karts can't change character yet (menu racer resources)

- The `podium8chars` hang (Eden at 0 fps a few seconds after a kart 4-7 reload) only happens when the reloaded character differs from
  the record's owner's: with the record of player k-4 and the same character it runs (47 fps). The driver/kart models come from the
  racer manager's per-racer resource records (sys+0x808: +k * 0x20 + 0x160, two records, current at +0x170; +0xD38 = the record's
  resource heap, made by 891984 "DriverModelResource%d" / "BodyModelResource%d" / ...; +0xD40 body, +0xD44 tire, +0xD48 glider,
  +0xD4C character). A new character is loaded by the racer manager thread (sead::Thread; messages = load steps, 618DD0 = sendMessage;
  step 5 runs when the character screen opens) into the spare record of each racer whose id (+0x2D8) is set and which the scene's
  filter functor (+0x4EE8) accepts; then the swap functor (+0x4EF8) / the step flips the index.
- Tried (reverted): racers 4-7 given players 5-8's picks and ids before steps 3 / 5, the three functors wrapped for ids 4-7, step 5
  requested with 618DD0(mgr, 5, 0) on a pick change, RacerSetInfoLoad (8920EC) called for racer k's record from the filter (loader
  thread). The record takes the character, but racers 4-7 have no resource heap in the menu (+0xD38 null) and 891984(rec, 0, 0)
  fails to make one: the menu scene only sets up resources for 4 racers. So the menu needs memory for 4 more racers' resources
  (the 8-kart director's halved KartWork heaps are the only memory freed so far) before karts 4-7 can show players 5-8's characters.
- Pads for tests: pads 5-8 are A = H (72), d-pad right = U (85) in Eden's config; `emu/eden.sh keys 1 u` moves players 5-8's cursors.

## 2026-12-11 (emulator): podium8 shots oriented like players 1-4's; character reload hang narrowed down

- Players 5-8's podium cameras are the podium camera moved with kart v's pose onto kart 4+v's (director entry +0x80, 3 x 4 column-major,
  translation +0xA4; kart v stands turned ~220 degrees), zoomed to 0.75 toward the kart: same angle and size as rows 1-2.
- `podium8chars` (still off): the loader 16EDDC now reads player k-4's real record with player k+1's picks written in for the call only
  (KartLoadHook); karts 4-7 get their menu controller detached (+0x30 = null: it was never set up, player -1); 16DC0C (30 settle physics
  steps) is skipped for karts 4-7. Load state machine (16E8D4, stepped by the director for all 8 karts): 16F08C -> state 5 -> 16EB20.
  16EB20 for kart 4: 16EEC8 and 16EF8C (-> 16CF70) return, then Eden stops before 16DC0C is reached (the set lists are well formed).
  Next: trace the rest of 16EB20 / the job lists the director submits after it (KartDirector::CalcPosition / CalcMove).

## 2026-12-11 (emulator): `podium8`: players 5-8's karts drawn on the character screen

- Karts 4-7 of `podium58`'s 8-kart menu director load at build (borrowing players 1-4's info) but stay where the menu parked them
  (-120, 5.9, -120), and their drawn models don't follow a new pose (16D82C, the entry matrices +0x80.., the unit pose all tried).
  Like the race's extra views, each extra podium view now gets its own camera (s_XCam) around kart 4+v: the podium shot turned half
  way round (the parked karts face +z), 0.55 of the distance. Their character models are shown per view with 113C88(model, on, view)
  over the kart's current set (entry +0x248 + set * 0x78, models at node +0x10); 16E184 (the game's version) only knows players 1-5.
  Result (Eden, 8 players): rows 3-4 show a 3D kart and driver each, 47 shown frames/s, stable. Not yet: platforms under them (the
  presenter's platforms stand at the origin), the turntable, and players 5-8's own characters.
- Characters (`podium8chars`, experimental): a menu kart loads driver and parts from Kart::playerInfo(kart) in 16EDDC -> 16DEF4
  (+0xD40 body, +0xD44 tire, +0xD48 glider, +0xD4C character). For karts 4-7, called from 16EDDC, the hook returns a copy of
  player k-4's record with player k+1's picks (selscreen s_BPicks), and 16F08C(entry) reloads the kart when the pick changes. The
  reload works (the right character appears) but Eden hangs a few seconds later, even for a single kart and with a valid UI player
  index; cause unknown (the reload's double-buffered set swap, states 5..10 in 16E8D4, is the next suspect).
- The menu presenter (4 player entries) is reached from the karts' menu controllers (kart+0x30, player index +0xC0, -1 for karts 4-7)
  through 8-byte thunks (427648..427698); hooks there overlap (a far hook rewrites 4-5 instructions), so the presenter functions
  430D5C / 430E58 are guarded instead (players outside 0-3 dropped). The earlier "freezes" on entering the screen were a leftover
  per-frame log loop (fixed in 44e8c79).

## 2026-12-11 (emulator): `podium8`: 3D podium views for players 5-8 on the character screen (platforms; karts not yet)

- With `layers58` + `wide58` the menu's model scene has 8 views and the four extra 3D layers are bound to views 4-7. `podium8`: on the
  8-player character screen (layout 3) extra layer v takes podium v's rect moved two banner rows down (300 layout units), its camera
  (`+0x68`), projection (view block) and layer flags (`+0xDE4`: the podium layers' bit 2 makes the view's background see-through; without
  it the cells were black). The face stand-ins are off with `podium8`.
- Platforms: presenter entry v's model (`398898()+0x270 -> +0x70`, +0x568 + v * 0x138, model +8) shown in view 4+v (`68FA38(model, 1, view)`).
- Menu karts: 16D07C sets each kart's visibility for views 0-3 only; views 4-7 kept the default and showed karts 0-3 on top of each
  other. Fixed with 16D07C's own per-view switches for views 4-7 (`173020(unit, on, view)`: body unit+0x50 via 121B0C, which is per view
  (the decompiler drops its view argument), drivers unit+0x60 141330, effects unit+0x70 116D68; `E0C14(kart+0x10, on, on, view)`; mask
  kart+0x48). The menu branch's fade calls (173448 mode 1 / E0CA0 / 173588) alone don't hide anything.
- Karts 5-8 (`podium58`'s 8-kart director) exist but never load a character in the menu (kart+0x30 +0x191 stays 0, parked at -120, -120;
  moved onto the platform with `16D82C(0, kart, kart 0's pose)`). `13D424(dir, 4.., 0)` (what the select flow calls per player) froze the
  game. The uncommitted podium.cpp experiment (two karts per view, telephoto cameras) must stay off with `podium8`.
- Next: what loads a menu kart's character (the select flow's 13D4AC -> 148038 only notifies the UI; 430E24 indexes the presenter's
  4 entries, so calling it for players 5-8 would read past them), then the coin the presenter shows in views 5-7.

## 2026-12-11 (emulator): HUD colours for players 5-8, HUD elements unsquished

- Place number colour: the rank part's colour animation (513B20, anim 1) picks per-player textures by mode +0x1DC (player 1-4; frame
  mode - 1 + 8, or + 12 below 3rd); materials (+0xE0) and vertex colours are the same for every player. Players 5-8's parts start
  from the nearest of players 1-4's textures (coral, cyan, coral, yellow) and their five pictures (+0x1A8..+0x1C8) multiply it with
  vertex colours (+0xE8) into red, blue, purple, orange. Writing material +8 breaks the picture (it isn't a colour).
- The 4 x 2 cells are half a quadrant's width at the same height: pages fitted into them drew every element at half width. Each
  positioned element under the root (containers at the origin are walked through) gets the inverse squeeze on its own scale, so
  positions still fill the cell and elements keep their shape (size: the smaller axis fit x 1.2). Both rows.

## 2026-12-11 (no hardware, emulator-verified): `wide58`: 8 real model view slots, all 8 cells correct, HUD for players 5-8

- Correction to 2026-12-09: model +0x159 is not two per-view masks. Its nibbles are per-**GPU-buffer** dirty flags (buffer index = model
  +0xC0 & 3, count +0x15A from create args +0xC: -1 = resource default, races use 2). The view count is create args **+8** -> model +0xE0
  (getter vtable +0x1F8, `6A02D4`). The shape uniform fill is views (+0xE0) x buffers (+0x15A), `62D8CC(shape, view, buf)`. The old
  widening attempt changed args +0xC (buffers), the wrong field.
- `wide58` (with `layers58`): `ModelCreateProbe` (69BB0C) turns args +8 = 4 into 8 for the call, so every model gets 8 view slots;
  the slot-sharing hooks (6E131C, 62D8CC, 62D91C, 6A0A40) are not installed; `Model::viewCalc` (6E2430) keeps the scene's mask 0x1F,
  count 8 (bits for views 4-7 added). Result (Eden, 8 players): every cell shows the full course with its own camera,
  tools/flicker.py 28.3 updates/s per cell, 0 blips, 0 wrong pictures (= time sharing's per-player rate, without sharing). ~6 min at
  the start without a hang. Not checked: memory on the console, other courses, a full race with driving players.
- Bottom row painted over the HUD (GO!, minimap cut at the row boundary; `xhide58` showed them). Cause: calcCommand (667358) sorts
  the layers' draw nodes into job lists by priority (+0x88; > 10, 1..10, <= 0; higher first) and each worker records its jobs into
  its own command buffer. The HUD's 2D layers (10) follow the game's 3D layer (592, `Layer3D::updatePriority` 68D474) on its worker;
  the extra layers (5: their render setup entry has +0x408 == 1) ran on other workers whose buffers reach the GPU later. Raising
  their priority to 592 alone did not help (still other workers). Fix (`Layer3DPassHook`, 68D1D8): the extra layers' own jobs only
  note their pass-0 render target and return; after the game layer's pass 10, each shown extra layer runs passes 0, 2-10 as one block
  on that worker. Running the extras' early passes first deadlocked in pass 7 of view 4 (views take transient GPU memory early and give
  it back in pass 9 via `6F98D0`; the pool waits when full), hence one view at a time.
- Players 5-8's HUD: their pages (one per view object) go on the race page's full-screen 2D layer (`PageLayer` +0xDC, 10) with the
  root pane scaled into the cell (`hud::Split`: base scale x cell / screen, translate to the cell centre, 1280 x 720, y up). Writing
  pane scale / translate directly needs the pane's global-matrix dirty bit (`PaneFlags` bit 4, 0x10), else nothing moves.
- Minimap stays at the screen centre (the 4-player layout), now drawn whole.

## 2026-12-09 (late, no hardware): why `layers58` (8 real views) hangs: the model class packs per-view flags into 4-bit nibbles

- Measured first, Eden, 8 players driving, `play-dual8-60` (block=1): every cell ~29 new pictures a second (tools/flicker.py updates/s 28.6-28.7,
  0 wrong pictures), 57-58 shown frames/s (rateprobe). block=3 (what `play-dual8` uses) is ~10.
- Model create `69BB0C`: the view count comes from args +0xC (or resource +0x60 -> +0x3E0) into model +0x15A; per shape (model+0x108, entries
  0x68) a GPU uniform buffer array (+0x20, 0x48 each, index `sub + stride(+0xF) * view`) is filled in a views x +0x15A loop (`69C490` is the
  same loop for later updates; `62D8CC` map / `63593C` write / `62D91C` flush).
- The blocker: model +0x159 holds two per-view masks in one byte: low nibble `(1 << views) - 1`, high nibble `(0x10 << views) - 0x10` (end of
  69BB0C). With 8 views they overlap. 30 ldrb / 37 strb of +0x159 in main, 28 of the reads in the model code (695D64..6A0190). Widening that
  means patching every reader and writer, plus the other 4-wide per-view fields (scene units made by 722110 with +0xE0 = 4, kart model masks
  of 4 bits per set at 141590) and twice the per-model view memory.
- Decided (user: "whatever you think is better"): no widening; players 5-8 get real views that reuse the 4 model view slots.
- Draw path (static, 2026-12-09): Layer3D draw `68D1D8(layer, passInfo)` switches on the pass (0 opaque `6AD7CC`, 1 view calc `6AD91C`, 2 `6ADA00`,
  4 / 5 / 7 / 9) and passes only the scene (`layer+0x1020`) and the layer's scene view index (`layer+0x1088`, s8; -1 = none). Binding:
  `68D4F4(layer, scene)` -> `6AB220(scene, layer)` puts the layer into the first free scene view (`scene+0xF8`, 0x3E0 each, count `scene+0xF0`,
  owner layer at view `+0x390`). Every pass works on the view struct: flags `+0x388`, own index (or parent view) byte `+8`, sub-cameras
  `+0x10` count / `+0x18` blocks of 0x370 (matrices at +0, +0x30, +0x90), GPU camera uniforms written by `6FDFAC(view+0x310, i, ...)` in the
  view calc `6A20EC`. Model draw lists per view are filled by `6E131C` (per model, per view: items of 0x48 appended to the view's queues).
- So two layers sharing one scene view share its camera uniforms. Plan: keep the scene's views 4-7 (SceneInitHook already makes 8) for the
  extra layers' cameras, but have them draw view 0-3's model draw lists (models keep 4 slots); check whether view `+8` is the slot index
  the model draw uses, and give the shared views a culling volume that covers both cameras.
- Experiment (layers58 reworked, Eden, 8 players): models keep 4 slots; `ModelDrawListsHook` (6E131C) remaps queue slots 4-7 -> 0-3 for the
  call. Boot and the 8-view scene now work (extra layers bound to views 4-7); the race hangs at 0 fps on the first frame an extra layer is
  shown. Trace (`l58trace`, flushed per line): every layer calc incl. Sub58_0..3 returns, 684EF0 returns, job lists +FA8 and +70 run on
  cores 0-2 and return, job list +138 core 0 returns; the hang is in a later job-list run (+138 core 1/2 or +200), i.e. in a scene job
  for views 4-7 on a worker. Next: log the job entries those lists hold (which scene / view) and look for other per-view arrays indexed
  by view 4-7 (scene units from 722110 sized by +0xE0 = 4, the 0x360 object made with view count at +0x238).
- 2026-12-10, emulator iterations (`emu/test.sh <config> 8 <regex> [shot]`, ~200 s per run, refuses to start with < 9 GB free):
  1. `ModelDrawListsHook` must keep queues 4-7 remapped to slots 0-3 permanently (the culling after 6E131C reads them again).
  2. `Model::viewCalc` (6E2430) in the race gets view mask 0x1F and count 8: both capped to the 4 slots (mask bits 5-8 cleared,
     count 4), else culling writes views 4-7 into 4-slot models (hang in the job, frame 1).
  3. Pass 4 (`6ADB80`, deferred G-buffer) of view 4 hung in `6B40DC` ("Model(GBuffer/Opa+AlphaMask)") -> `6A1D98` (queue draw):
     the model draw reads the scene view's index byte `+8` for per-model / per-shape view data. Setting views 4-7's `+8` to 0-3
     (share.cpp BindExtraLayers) fixed it: **frames 0-1 render; first picture of 3D in players 5-8's cells.**
  4. With `+8` shared, partner views (v, v+4) share slot v's CPU state (the per-view G-buffer object `scene+0x4218`, 8 exist, all
     with the same render-target textures) and deadlock when their passes run on two workers (frame 2). A per-pair lock around
     `Layer3D::pass` gets to **frame 6**; frame 7 deadlocks (passes of views 0 / 5 / 6 open inside the game: a pass waits on its
     partner while the partner's thread waits for the lock).
  5. Tried: `+8` kept at 4-7 (own G-buffer objects) and only the shape accessors `62D8CC` / `62D91C` mapped -> hangs at frame 1
     (other model-side reads of the view index).
  6. The frame-7 deadlock with the per-pass lock: view 0's pass 7 waits inside the game for view 4's pass 0 (passes sync across
     views), whose thread waits for the pair lock. Locking only passes 4 and 9 runs past frame 9 at ~47-60 shown frames/s and then
     freezes; the picture shows view pieces at the wrong size / place: partners overwrite each other's per-view G-buffer state.
     **Conclusion: sharing the index byte `+8` between partners is a dead end.** Views 4-7 must keep `+8` = 4-7 (own G-buffer state;
     8 G-buffer objects exist) and only the model-side per-view data must map to slots 0-3: find every model / shape read of the
     view index on the draw path (`6A1D98` -> draw context `6A09F4` -> per-item draw) and remap those, beyond 62D8CC / 62D91C.
  7. **Stable 8-view race (2026-12-10/11, Eden):** views 4-7 keep `+8` = 4-7 (own G-buffer objects), the model side is mapped to slots
     0-3 by: draw lists (6E131C queue slot, permanent), culling (6E2430 mask & 0x1F, count <= 4), the draw context's index copy
     (inline hook at 6A0A40, `ctx+0x20`), shape per-view accessors (62D8CC / 62D91C). No lock. exlaunch's trampoline pool had to grow
     (JitSize 0x4000 -> 0x8000: 81 hooks max before). Result: the race runs, all 8 cells draw 3D + HUD every frame (flicker.py:
     ~25 updates/s per cell = the game's rate; no time sharing), 25-41 shown frames/s in Eden (time sharing: 57-60), each extra camera
     on its own kart (camera log).
  8. Remaining defect: in each pair (v, v+4) one view at a time draws without the course (dark background, karts and lights only;
     which one changes between runs / moments). Sharing the item view masks of partners (entry +8 bits) did not change it. Most
     likely cause: per-view model GPU uniforms written at draw / record time into the shared slot v, so the GPU draws one partner with
     the other's values. Fix needs separate per-view GPU uniform blocks for views 4-7 in every model / shape (shape +0x20 arrays,
     0x48 descriptors, index sub + stride * view): GPU memory per model, i.e. the memory part of the widening.
  9. Missing-course analysis (2026-12-11): extra layers hidden (`xhide58`) -> base views always keep the course, so drawing views
     4-7 breaks their partners. Per-pass skip (`skip58=N`) bisection: no single pass fixes it; skipping pass 0 hangs the race load.
     Per-view arrays checked and not the cause: G-buffer objects (scene+0x4218, 8), pass-0 render setup (scene+0x3FD0+0x260, 8),
     scene view rects (distinct). Queue probe (view+0x3A0 queue 0, count +0x3C): with the culling count capped at 4, views 6-7 had
     **empty** opaque queues; the cap is no longer needed (`cap58` keeps it as an option) and now all 8 views have 200-290 items.
     The dark cells still happen: a dark cell shows effects (lights, confetti, item boxes) in the right places but no models at all,
     and it is always one view per pair (v, v+4): the base loses in pair 0, the extra in pairs 1-3. Reading: per-model GPU data
     written at command-recording time into the shared slot v; the GPU runs later, so the first-recorded partner draws its models with
     the other's data (off screen). Sharing the models' 4 slots cannot be completed: models need 8 real view slots (the widening:
     +0x159 4-bit masks, per-view arrays, 2x per-view model memory).
  Next: find what pass 4-7 of a view waits on from its partner (or the model-side reads of `+8` on the draw path from `6A09F4`'s
  draw context), so partners can run in parallel without the lock. Trace tooling in main.cpp: `l58trace` (frame stages, job lists
  with callers), `l58job` (per worker: model view calc, draw lists, Layer3D passes, pass-4 callees), all under `layers58`.
- Cheaper alternative to look at next: two passes per frame over the existing 4 view slots (calc + draw players 1-4, then calc + draw players
  5-8 into the extra layers), which needs the per-view uniform buffers not to be overwritten before the GPU has drawn the first pass.

## 2026-12-09 (no hardware, emulator-verified): the 8th human kart crash found and fixed (`MaxHuman` 3 -> 4)

- Cause (static, Ghidra + disassembly): race audio's per-kart setup registers every kart whose unit is human into
  `mgr+0xA0[mgr+0x104]` (main+AC348..AC3A4) with no bound. The array has 4 slots (+0xA0..+0xBF); +0xC0 / +0xC8 / +0xD0 hold
  other kart-audio pointers, so humans 5-7 silently overwrote those (why 7 worked), and an 8th writes +0xD8, which the
  per-frame loop AA16C (`mgr+0xA0[k]+0x258` -> vcall +0xA0) then calls: the run-23 crash.
- Fix (`game::AudioHumanReg`, inline hook at AC35C, with `human58`): once 4 humans are in, the store sequence runs on a
  stand-in manager (the real one's +0x28 copied, which the game's next call `8E414` reads), so humans 5-8 leave the real
  manager alone. `drive::MaxHuman` = 4: player 8 drives kart 8 with controller No8. This also stops 5-7 player races from
  overwriting the +0xC0.. fields.
- **Verified in Eden** (8 players, dual8 select screen, emu-dual8 + vpad58 + probe): all four extra karts built human, the guard
  logged 4 kart-audio objects kept out, the race started (`12 karts (menu asked for 8 players)`), eight cells and HUDs at 60 fps,
  no crash. Holding A on pads 5-8: `drive58: player 5..8 ... input 001`, and karts 4-7 moved to 5th-8th ahead of the idle
  players 1-4 (9th-12th). Player 8 drives kart 8.
- Eden ran with NVIDIA's 595.99.02 user-space libraries (extracted from the .run, `emu/nvidia-595.99/`, chosen by `emu/env.sh`
  only while the loaded kernel module is 595.99.02) because the system libraries were upgraded to 595.112 without a reboot.
- Seen again in the same run (old, emulator timing): at one instant each shared cell pair (1/5, 2/6, 3/7, 4/8) showed the same picture.
- Unknown: whether race music intensity / lead-player audio now ignores players 5-8; console untested.

## 2026-10-31 (no hardware): selected-part boxes for players 5-8; what 3D podiums for 5-8 need

- Kart parts screen: players 5-8 now get the selected-part box (with the arrows) on their strips, in their own colours, and it follows their cursor
  (body / tire / glider). The box objects are the four `cm_L_KPSlotCursor` parts of the parts-cursor page (table index 14, +0x1D0..+0x1E8); players 1-4's are
  shown by the menu flow, B's are shown at B's parts start with the game's setter `49AE1C(page, slot, 1)` and re-hued every frame. Also: every B page's calc / tick
  now runs inside B's context (hooks on 8BC504 / 8BC378), so pages the scene updates (cursor pages) find B's pages by id.
- 3D podiums for players 5-8 (not built): the menu's podiums are a real `KartDirector` (`7E7434()->+0x1B0->+0x238`, vtable 11BA328, 4 karts = the local players,
  entries vt 11BAC70, kart `+0x30` with load state `+0x191` == 3 when ready; character set per slot by `13D4AC(director, slot, &chara)`), created by the shared scene
  setup `3989C0` (also used by races). Podiums for 5-8 need: (1) the menu scene built with 8 karts (the racer count the menu passes; racer configs 4-7 from B's
  picks), (2) the four menu views (layout 3, rects 8-11) time-shared between kart v and v+4 every frame like race views, with the podium rect moved to rows 3-4 on
  v+4's frames and each kart's per-view visibility switched. Until then players 5-8 show their character's picture where the podium is.
- Step (1) works in Eden (`podium58`, off by default): `KartDirector::init` (13D778) builds from `86F7BC()->+0x180`; podium58 raises the menu's 4 to 8 (at
  boot and after each title demo). Three blockers fixed:
  - memory: in menu mode the director's "KartWork" heap is 0x1864000 (24.4 MB; 0x2464000 in races) and each kart takes n*3 MB + 32 KB of it (16E3DC), so only 4
    fit: the per-kart heaps are halved while the count is raised (`sead::ExpHeap::create` 605128, callers 16E564 / 16E5D0);
  - `Kart::playerInfo` (89FC4C, kart k -> local player k, null for k >= 4) maps karts 5-8 to players 1-4 while they are built;
  - the director tells the menu UI about each kart's player (148600 -> 427648 -> 430CC4, 4 entries 0x138 apart); karts 5-8 have player -1 -> skipped.
  Result: boot, title demos, the 8-player character screen (60 fps) and an 8-player race all run with 8 menu karts. Karts 5-8 are not drawn yet: they stay parked
  at (-120, y, -120), inactive (unit+0x1CC bit 0x2000 clear); karts 1-4 all stand at the origin.
- How a menu view picks its kart (for the next step): per frame `16D07C(kart, ...)` makes a kart visible in view v only if its slot `unit+0xAC` == v
  (`173020(unit, on, v)`, `E0C14(kart+0x10, on, .., v)`, mask kart+0x48; model level `141590`, masks of 4 bits per set). Each menu camera frames the karts
  visible in its view: giving karts 5-8 slot k-4 (tried, removed) made the cameras zoom out to show both karts. So podiums 5-8 need the four view rects regrouped
  (two podiums per view, e.g. P1+P3, P2+P4, P5+P7, P6+P8), the framing replaced for those views and the karts placed side by side. Not built.
- Not checked: whether 1.5 MB per kart holds every character/kart/glider combination (only the default Mario was tried).
- **Correction (same night): the podiums are not the director's karts.** Hiding director kart 0 in every view leaves P1's podium on screen, and moving director
  kart 2 (placement `16D82C(height, kart, &pose)`, pose = `17343C(unit)`, 3 columns + translation, stays put) does not move P3's podium. The podium models
  belong to the menu UI object `398898()+0x270` (one of 12 small scene objects made in 3A8EB8) with 4 inline per-player entries 0x138 apart at +0x568 (models
  at +0x570, sub index +0x630; character change `430E24` -> `42CF6C`). The director's karts only steer the view cameras: making any director kart visible in
  a view (`16D07C` path) re-targets the menu cameras to that kart (eye behind it, e.g. at the -120 parking spot), which is the "zoom out" seen before.
  So `podium58`'s 8-kart director gives no podiums. Real podiums for 5-8 need a second presenter (4 more entries with their own character models, inside
  the menu's memory) plus the regrouped views; not started. Camera facts for that step: the 4 podium cameras (`re+0x958..`, sead LookAtCamera vt 12AFD40,
  pos +0x38, at +0x44, up +0x50) are one static shot, eye (0, 20, -79) at (0, -2.1, 69.4); each layer's view block (layer+0x70) is a sead perspective
  projection with an off-axis offset: near 1, far 100000, fovy 0.977 (tan 0.532), aspect 2.0 at +0xB0, offset (0.22, 0.062) at +0xB4; podium rects are
  320 x 160 (rect units, y up), rows 160 apart. Probe: `selprobe` dumps slots, layer rects, view block and camera on the character screen.

## 2026-10-31 (no hardware): 30 pictures per player in the emulator (`play-dual8-60`: halves switch every frame)

- The time-sharing alternative to more 3D views is a faster switch: `block=1 hide=0` (the views switch between their two players every shown frame). Emulator,
  8 players driving: every cell ~30 updates a second (tools/flicker.py: 29.9 / cell, 0 wrong pictures; contact sheet: every cell its own kart and HUD every frame).
  That is Switch 2's rate. Configs: `play-dual8-60` (block=1), `play-dual8-smooth` (block=2, ~15), `play-dual8` (block=3, ~10).
- Why it can work: the scene calc already runs every frame with four views (rateprobe, Eden: job calc ~1080/s, model view calc ~5800/s at 60 shown frames/s, the same
  per-frame work as the 1-view title demo), and in the 8-player grid each view draws a cell half the size of a 4-player quarter (half the pixel fill).
- The console question: runs 9-11 measured the 4-player split there with view content changing every other frame (30). If the Switch 1 can't keep the shared views
  at 60, block=1 shows one player of a pair frozen (run 12) and block=2 / 3 are the fallbacks. `play-dual8-60` turns on `rateprobe` (one log line per 5 s: shown
  frames per second and the scene's calc rates) so the first console run answers it; the log + a capture with `tools/flicker.py` tell which block value to keep.
- Not done: reel highlight box for players 5-8 on the kart screen; real 3D podiums for players 5-8 (character pictures instead); `layers58` stays an experiment.

## 2026-10-31 (morning, no hardware): dual8 for the console: all 8 HUDs, faster shared views, podium stand-in

Emulator, 8 players, `configs/play-dual8.txt` end to end (one select screen, race):
- Every cell has its own HUD now (position 5th-8th etc.): the select-screen copies' page ids are freed when the race UI is set up, so hud58 finds free ids (before
  this the dual8 build lost players 5-8's HUD).
- Race picture rate (tools/flicker.py, 8 players, all karts driving): `play-dual8` (block=3) ~10 new pictures per player per second in every cell, no wrong / flashed
  pictures; `play-dual8-smooth` (block=2 hide=1) ~15 per player, no wrong pictures. 15 is the time-sharing ceiling at the 4-view 30 fps the game renders.
- Character screen: players 5-8 get the face of the character under their cursor, large, where players 1-4 have their 3D podiums (texture of the grid icon put on a
  spare icon picture of B's panel page, placed beside the banner). Not a 3D kart.
- `layers58` (eight real 3D views) stays an experiment: see the entry below.

## 2026-10-31 (night, no hardware): `layers58` experiment: eight real 3D views instead of time sharing (not working yet, off by default)

Goal: players 5-8 drawn every frame like 1-4 (no time sharing). What was built (`layers58`, share.cpp / main.cpp, emulator only):
- Four extra gsys `Layer3D` (ids 14-17 of the 32-entry layer table; the game uses 0-13) made at boot right after the game's (hook on `3CA44C`; ctor `68D0E4`,
  register `667A94(gsys, layer, id, name, renderer 0, heap)`), placed per frame on players 5-8's cells with their own camera (copy of the view's output camera with kart
  v+4's eye / target / up, C9568's fields) and view block. They enter the renderer's per-frame layer list (`666E54` -> `683808`).
- A 3D layer only draws what its model scene gives it: the scene binds layers to *views* (`68D4F4` -> `6AB220`, scene +0xF0 views of 0x3E0). The race scene has 4.
  Hook on the scene init `6A8FEC` (args[0] = view count) makes it 8 and the extra layers bind to views 4-7.
- Every model then needs 8 per-view slots: model create `69BB0C` takes its count from args +0xC (or the resource default) into +0x15A and the embedded g3d model
  (+0xC8, count byte +0xE0); hooked to 8. Scene-level units made by `722110` (from the scene init) keep 4 (+0xE0) and `6E131C` (per-model view calc) then crashes on
  views 4-7; forcing them to 8 at `6DB638` makes boot hang in the model create loop (`69C51C`, found with Eden's GDB stub + devkitPro gdb, see below).
- Status: not working. Big open questions: where those units get 4, how many other per-view arrays exist, and memory: every model's per-view data doubles, which
  probably does not fit the Switch 1's heaps. GPU: hardware already draws 3-4 player split at 30 fps; 8 real views would be ~15 new pictures per player per second,
  about what well-aligned time sharing gives. So for the console, time sharing (views58) stays the practical path.
- Debug method that worked: Eden `use_gdbstub=true` *and* `use_gdbstub\default=false` (edit with Eden closed, it rewrites the file on exit), devkitPro image's
  `aarch64-none-elf-gdb` with `--network host`, a command file that interrupts after N s and walks every thread's x29 chain (no symbols); the mod logs `main loaded at`
  to translate addresses.
- Also fixed tonight: dual8's select page copies kept page ids the race needs (hud58 found no free id): `selscreen::ForgetPages()` frees them when the race UI is set up.
  And a crash: grid dividers ran in the menu (`s_Placed`).

## 2026-10-31 (no hardware): dual8 back / re-entry fixed; podiums and reel highlight analysed (not built)

- Fixed: B's panels page copy is in the scene's active list, so its back-button part (owner = B's flow, 437358 -> Page::transition(owner, +0x220)) caught players 1-4's B
  and the transition was blocked: the character screen could not be left. Transitions on B's flows outside B's context are now sent to A's flow (`HoldTransition`).
  Verified: B leaves to the mode list, VS Race re-enters, players 5-8 move and decide again. B on pads 5-8 un-decides that player (game's own); B's pages never move the
  menu. Players 1-4 backing out of the parts screen take 5-8 back un-confirmed (`BackToCharaB`), second pass to "Ready!" and the course verified.
- Tried and reverted: copies of table 38 / 39 (CharaPresent / PartsPresent) for B: they are the unlock "present box" popup, not the reel highlight.
- Reel highlight for players 5-8 (A's selected-item box on the body / tire / glider strips): not a grid cursor (A's parts grid slot states are 3, the placement 8B0238 needs
  >= 4). Candidates: reel +0x324 (writers 4745EC / 474FA4 / 474FF8 / 47676C, set by the fill 474BF0 from the player's current part), the reel's own focus animation.
- Podiums: the Switch 2 screen has eight small podiums (footage). Switch 1: four 3D layers (render slots 0-3, menu layout 3, rects 8-11), all four cameras identical
  (re+0x958..), one menu driver model per local player (`MenuDriver_%s`, D88E0 from D641C, MenuDriver audio). Options: (a) four more 3D layers + driver models (needs
  the model loader for menu drivers: large); (b) time-share layers 0-3 between player k and k+4 every other frame like views58 (needs the model swapped per frame and
  pixel persistence, but the menu background is redrawn each frame -> flicker); (c) a 2D stand-in (the character's icon) at the podium spot. None built.

## 2026-10-30 (late night, no hardware): dual8 end to end: 8 players pick on one screen and race with their picks

Emulator, `configs/emu-dual8.txt` (= `play-dual8.txt` + selprobe), 5, 6 and 8 players:
- Character screen (above) and kart-parts screen for players 5-8 at the same time as 1-4. Parts: B's copies of page 49 (parts flow) and 14 (parts cursor) start when A's
  parts flow runs (`StartPartsB`): the flow's setup, A's current state handler (+0x140 object = the flow, +0x148 fn 8BB7D8) on B, reels filled by `4C0490(flow, 0)` in B's
  context (the four local Player objects' pick fields +0x20C..+0x21F are swapped in and out with B's like the race-settings pick arrays), B's parts flow gets the page
  calc (8BC504) each frame (the reels animate there), its own grid activated (8AFDD0) and placed (8B01EC) with the slot focus.
- Players 5-8 press A three times (body / tire / glider): "Ready!" banners; A's "all decided" (4C2820 -> transition) waits for them. Their picks go to racers 5-8
  (`sel::SetExtraPick`, log `racer 5 (player 6, setAndLoad): the select screen's picks`).
- Colours: rows / strips / frames of players 5-8 re-hued to their Switch 2 colours every frame (`TintGroups58`), banners exact (`ColourBanners58`), cursors.
- 5 / 6 / 7 players: B's unused rows and cursors hidden.
- Remaining differences to Switch 2: no 3D podium for players 5-8; players 5-8 have no highlight box on the kart reels; the parts screen shows the empty character board
  behind the strips (the Switch 2 one hides it); B / back for players 5-8 not handled; selection sounds for players 5-8 not checked.

## 2026-10-30 (night, no hardware): dual8 character screen works for 8 players at once in the emulator

`configs/dual8-test.txt` (sel8 + dual8), Eden, 8 players, everyone on one screen:
- Players 1-4 (game's instance A) and 5-8 (instance B: copies of pages 22 / 41-44 / 13 / 46) pick at the same time. Pads 5-8 drive B through the game's own UI input
  words: in B's context `LocalSlot_get(k)` (8BF158) +0x10 (press) / +0x14 (press or repeat) hold pad 4+k's buttons (bits A 0x1, B 0x4, Plus 0x8, Minus 0x10, Up 0x20,
  Down 0x40, Left 0x80, Right 0x100, L 0x800, R 0x1000), restored afterwards.
- B's cursors draw (B's cursor page = table index 13, activated, layer 12) and are placed by `8B01EC(grid)` run in UpdateB with B's flow holding the four slot focuses
  (UiManager +0xC68 + 8 * slot; B's CharaList copies take them while they tick, so they are re-set before the flow ticks and before placing).
- Switch 2 colours for 5-8: banners = Window content vertex colours (+0xF0), cursor frames = P_BtnCursorBase/Glw vertex colours (+0xE8); values in TARGET-LAYOUT.md.
- Decide: slot 0 decides natively; slots 1-3's decide (435BA0) is synthesized (`DecideB`). A's "all decided" transition (4BA77C -> Page::transition +0x1D0) waits until
  B's players decided; B's own is blocked. Then the game goes on to the kart-parts screen (page 49).
- Next: instance B for the parts screen (parts flow vtable 127A100: setup 4C0898, calc 4C24F4, all-decided 4C2820), parts strips for 5-8, podiums for 5-8, B's picks
  into racers 5-8 (s_BPicks = settings+0x1FB4.. while B is switched in), hide B's grid board on the parts screen.

## 2026-10-30 (no hardware): dual8, what the second select instance does now, and what is left

Verified in Eden (8 players, `configs/dual8-test.txt` = sel8 + dual8, no sel58):
- B = copies of pages 22 (panels), 41-44 (CharaList0..3), 13 (the shared cursor page, layer 12) and 46 (select flow) at spare ids. Page ids here are the *table indices* the
  `ui:` log prints (13 = what `8BF228` returns, the object holding the four per-slot cursor objects at +0x1D0).
- B's flow runs (`4B99C8` ticks only when page+0x158 != 0 and state is 4: set by hand; B has no parent flow). `4B74A4` (flow vtable +0x258) is the screen setup: it installs the grid
  navigator and places cursors; running it once for B made B's navigation identical to A's (`nav(cell, dir)` results compared).
- The grid's cursor function `8AF3F4(grid, slot, TARGET cell, dir, 1, 0)` takes the destination (neighbour from `grid+0x20` nav virtual 0) and the game's direction bits
  Up 0x20, Down 0x40, Left 0x80, Right 0x100; `8AFF64(grid, slot)` ends a move (state 5 -> 4). B's cursors are moved from pads 5-8 directly (`DriveB`, d-pad and left stick, repeat while held).
- Seen on screen: B's four banners (rows 3-4) show the character B's cursor is on (name text, colours still 1-4's); B's slots walk the grid (log: cell 0 -> 1 -> 2 -> 10 -> 18 -> 10).
- Not visible: B's cursor frames on the grid (B's cursor objects exist, distinct from A's; `+0xC0` stays 0 where A's is 1), and no podiums for players 5-8 (the 3D slots are the game's four and show the
  last character picked by anyone).
- Open, in the order I would attack them: (1) why the cursor frame is not drawn (what sets cursor obj +0xC0 / re-parents its pane under the cell: `8AD9B0`, `8AD474`, the cell's vcall +0x58);
  (2) A button / decide for B (the flow's calc reads the UI input devices of pads 1-4; B needs its own decide path or its own controller objects); (3) 8 podiums; (4) colours 5-8 for
  banners and cursors; (5) the same for the kart-parts screen (pages 49 / 47, grid of slots, `4B99C8`'s sibling) and the results screens.
- None of this is in `configs/play.txt`; the hardware baseline remains sel58 (two rounds).

## 2026-10-30 (no hardware): hardware-test baseline = configs/play.txt (5 and 8 players verified end to end in the emulator)

- Eden, `configs/emu-play.txt` (= play.txt + selprobe trace), `emu/eden.sh menu N` then `emu/eden.sh pick N`: title -> Multiplayer N -> VS Race -> round 1
  (players 1-4, A) -> round 2 (sel58, pads 5-8, H) -> race. 5 players: 3 x 2 grid, bottom row centred, a HUD in every cell, player 5 raced the character it
  picked (Dry Bowser). 8 players: 4 x 2 grid, eight cells, HUDs. No crash, no hang, 60 fps.
- For the console: `scripts/deploy-sd.sh --config configs/play.txt "/media/$USER/SWITCH SD"` (the load guard still protects against a race-load hang; stage 1 drops hud58).
  `play-hwsafe.txt` = without the sel58 menus and the HUD page if something must be bisected.
- Known limits of this baseline: the selection is two rounds of the game's own 4-panel screens (players 1-4, then 5-8), players 5-8 show players 1-4's banner
  colours, 3D podiums are the game's four; the single 8-panel screen (`sel8` + `dual8`, experimental, not in play.txt) is still being built.

## 2026-10-30 (no hardware): dual8, B's slots activated, still nothing visible for players 5-8

- Emulator input: `emu/mirror-pads.py <qt-config> 8 alt` gives pads 5-8 their own keys (H = A, J = B, T / B / Y / U = d-pad up / down / left / right, K = Plus), pads 1-4
  keep the shared ones; the previous config is in the session scratch as `qt-config.backup.ini`, to undo copy the keys back or rerun `mirror-pads.py <cfg> 4`.
  `emu/eden.sh applet [secs]` waits for the Controller Applet window after VS Race and clicks OK (the game waits on it, the screenshot only shows the main window).
- A's slot states (flow +0x904 + 8k) go 2 -> 3 inside 4B99C8 when `14A858(slot)` (a shared per-slot record's +0x191 == 3) holds; B's stay 0 / 2. B now gets what that case does
  done by hand (`dual8: B's flow state set to 4, slot states to 3, cursors on`): state 3, joined bit in +0x1A8, `8AF3F4(grid, k, ...)` per slot.
- Result: no crash, 60 fps, but pressing pads 5-8's d-pad right shows no cursor on B's side and no banner in rows 3-4: B's cursors are not drawn.
  Suspects, in order: (1) B's CharaList pages 41'-44' (spare ids 91, 94, 100, 101) are shown but their draw-table entries / layer order put them behind page 22's glass board or
  are never drawn because the scene only draws the pages in its active list (B's are not activated any more since UpdateB ticks them; ticking != drawing); (2) the cursor is a
  pane inside the CharaList layout whose group is hidden until a 'select' animation plays; (3) B's pad reads: check with `padstack` that B's calc reads pads 4-7.
- Next: activate B's pages for drawing only (UiActivate puts them in the active list: the scene update then ticks them too, so UpdateB would double-tick: use a flag), then
  dump the CharaList copy's pane tree to see its cursor pane's flags.

## 2026-10-30 (no hardware): dual8, B's flow ticks every frame (state 4); why it was idle

- Why B did nothing: `4B99C8` (the select flow's calc) only acts when the flow's state (+0x120) is 4 or 6. A gets there when the menu's *parent* flow object
  (self 0x2156..., class around 435C24, `Page::transition(parent, parent+0x1D0)`) runs its character-select state: the link in that state object activates
  pages 46 etc. (the page's state goes 3 -> 4 -> 5). B has no parent. Calling `Page::transition(B, B+0x1D0)` crashes: the state object is a link record
  (+8 from-id = page kind, +0xC to-id) whose enter function looks the pages up by id and registers the link on them (`8B1FE0` -> `8BBB40(page, link)` writes
  page+0x160); a lookup returns null for B. So B's state is set to 4 directly once A's flow runs.
- Why B was not ticked after the first frames: `8BD6D8` (scene page update, hooked as `SceneUpdateHook`) walks the active-page list (+0xB58, count +0xB50) from the
  top, ticks every page with +0x158 != 0 (`8BC378`) and stops after the first page whose +0x18C & 3 != 0 (input-owning). A's flow gets re-activated on top
  of B's pages, so B's pages were never reached. B's pages are no longer activated; `selscreen::UpdateB()` runs after each scene update, in B's context
  (nesting counted), ticking B's pages 41'-44' and the flow.
- Emulator, 8 players: B's calc runs ~60 times a second, 60 fps, no crash, A's screen unchanged. Still not visible: B's cursors and banners. B's flow skipped
  the 3 -> 4 step, which also initialises its panels / cursors (A: `4B99C8` state 3 handling, `4BE8D0` panel setup runs on page 22 at creation). Next: find
  what A's 3 -> 4 does to the panels page and the grid (cursor panes shown, banners shown), repeat it for B; then pads 5-8 on separate keys.

## 2026-10-30 (no hardware): dual8, instance B of the select pages runs in the emulator

- `dual8` (with `sel8`, without `sel58`): at the first show of page 22 after a 5-8 pick, `selscreen.cpp` creates instance B = copies of pages 22 (panels), 41-44
  (CharaList0..3) and 46 (the select flow) at spare ids (91, 94, 100, 101, 102 and the panels' 67; the spare search runs to id 255 of 135 pages: only free slots
  count). While B's pages are created, the manager's id -> page table already points at B's earlier pages, so lookups by id inside B's setup find B's pages
  (B's flow got B's panels page at +0x728). Around the calc of B's flow (hook on 4B99C8, `selscreen::EnterB/ExitB`) the table entries, the pick arrays
  (settings+0x1FB4..0x1FF3) and the pad mapping (`sel::SetBContext`: slot i -> pad i+4) are switched, then switched back.
- Emulator, 8 players: no crash; A's select (players 1-4) works as before (cursor moves, picks change). B's flow object runs its calc (probe `selcalc:`), its
  state byte (+0x120) is 1 where A's is 3. Page 44's copy also goes through 4B99C8 (count 1): that function is shared by the CharaList pages and the flow.
- Not visible yet: B's cursors (its grid icons are hidden, the cursor panes should remain) and B's banners / podiums (rows 3-4 show only the kart-name labels).
  Next: find why B's state stays 1 (A's flow was moved to 3 by the page transition machinery that B doesn't get), make its grid cursors visible, use separate
  keys for pads 5-8 in the emulator (`emu/mirror-pads.py ... 8 alt`) to test independent control.
- emulator tooling: Eden now starts in real time (60 fps): at unlimited speed menu key presses landed erratically; `stop` also ends leftover AppImage wrappers
  of older runs. Driving it by hand (`emu/eden.sh keys <gap> <key>...`, `shot`, one step and a screenshot at a time) is the reliable way; a scripted `race`
  once started Single Player.

## 2026-10-30 (no hardware): sel8 in the emulator, 8 players, round by round (manual run, screenshots)

- emu/eden.sh race: the main-menu "Down" can be lost, and an A press then starts Single Player (the solo character grid with DLC-only
  characters). The script now looks at the screen (highlighted row) and stops if the mode list (ui page 36) never opens. Several
  `race` scripts running at once did the rest: never start a second one. Driving the menus one key at a time with a screenshot
  after each works.
- 8 players, as seen on screen (Multiplayer 8p -> VS Race -> character grid -> parts -> round 2):
  - Round 1 (players 1-4): the four panels sit in rows 1-2 (half size, left P1 P3 / right P2 P4), the shared grid is in the centre and
    works. Rows 3-4 (the copy page) show only the kart-name labels: the copy has no banners, no podiums.
  - Round 2 (players 5-8): the character grid is gone, banners keep players 1-4's colours (yellow, cyan, red, green, no "Player 5"),
    and the podium (3D kart) is drawn in the wrong row (it follows the live page, the banners follow the frozen one).
  - So today the screen is NOT the Switch 2 one: two rounds of the 4-panel screens, 4 colours, 4 podiums at a time.
- What the Switch 2 screen needs and the engine lacks: 8 podiums (the render engine has 4 slots), 4 more banner colours, one
  simultaneous round with 8 cursors (the grid pages CharaList0..3 are one per local Player object; 4 exist).


## 2026-10-29 (afternoon): selection screen, what the emulator shows

- Round 2 (sel58) is the game going back to its own 4-panel character screen after players 1-4 confirm their karts: by design,
  but it looks like the screen "returning for no reason", and only 4 panels are ever visible. It is not the Switch 2 screen.
- Panel colours: CharaPanel::setPlayer (4BE55C) sets frame player+1 of the banner's colour animation; the Switch 1 layout only has
  frames for 4 colours (+4 gives grey). Calling it from the controller-read hook stalled the input thread (8p run); now called at
  the round-2 transition on the menu thread, but the page re-applies players 1-4's colours when it is shown again (screenshot:
  yellow / cyan / red / green in round 2), so it has no visible effect yet.
- 8 players: round 2 started, pads 5-8 remapped, then the run made no further progress (no picks logged) before it was stopped.
- What a Switch-2-like 8-panel screen needs (not started): a second instance of the select layout pages (like hud58's extra RaceView
  pages) for players 5-8, its panel panes moved to rows 3-4 (or all panels scaled to 4 rows per side), its centre grid hidden,
  and per-instance input (that instance's panels read pads 5-8). Layout panes for P5-8 don't exist in the Switch 1 files, so
  the panels must come from duplicated pages.

## 2026-10-29 (night): Ghidra is back; the select-panel colour is not where I looked

- Ghidra 12.1.4 + JDK 21 reinstalled on the Crucial drive (`dev/ghidra_12.1.4_PUBLIC`, `dev/jdk-21.0.12+8`, project `mk8dx-work/ghidra-proj`
  = `mk8dx_v23`, decompile with `tools/ghidra/decompile.sh`; ELF made by `tools/nso2elf.py`). Downloads in `dev/dl` can be deleted.
- Found: `PlayerColorChange` is bound in 47DCE4 (a ranking-row part: P_RankingIconChara_00, T_PlayerName_00, T_Point_00) and 520FC8
  (a record row), so it is NOT the character select panel colour. `43CE4C` (hooked as PanelColor, inert for now) sets frame player+1
  on a player-marker part of other screens, not the CharaM2 panels: in round 2 it never fired.
- The panel colours of CharaM2 / PartsM2 come from somewhere else (the page's own layout animation, probably frame = panel index
  set in the page's per-frame / setup code: look at the factories 40937C / 40A538 and the 4BE8D0 / 4BFDD0 panel functions, in
  charapanel.c). Next probe: log every 8AD3C4 / 8AD300 call between "round 2 for" and the first input in round 2 to see which
  one gets values 0..3 per panel, then add 4 in round 2.
- Honest state: players 5-8 pick character + kart and it reaches the race, but the screens don't label or colour them as players 5-8.

## 2026-10-29 (late): what the player 5-8 selector looks like, and why it is not the Switch 2 design yet

- Today round 2 re-runs the game's own 4-panel screens (CharaM2 / PartsM2, panels yellow / cyan / red / green): the panels show
  players 5-8's choices but with players 1-4's colours and no "Player 5" label. The Switch 2 screen is one shared grid with 8 panels
  (left P1 P3 P5 P7, right P2 P4 P6 P8; pink / blue / purple / orange for 5-8), see TARGET-LAYOUT.md "Menus".
- Names found in the game for that layout: animation tag `PlayerColorChange` (bound in part setup at 47DD70 / 520160 / 521004),
  panes `N_Player_00`, `N_PlayerList_01`, `L_Player_00`, `T_Player_00`, `T_PlayerName_00`, `T_Num_00`, `P_Frame_Num_00`, `P_ColorBG_00`,
  `L_Name_00`, `W_NameWin_00`, `L_Chara_00`, `L_KartSlot_00`, `L_KartPartsOKWin_00`. 8AD300 is a weight / enable setter, not the colour frame.
- Next (needs the decompiler again: Ghidra + JDK are gone with the drive incident, ~700 MB): find where PlayerColorChange is driven
  (try frame = player index + 4), and whether the layout can show the player number / label for slots 5-8; cloning panels into an
  8-panel grid is a layout-engine job (new pane groups), not a patch.
- Tooling fix: menu.sh pressed A once on the kart parts screen (needs three: body, tire, glider) and stalled in round 1.

## 2026-10-29 (no hardware): vehicle selection for players 5-8 works in the emulator

- The select screens keep each slot's picks in the race settings: four u32 per kind, one per slot: +0x1FC4 characters (+0x1FB4 a copy),
  +0x1FD4 bodies, +0x1FE4 tires, +0x1FF4 gliders (the four local Player objects mirror them: +0x210 body, +0x214 tire, +0x218
  glider, +0x21C character). Round 2's values for players 5-8 are read when round 2 ends, round 1's put back for players 1-4, and
  `racers.cpp` builds players 5-8's karts from them (the select screen wins over p5=.. picks and randpicks58).
- Emulator proof (5 players): player 5 picked character 28, body 3, tire 1, glider 6 with pad 5's own keys; the race log shows
  `racer 4 (player 5): the select screen's picks: char 28 body 3 tire 1 glider 6`; players 1-4 kept round 1's (Dry Bowser 35).
- play.txt / test8.txt now include `sel58` + `applet8`. 6-8 players: round 2 handles pads 5-8 for slots 1-4 only if those pads are
  connected (applet8 keeps as many as players); untested in the emulator beyond 5. Console untested. Not Switch-2-identical yet
  (it is the game's own 4-panel screens run twice, not one 8-panel grid).

## 2026-10-29 (no hardware): black sides, cell aspect, emulator tooling

- grid58 for 5 / 7 players: the empty half-cells beside the centred bottom row show stale pixels (the loading screen) because nothing
  draws there. The two divider panes (P_Partition_y 2x720, P_Partition_x 1280x2: plain black quads, layout space 1280x720, centre
  origin, y up) are stretched into black rectangles over those two areas every race frame (`hud::GridDividers`); the horizontal row
  divider is lost for 5 / 7 players. Emulator 5p: sides black. 6 players: only the vertical divider hidden.
- The slots that aren't shared (5 players: 1-3) now get their view's aspect set to their cell's (like the shared ones): before they
  were squashed / cropped (the "shaking edges" of the top-centre view is most likely this; no position jitter was measurable).
- Tooling: `emu/menu.sh <n> [go|round2]` (log-driven waits; keeps pressing L+R until the main menu is up), `emu/eden.sh limit`
  (Ctrl+Z, Eden turbo 200%), REALTIME=1 on start. Booting with the frame limiter off makes the game never reach its title: don't.
  The title needs ~2 minutes after boot before L+R works.

## 2026-10-28 (night, no hardware): sel58 round 2 works in the emulator (characters)

- Blocker solved: the pad remap is now done at the controller API (hooks on nn::hid::GetNpadStyleSet / GetNpadState: while round 2 runs,
  ids 0-3 read as ids 4-7, only for slots whose pad 5-8 is connected so the unused panels keep their real pads). The earlier
  pad-manager block copy tripped the game's controller check. Remap starts on a 2000-read timer after round 2 begins (the controller
  prompt event does not fire in round 2).
- `applet8` flag: the controller prompt of a 5-8 player start is called for up to N players (arg byte 1 = max), the game is handed
  4. Keeps controllers 5..N connected (the 4-player call drops them; Eden's dialog shows only the requested count). Use with sel58.
- Emulator proof: pad 5's keys (H = A, U = right, ...) moved player 1's panel, no prompt loop, round 2 ended and the flow went on.
  Where the screens keep picks: settings+0x1FC4 + 4*slot = character id per slot (copy at +0x1FB4); round 1's values are restored
  at round 2's end and round 2's characters go to players 5-8 (racers.cpp, `sel::ExtraCharacter`).
- VERIFIED (later run, `emu/menu.sh 5 round2`): round 2's character reaches the race for player 5 (log: `the select screen's character, the rest from the config's`; the select screen wins over randpicks58) and players 1-4 keep round 1's. Race picture shows a DK-like driver in the P1 and P5 cells (ids: P1 21, P5 14), not cross-checked against the id table.
- (earlier note, superseded) NOT verified: that player 5 then races as the picked character (the scripted full run timed out; `emu/menu.sh 5 round2`).
  NOT done: kart parts (body / tire / glider) of players 5-8: the parts screen's storage isn't known (not in the settings diff:
  look at the racer manager / the parts page's own state), 6-8 players (needs pads 6-8 connected, applet8 does that), console test.
- Use: configs/sel-test.txt (sel58 + applet8 + the HUD config); NOT in play.txt yet.

## 2026-10-28 (evening, no hardware): sel58 round 2 state

- Drive was dirty NTFS (dual boot / power loss): `sudo apt install ntfs-3g; sudo ntfsfix -d /dev/nvme0n1p2` fixed the mount, nothing lost.
  Turn off Windows Fast Startup and run chkdsk once; device names swap between boots (check `lsblk`).
- sel58: round 2 reliably starts (parts confirmed -> game's own back transition -> character screen). Log silence in round 2 is
  just no events, not a hang (the earlier "log stalls" were a misread). Logger spin now sleeps 0.2 ms (svcSleepThread(0) can livelock).
- BLOCKER: as soon as the pad remap (PadMgr::update 5FC03C: blocks 0-3 := 4-7, styles +0x30) is on, the game's controller check
  fails for player 1 and reopens the controller prompt in a loop (also with the copy length fixed to 0xC40-0x58, so it isn't the
  overrun). So the check reads something besides those blocks (the 4 controller objects, or the npad API itself: GetNpadStyleSet
  / GetNpadState hooks would be the other remap point: return No5..No8's state for ids 0-3 while round 2 runs, in npad.cpp or as
  hooks). Next try: hook nn::hid::GetNpadState / GetNpadStyleSet instead of the pad manager blocks.
- Then: read round 2's picks (settings+0x1FB4.. words changed by round 1: 0x1FB4 = ?, 0x1FB8..0x1FC0 = per-player flags?, 0x1FC4..0x1FD0 =
  per-player character ids, 4 entries) and write them into racer configs 4-7 (racers.cpp already reads sel::ExtraPick).

## 2026-10-28 (late, no hardware): flicker fix, first selection experiment (paused here)

- **Flicker:** measured with `emu/record.sh` + `tools/flicker.py` (60 fps frame capture, wrong frames / pictures per second per shared
  cell) and swept with `emu/sweep.sh`. `block=3 hide=2` (3-frame blocks, first 2 hidden) = 0 wrong frames at 5 and 8 players, ~10
  pictures/s per cell; `block=4 hide=2` flickered at 8 players; `block=5 hide=3` flickers; `block=4 hide=3` clean but 7.5/s. Now the
  default in configs/play.txt, run23*, test8; `configs/play-hwsafe.txt` = old block=3 hide=1 fallback (emulator timing, console unverified).
- **Selection menus (`sel58`, experimental, configs/sel-test.txt):** works so far: after round 1 (players 1-4 confirm the parts
  screen: transition from main+8BC4A8, target this+0x1D0) the mod replaces it with the game's own back transition (this+0x1F8) and
  the character screen comes up again for round 2. Settings object diffs show round 1 writes settings+0x1FB4..0x1FD0. Pad remap
  (`PadMgr::update` 5FC03C, blocks 0-3 := 4-7) starts once page 45/46 is shown (starting it earlier made the controller check
  fail for player 1 and loop the applet). NOT done: round 2 untested with pads 5-8 keys (H/J/T/B/Y/U/K in the emulator, mirror-pads.py ... alt),
  reading round 2's picks (where the screens store them: settings+0x1FB4.. area, 4 entries per player?), putting round 1 back, and
  writing picks into racer configs 4-7 (racers.cpp already reads sel::ExtraPick). `emu/menu.sh <n>` replays round 1.
- Next: run round 2 with pad 5-8 keys, diff the settings, then wire picks; then the 8p crash workaround is unchanged.

## 2026-10-28 (no hardware): player 5-8 HUDs work in the emulator, 8 players load

- **HUD for players 5-8 (0.9.12, `hud58`):** the extra RaceView page was never updated or drawn because it wasn't in the UI
  manager's active-page array (the game's calc / draw loop 8BD990 walks it, entries added by 8BD18C). It is now added on the first
  live race frame (not at setup: run 20 hung while loading with the page active), and its rank part is initialised once player
  v+1's is (513914). Result in the emulator: each extra player's cell shows its own rank, coins and lap (5-8 players, 4x2 grid with
  eight HUDs). Item box, coin/lap and rank for players 5-8 are the game's own parts bound to their kart.
- **8 players:** a race with 8 human-style karts crashes the game at its start (a loop over the karts, 0xAA16C, calls a method of
  a bad object at the 8th iteration; reproduced with kart 7 and with kart 8, with and without hud58). At most 3 extra players
  get human-style karts now (`drive::MaxHuman`); with 8 players player 8's cell follows kart 7 as an AI kart through an active camera
  (`cam58`), its HUD bound to kart 7. 5, 6, 7 players unaffected.
- Emulator tooling: `emu/setup.sh` (rebuild from the user's dump / keys / firmware), `emu/eden.sh` (start, race N, keys, shot, stop,
  setup), `emu/bracket.sh <config> <n>...` (crash / ok per player count), window activation without clicks.
- The Crucial drive lost its whole `dev/` folder after an unclean shutdown (2026-10-28 00:03) and it was rebuilt; keep the repo
  committed and the heavy files reproducible (`emu/setup.sh`).
- Known in the emulator: players 5 and 6's cells sometimes show player 1 and 2's 3D picture (the shared-view pairing, the console's
  real timing decides this); HUD colours of players 5-8 repeat players 1-4's (the Switch 2 uses pink / blue / purple / orange).

## 2026-10-27 (no hardware): the mod runs in the Eden emulator

- Eden nightly de7e6e01d4 runs the game (v23, firmware 22.5.0 copied locally, NSZ dump converted to NSP) with the mod
  and the `run22` config; `emu/eden.sh start` / `race 5` / `shot` / `stop` drive it from the keyboard (XTest, only into
  the Eden window). Everything heavy lives on the Crucial drive; setup and findings in `emu/README.md`.
- First results (0.9.11, `hardware-runs/emu-20261027-194538`): all 52 code sites match; the 5p menu path works; a
  5-player Grand Prix with `hud58` **loads and runs** (no load hang here, so the hang of runs 20/20b/20c is hardware- or
  timing-specific, or came from something the emulator doesn't do), Switch 2 grid 3 + 2 centred, virtual pad for player 5,
  random picks.
- HUD experiments in the emulator (0.9.12, flags `hudtest` / `hudswap`, default off): the extra page is never updated by the
  game's loop (main+8BC504 calls the page update for ids 101-105, not 100); calling it ourselves (`PageUpdate` 7245F4,
  `PageCalc` 8BC504) consumes its state but it still doesn't draw. The HUD parts cache their racer (rank part +0x198 / +0x1D4),
  so re-pointing the kart index (+0x1D0) doesn't change what they show. `hudswap` now puts the extra page in the real
  page's manager slot (mgr+0x30[0x65+v]) on player v+5's frames: a HUD draws in P5's cell, but its numbers equal P1's
  (not yet shown to be P5's). Unfinished: teardown while swapped is not handled.
- Open from the same run: player 5's cell shows no HUD at all (rank, coins, lap), the `hud58` probe shows the extra
  page's root pane flag staying at 0x10 (hidden) on view 0's probes while the real page's flag is rewritten; the cells
  beside the centred bottom row show the menu background instead of black. Both can now be iterated on in minutes.

## 2026-10-27 (no hardware): 0.9.11 HUD pane probe, Switch 2 menu reference

- Reference gathered (TARGET-LAYOUT.md "Menus"): controller screen with 8 slots, one shared character grid with
  4 + 4 panels, parts strips and "Ready!" banners, player colours (yellow, cyan, red, green, then pink, blue, purple,
  orange). SELECTION-PLAN.md refers to it.
- HUD: the UI draw table (mgr+0x40) is only read by cursor navigation, so run 19's switch could not work; 0.9.4's root
  pane switch is untested. 0.9.11 logs `hud58: view N probe` lines (flags the game left vs what we wrote, pane
  translate, page state bytes) so run 22 shows whether the game rewrites the flag. Style / colour per cell notes in
  DESIGN-8VIEWS.md: a cell's HUD style and colour belong to the player index, not the cell.

## 2026-10-27: question: independent views for every player?

Answer given (see below, not built): fill cost equals 4 views (8 x 480x540 = 4 x 960x540); extra cost is scene
submission (the main thread works ~6 of 16.7 ms per frame at 5 players, so the CPU probably has room; the GPU is
the unknown). Needs the engine's fixed 4-view arrays extended (render slots, camera pointers, output cameras, HUD
pages, clip views): days of RE. First measure GPU headroom without code: capture the same stock 4-player race
docked, handheld and overclocked and compare per-view picture rates with `tools/analyze_run.py <run> <capture> 4`
(30 -> 60 means fill-bound, room for independent views at lower resolution; 30 -> 30 means it is not).

## 2026-10-27 (no hardware): 0.9.10 probes for the next run; research notes

- Looked for a split-mode frame throttle: the 31 non-HUD readers of the view config's split mode only select HUD /
  camera variants; nothing halves the render rate. The frame manager's flag word (`sys+0x1B8`: bits 0x100 / 0x200 /
  0x4000 around the draw gate in `666E54`) and the renderers' flags (`+0xCB0`) are the remaining CPU-visible
  candidates: `frametrace` now records them (events X / Y / Z); `tools/frametrace_flags.py` finds bits that
  alternate every frame.
- `selprobe` flag: logs every UI page opened (with the opening code's address), shown and hidden, by name. Page ids /
  factories of the character and parts screens are in `docs/SELECTION-PLAN.md` with the approaches for selecting
  characters for players 5-8 (a second pass on CharaS / PartsS looks cheapest; not started).
- `configs/run22.txt` = run 21 + selprobe + frametrace.

## 2026-10-27 (no hardware): analysis tool, handoff doc, `rea` looked at

- `tools/analyze_run.py`: one command for a run (log facts, hang detection, with a capture per-cell update rates
  and frozen stretches; self-tested on a synthetic capture). `docs/PROTOTYPE.md`: state, gaps, next session, recovery.
- [morluto/rea](https://github.com/morluto/rea) (an MCP wrapper around Hopper / Ghidra / IDA, installed with
  `npx rea-agents setup`) looked at, not installed: it would download packages and change the agent's config, and
  the headless Ghidra scripts in `tools/ghidra/` already cover what the analysis needs.
- RE: how the game fills the 3-player layout's 4th cell (RE-NOTES): an ordinary racer-view entry in the same four
  slots, so a cinematic camera in the spare cell has no free render path.

## 2026-10-27 (no hardware): 0.9.9 centred bottom row

At the user's request: with 5 or 7 players the bottom row is centred (black
split evenly, half a cell each side) instead of leaving the spare cell in
the bottom-right corner; the vertical divider is hidden for 5-7 players (it
would cut through a view) and kept for 8. `layout.hpp` + host test updated
(symmetric margins, centre line on the border for 5 players).

## 2026-10-27 (no hardware): 0.9.8 load guard, virtual pads, random picks

The user was away (runs 20-20c hung loading, bisect run 21 not yet done).

- **Load guard**: `sd:/mk8dx-8p/loadguard.txt` is written when the 5-8 player
  layout is first applied and removed at the race's first frame. If the next
  start finds it, `guardstage.txt` goes up one stage and that stage's
  features are off for the boot (1 hud58 + frametrace, 2 grid58 / steady58 /
  blank58, 3 every shared view). deploy-sd.sh resets it. A hang can no
  longer trap the game in a loop; the stage reached says which feature hangs.
- **Race-live gating**: the per-frame HUD switch and the divider code only run from a race's
  first frame to the next race's layout (never while the scene loads).
- **vpad58 / vmirror58**: players 5-8 without a controller are driven by
  a virtual autopilot pad or by a copy of player 1's pad: test with 4 controllers.
  A PC-side injector isn't possible without extra hardware (the console takes pads from Bluetooth
  and the USB port only as a controller device).
- **randpicks58**: players 5-8 get distinct non-Mii characters and random kart body,
  tires and glider every race (rolled at the previous race's start, so the setters see a stable
  pick); `p5=..p8=` fields win. Host test (`tests/run_picks_test.sh`) passes.
- `layout.hpp` + `tests/run_layout_test.sh`: the grid / quadrant maths is
  host-tested (cells tile the screen without overlap for 5-8 players).
- Not done: in-game character / kart selection screens for players 5-8
  (a second pass of the 4-player screens with controllers 5-8; needs hardware
  sessions), results screen for 5-8, the spare cell's camera.

## 2026-10-27: run 20c (0.9.6): still hangs; 0.9.7 bisects on the console

Evidence: `hardware-runs/20261027-161522/` (log, local). Same last line as
runs 20 / 20b (hud58 opening player 5's page), so the divider move wasn't the
cause either. Two wrong guesses; 0.9.7 adds a bisect mode instead: with
sd:/mk8dx-8p/bisect.txt present, each game boot takes the next config line
(round robin), and sd:/mk8dx-8p/bisect-results.txt records the config of
every boot and "race started" when a 5+ kart race gets past loading.
`configs/bisect-run21.txt`: run 20 without hud58 / without steady58 (=
run 19's config) / without grid58 / without frametrace / as is.

## 2026-10-27: run 20b (0.9.5): same hang; 0.9.6 hides the divider instead

Evidence: `hardware-runs/20261027-160902/` (log, local). Same last line as
run 20 (hud58 opening player 5's page); the next frame's syncCameras never
ran (the per-frame HUD switch, which logs once, never did), so the main
thread stopped in game code right after the race UI setup. Since run 19
(which loaded), the only change active during loading is the vertical
divider being moved / resized every frame (run 19 only hid a pane); the
draw-table theory was wrong. 0.9.6 hides `P_Partition_y` instead (the spare
cell keeps its stale picture for now); redeployed as run 20c.

## 2026-10-27: run 20 (0.9.4): stuck loading the race; 0.9.5

Evidence: `hardware-runs/20261027-160337/` (log, local), user: "stuck in the
loading screen before the race". No crash report.

- **log**: the last lines are hud58 opening player 5's page (id 100), ~0.1 s
  before run 19 went on to the race; the per-frame HUD switch never ran.
- **inferred**: 0.9.4 no longer took the new page out of the UI's active-page
  set (mgr+0x40[id]) after opening it (run 19 did); the load waits for active
  pages to be ready, and the extra page is only shown later (mirrored show).
  The draw table still decides "active", just not what is drawn.
- **proven** (log): `P_Partition_y` is the vertical divider (2 × 720 at the
  centre); the sanity check passed.

0.9.5: the extra page leaves the active set right after opening again;
redeployed with `configs/run20.txt` (run 20b).

## 2026-10-27: run 19 (0.9.3): HUD page opened but not shown; freeze is GPU-side

Evidence: `hardware-runs/20261027-155406/` (log, local), capture
`switch_2026-10-27_15-50-57.mp4`, user: "same bugs". No crash.

- **log**: hud58 opened player 5's page (id 100) from the kart-4 view object
  and mirrored show onto it, but player 5's cell still showed player 1's HUD
  (same rank, coins, item) and only one HUD: the UI draw table
  (mgr+0x40[id]) isn't what decides which page is drawn.
- **log**: `P_Partition_x` is the **horizontal** divider (1280 × 2 at the
  centre); the sanity check refused to move it and it was hidden. The
  vertical one is `P_Partition_y`.
- **measured** (trace, every window): slot 0's layer is in the draw list on
  every shown frame and out on every hidden one, exactly as asked, in both
  pairings. The freeze in the wrong pairing is decided after the CPU (GPU
  side); no CPU signal tells the pairings apart.
- **measured** (video): player 1's cell frozen in stretches, every-4th-frame
  updates in others; player 5's cell changes every frame because the
  minimap sits over it.

0.9.4 (deployed with `configs/run20.txt`): `steady58` holds each half 3
frames and hides the first (two consecutive shown frames per block, one of
either parity: no pairing can freeze a view; ~10 pictures/s per shared
view); hud58 switches the two HUD pages per frame through their layouts'
root panes (view object +0xE0 part, +0x30, +0x10 layout, +0x18 root pane;
pane+0x58 bit 0); the 3-column grid moves `P_Partition_y` (vertical) over
the spare cell and keeps the horizontal line. `steady58` is in the play
config.

## 2026-10-27: run 18 (0.9.2): Switch 2 grid works; blank58 not phase-proof; HUD page id taken

Evidence: `hardware-runs/20261027-153810/` (log, local), the user's capture
`switch_2026-10-27_15-33-15.mp4` and report. No crash.

- **proven** (video): `grid58`'s 3 × 2 layout with 5 players: players 1-3
  on top, 4-5 below, equal cells; player 5 (Yoshi) in the bottom middle.
- **user + measured** (per-cell change, `vid18`): no flicker, but in one
  pairing player 1's cell gets no new 3D picture at all (0 changed frames for
  ~30 s) while player 5's updates; after the pairing flips (Plus) both cells
  update every 4th frame. So blank58 turns the wrong pairing into a freeze;
  it is not phase-proof.
- **log**: `hud58: can't add player 5's HUD (... spare page 0x...)`: page id
  97 already had a page in the race, so no extra HUD was opened, but show /
  hide and the per-frame draw table still went to that other page (bug).
  Player 5's cell showed player 1's HUD (the HUD layer followed the half).
- **user**: a vertical line through the middle (the 4-way divider
  `P_Partition_x` of the Race page, `rc_RaceView_Cmn_00`, runs through
  players 2 and 5 with 3 columns); the spare cell keeps a stale picture (it
  should eventually show the 3-player mode's 4th-view camera; blank for now).
- **static**: `683274` (only run when sys+0x1B8 has 0x10) is the render
  target (re)creation, not a per-frame scene capture: not the pairing cause.

0.9.3 (deployed with `configs/run19.txt`): hud58 picks a free page id per
race (63..100, top down) and only touches the page it opened; with 3
columns the vertical divider is moved over the spare cell as a black filler
(5 players) or hidden (6), after a sanity check of the pane's translate /
size offsets (logged); frametrace opens a window after every Plus press and
records slot 0's layer flags and draw-list bits after each frame calc.

## 2026-10-27 (no hardware): 0.9.2 Switch 2 layouts for 5-8 players

- **observed** (YouTube `1YMfV90srJQ`, 5/6/7/8-player races on Switch 2):
  two rows of equal cells, 3 columns for 5-6 players and 4 for 7-8, players
  left to right, top row first; the spare cell (5 and 7 players) shows a
  chase camera on the leader; minimap at the centre (TARGET-LAYOUT.md).
- `grid58` now follows those grids for every player count (was 8 only);
  in `configs/play.txt` and both run 18 configs.

## 2026-10-27 (no hardware): 0.9.1 `grid58`; hud58 race-end path checked

- **proven** (static): the race scene closes every page it opened by id
  range (`8B3B3C`: ids scene+0x20..+0x24 whose owner is the scene), so
  hud58's extra page goes away with the race; the UI manager's draw table is
  its active-page set (`72DD5C` walks only non-0xFF entries).
- Not settled: whether pages out of the table still update every frame (if
  not, player 5's HUD lags; the run will show).
- `grid58`: with 8 players, the Switch 2 order (players 1-4 on top, 5-8 below
  in 4 columns) instead of split quarters.
- Player colours: the Switch 1 HUD has colour animations for players 1-4
  only; player 5's item box ring stays player 1's colour.

## 2026-10-27 (no hardware): 0.9.0 `hud58`, a HUD for players 5-8

The user was away; work done statically, verified on the PC only (51 code
sites match, 22 imports, no exception code).

- RE of the race HUD (DESIGN-8VIEWS.md "HUD", RE-NOTES "Race HUD"): every
  RaceView page is built from one of the Race page's view objects, whose
  kart index its parts keep; the Race page drives the parts through the
  objects and sends events by kart. The UI manager keeps a per-page-id draw
  layer (0xFF = not drawn) that show / hide write.
- `hud58`: per shared quarter, one more view object (kart v+4) and one more
  RaceView page (page id 97+v); each frame only one of the two pages is in
  the draw table (player v+1's on left-half frames, v+5's on right-half
  frames, none on blank58's hidden frames) and the quarter's HUD layer
  follows the half.
- exlaunch hook pool doubled (`JitSize` 0x4000, 81 trampolines): 41 install
  sites now.
- `configs/play.txt`: now with the shared quarters (views58 slow58 phase58
  blank58 noclip58); hud58 commented until a run proves it.
- `configs/run18.txt` (blank58 + hud58), `configs/run18-nohud.txt` (fallback).

## 2026-10-27: run 16 (0.8.0): no frame timing tracks the right pairing; 0.8.1 blank58

Evidence: `hardware-runs/20261027-133415/` (log, local) and the user's
capture `switch_2026-10-27_13-31-27.mp4`. No crash, no pause in the race.

- **measured** (video vs log, offset ~81 s): in this race phase 0 was clean
  and phase 1 flickered, every time (race start, 5 Plus presses, 9 automatic
  shifts). Within a race without pauses the right pairing stays put.
- **measured**: the draw-time signal didn't follow it: the first frame of
  each pair drew longer under both phases (after a shift it took ~1 s to
  settle), so `auto58` was reacting to its own camera switching and
  flip-flopped at times (video: flicker bursts). The race-logic time has a
  fixed rhythm, but long-on-2nd went with "clean" here and with
  "flickering" in run 15. Neither identifies the frames the game takes.
- **inferred** (runs 12-16): the game takes the camera for drawing on every
  other frame while drawing every frame with the live rect (run 12: per-frame
  switching put player 5 in both halves; pairs flicker at the wrong parity).
  If a camera is held for a pair and the view is drawn only on the pair's
  second frame, both frames the game may take it on hold that camera, for
  either parity.

0.8.1 (deployed with `configs/run17.txt`): `blank58` hides each shared
view's 3D layer on the first frame of every pair with the game's own layer
setVisible (`6651A8`) and shows it on the second; layers it hid come back when
the view stops being shared or leaves its kart camera. Minus on controller 5
switches it live; Plus still shifts the pairs (with blank58 on, that should
no longer bring the flicker back). `auto58` and the pair statistics are gone.

## 2026-10-27: run 15 (0.7.6): Plus on controller 5 fixes the flicker; frame trace

Evidence: `hardware-runs/20261027-132330/` (log, local), the user's capture
`switch_2026-10-27_13-20-04.mp4` and report ("I can toggle the flickering by
pressing + on the P5 controller").

- **proven** (user + video + log): shifting the pairs by one frame (Plus on
  controller 5) switches the flicker off and on, every time (8 presses).
  Video measure (`tools/quarter_flicker.py`: frame-to-frame vs two-frame
  change in the shared quarter's halves): flicker from the race start to the
  first pause, clean after it, and each press flips it.
- **measured** (trace, `tools/frametrace_table.py`): race logic, camera
  update, syncCameras, calcFrame, frame calc, calcCommand, invokeDrawTV, the
  draw gate and the clip calc all run on **one thread**, in that order, once
  per 16.7 ms. The frame calc counter, calcFrame and shown frames stay equal
  through pauses, so the pairing problem isn't a missed or doubled frame.
- **measured**: in the 5-player race window (flickering, per the video),
  invokeDrawTV took ~88 µs on the first frame of every pair and ~118 µs on
  the second (and the race logic ~2.2 / ~2.45 ms), for all 68 frames,
  across a dropped vsync. Not seen in the demo-race windows (no camera
  switching there). Either the game's every-other-frame work, or a side
  effect of the camera switch at each pair start; one flickering window
  can't tell.

0.8.0 (deployed with `configs/run16.txt`): `pairs58` log lines once a second
of race: in how many pairs the second / first frame drew (and ran the
logic) longer. Plus shifts the pairs (as before), Minus switches an
automatic lock (`auto58`, off at start in run 16) that shifts the pairs
whenever the second frames keep drawing longer.

## 2026-10-27: run 15 (0.7.5): crash when a trace window opened; 0.7.6

Evidence: `hardware-runs/20261027-131543/` (logs of two boots, local) and
the user ("runs fine for a few seconds and then it crashes due to an
error"). No Atmosphère crash report for the game.

- Boot 1: the log stops at the title demo race's start; boot 2 got through
  the demo race, title select (5 players) and the controller screen, then
  stopped right after it. Both match the moment `frametrace` opens its first
  window (race frame 1000 of the demo race / the first frames after the
  controller screen, which count as a pause).
- **proven** (static): the event timestamp read `cntvct_el0`; the game's SDK
  reads only `cntpct_el0` (34 places, no `cntvct_el0`), the only counter
  Horizon lets EL0 read. 0.7.6 reads `cntpct_el0` (checked: no `cntvct` left
  in the build). Same run 15 steps.

## 2026-10-27: run 14 (0.7.4): whole track, no intro flicker; pairs still drift

Evidence: `hardware-runs/20261027-125112/` (log, local) and the user's
capture and report. No crash.

- **proven** (user): `noclip58` works: player 5's half no longer misses
  pieces of the track. The course intro no longer flickers (no camera swap
  while a view isn't on its kart camera).
- **user**: once the race began, the shared quarter flickered between the two
  players; after a pause and unpause it was right for the rest of the race.
  Player 5 still has no HUD and no item display.
- **measured** (log): race frames, camera calcs, camera syncs and shown frames
  equal (60/s) until the one pause (427 shown frames, odd, race logic
  stopped); camera/rect half mismatches 0. Minus/Plus wasn't pressed.
- **inferred**: run 12b (shown-frame clock) was right from the start, run 14
  (race-frame clock, same start value) wasn't, and in both runs 13 and 14 a
  pause could break or fix it. So the frame on which the game takes the state
  for drawing doesn't follow either clock: it is set afresh at race start and
  after a pause.
- **proven** (static): not the gsys frame manager's draw gate (`66771C`:
  draws when `+0x57A % +0x57B == 0`); its divisor is set to 1 by the ctor
  and never written again, so every frame is drawn.

0.7.5 (deployed with `configs/run15.txt`): `frametrace` records, per event,
which thread runs race logic, camera update, syncCameras, invokeDrawTV
(begin / end, with the camera and rect half at that moment), calcFrame,
the frame manager calc (frame counter), calcCommand, the draw gate and
the clip calc, with 19.2 MHz timestamps, in windows at race frame 1000,
after every unpause and at race frame 3000; each window is written to the
log during the next pause. camprobe also counts those steps per second.

## 2026-10-27: run 13 (0.7.3): pauses break the pairing; clip areas found

Evidence: `hardware-runs/20261027-123522/` (log, local), the user's capture
and report. No crash.

- **user**: flicker while the course loaded; after a pause P1 and P5
  flickered; after a second pause it was gone. P5's HUD showed P1's data; a
  piece of track was still invisible in P5's half; no item display for P5.
- **measured** (log): race frames, camera calcs, camera syncs and shown frames
  all equal (60/s) until the pause; then race frames and camera calcs stop
  while camera syncs and shown frames go on. The pairs were timed on shown
  frames, so an odd-length pause put them a frame out of step with the game's
  every-other-frame state (tied to race frames), and the next one put them
  back: matches the user's report exactly.
- Loading flicker: during the course intro the views use intro cameras and
  the mod still forced kart v+4's camera on right-half frames.
- **proven** (static): course clip areas. `ClipMgr::calc` (`112440`) gives
  each view the clip pattern of the `ClipArea` its target racer is in
  (`C9380` / `C8F48` + area list `7FFB60`) and hides that pattern's objects in
  the view; a view with no target (-1) shows all of them. `target58` didn't
  fix it (the HUD didn't follow either), so the view entry isn't what these
  read in races.

0.7.4 (deployed with `configs/run14.txt`): pairing clock = race frames
(starting at the shown-frame count at race start); Minus/Plus on controllers
5-8 shifts the pairs live; no camera swap while a view isn't on its kart
camera; `noclip58`: while `ClipMgr::calc` runs (same thread), shared views
report no target, so they hide no course pieces.

## 2026-10-27: run 12b (0.7.2): **a quarter shared by players 1 and 5 works**

Evidence: `hardware-runs/20261027-122418/` (log, local), the user's 133 s
capture and report. No crash.

- **proven** (video + user): with 5 players the top-left quarter shows
  player 1 (Funky Kong) in its left half and player 5 in its right half,
  both live, switching every two shown frames (`views58 slow58 phase58`).
  The user: smoother on the TV than in the capture.
- **proven** (log + video): `p5=yoshi` works: player 5 was Yoshi with player
  1's parts (copypicks), from the config pick.
- **measured** (log): `CameraMgr::calc` runs 60/s like the race logic; camera
  and rect half agreed on every race frame (mismatches only while paused).
- **user**: "a piece of the track was invisible when playing as P5": course
  parts are hidden per view by something that still follows player 1 (the
  view's target kart, or state one frame behind the camera).

0.7.3 (deployed with `configs/run13.txt`): `ahead58` applies the next pair's
camera on the uncaptured frame; `target58` makes the view entry target kart
v+4 on player v+5's frames; `hudalt` = target58 + the HUD layer follows the
half (players 5-8 get a HUD). Variants `run13-cam`, `run13-target`.

## 2026-10-27: run 12 (0.6.0 `share4`): both halves player 5; 0.7.2 pairs frames

Evidence: `hardware-runs/20261027-121504/` (log, local) and the user ("p4 was
still not visible, I had 2 p5"). No crash.

- **proven** (log): the renderer uses the camera manager's per-view output
  cameras directly: "view cams" = "render cams" = `mgr+0x5B0 + v*0x60`,
  projections `mgr+0x730 + v*0xC0` (menu ticks). During the race intro the
  views point at other cameras (type-0 requests).
- **user**: player 4's quarter showed player 5 in both halves. With the rect
  alternating every shown frame (proven in run 10) and the binding alternating
  every logic frame, the only consistent explanation with run 11's "content
  changes every other frame" is that the camera / scene state used for drawing
  is taken every other frame, always on the kart-5 parity (odd shown-frame
  count at race-logic time). 0.7.0's `views58` switching per shown frame
  would show the same.
- 0.7.2: `slow58` switches every two shown frames (each half ~15 new pictures
  a second), `phase58` starts the pairs on odd counts (run 12's capture
  frames); `camprobe` now also counts `CameraMgr::calc` calls. Deployed with
  `configs/run12.txt` (views58 slow58 phase58, `p5=yoshi`); variants in
  TESTING.md "Run 12b".

## 2026-10-27 (no hardware): 0.7.1 picks for players 5-8 from the config

- RE: the game's character and kart part id tables (`412B5C`, `40C5F4`);
  ids checked against runs 7-11 (Mario 0, Funky Kong 49, Prancer 8, MKTV
  Parafoil 10) and the Mii special cases (29, 52).
- `p5=` … `p8=` config tokens (`picks.cpp`): character / kart / tires /
  glider by name or number, `@N` colour variant; they win over `copypicks`.
  Host test `tests/run_picks_test.sh` (parser: names, aliases, numbers,
  partial picks, Mii refusal, unknown names) passes.
- Found and removed a 33 KB regression: `std::string_view::substr` pulled in
  C++ exception support (`std::out_of_range`, `__cxa_throw`, unwinder).
- `configs/run12*.txt` set `p5=yoshi`.

## 2026-10-27 (no hardware): 0.7.0 `views58` for all four quadrants

The user has no console access for a while; run 12 (0.6.0, `share4`) was
never run. Work done statically, verified on the PC only:

- `configs/play.txt` now includes `human58` and `items58` (proven in runs
  10–11): everyday 5–8 player races give players 5–8 player stats and items.
- RE: `CameraMgr::calc` (`C8B60`) / `applyView` (`C8D1C`) / `C9568`: each
  view's bound kart camera is copied into the view's output camera every
  logic frame, no blending. `applyLayout`'s 2D (HUD) layer list and slot
  flags documented.
- `views58` (`share.cpp`) replaces `alt4` / `share4`: quadrant v shows player
  v+1 (left half, with the HUD) and player v+5 (right half) for every extra
  player, switching the 3D layer's half per shown frame and the view's camera
  right after `CameraMgr::calc`. Fallback `bind58` (per-frame `bindViews`),
  `flip58` (camera side swapped), experiment `hudalt` (HUD alternates too).
- Build: 31 code sites match, 22 imports, 24 hooks (of 40). Run 12 steps and
  variants in TESTING.md (`configs/run12*.txt`).
- Tooling: `tools/xref.py` (callers, data refs, string refs, stores); the
  extracted v23 exefs now lives on the work drive
  (`/media/tomas/Crucial/dev/mk8dx-work/v23`), which survives reboots.

## 2026-10-27: run 11 (0.5.5): **player 5 uses items**; how the 4-way split draws

Evidence: `hardware-runs/20261027-082332/` (local), the user's 113 s capture
and report ("items work fine"). No crash.

- **proven** (user + log): `items58` works: controller 5's item presses
  reach kart 5's item owner (`items58: player 5 item button down (stick y
  900)` ... `(stick y -973)`) and the items are used. Player 5 now has a
  kart, a character, a view, steering and items.
- **measured** (videos of runs 9 and 11, per-frame change of 3D-only spots):
  with view 4 fixed on its left half (run 9) player 3's view and player 4's
  view change on the **same** frames, every other shown frame. With `alt4`
  (run 11) player 4's right half changes with player 3's view and its left
  half on the frames in between. So the game draws every view on **every**
  shown frame (60/s) while their content changes every other frame (~30/s).
  Alternating a view between two karts every shown frame therefore gives
  both halves ~30 new pictures a second at the 4-player GPU cost: 8 views at
  ~30 fps each, the official 8-player mode's rate, look reachable on Switch 1.

0.6.0 `share4`: player 4's quadrant shows player 4 (left half) and player 5
(right half) by rebinding view 4's camera to kart 5 on right-half frames
(kart 5's camera table entry stands in for kart 4's while `bindViews` runs).
`camprobe` logs the camera manager's per-view camera / projection pointers
and the render engine's camera tables to pin down the plumbing.

## 2026-10-27: run 10 (0.5.4): both halves alive; why items don't work

Evidence: `hardware-runs/20261027-080646/` (log, local) and the user's 126 s
capture. No crash.

- **proven** (log): `human58` built kart 5's unit as a human one; its camera
  came up active without `cam58`; view 4 follows kart 5 as in run 9, and its
  HUD rank now follows kart 5 too ("6th" instead of player 4's "10th").
- **proven** (video, frame by frame): `alt4` works. Player 4's quadrant shows
  kart 5's view in both halves, each half getting a new picture every other
  shown frame. The game shows 60 frames/s (`invokeDrawTV` 60/s, same as the
  race logic) and each view's picture changes every other frame (~30/s): the
  4-way split already redraws views on alternate frames, which is why the
  undrawn parts of the screen keep their pixels.
- **user**: items still don't work. Static RE (all proven from code):
  - the horn is the kart's effect object reacting to the edge of
    `unit+0x1CC` bit 16, which the input step sets from `input+7` (`1300F8`);
  - item use is `ItemOwner::calcInput` (`3FC70`): a CPU kart (`14222C` =
    `unit+0xD2`) reads "button held" / throw direction from `owner+0x38` /
    `owner+0x3C` (written by the CPU driver, `718E0` / `71A2C`); a human kart
    reads its Player's controller (`player+0x200`: `+0x14C` bit 2, `+0x164`)
    and returns when there is none, as for players 5–8;
  - the direction is a stick-Y float (`162F0`: throw back below -0.5, or
    below 0.5 for item kind 2).

0.5.5 `items58`: before `3FC70` for karts 5–8, write the player's item button
and stick Y into `owner+0x38` / `+0x3C` and raise `unit+0xD2` for the call.
A new race now drops the last race's units at kart 0's unit ctor.

## 2026-10-27: run 9 (0.5.3, fixed build): **player 4's screen follows kart 5**

Evidence: `hardware-runs/20261027-075136/` (log, local) and the user's 124 s
capture. No crash.

- **proven** (user + video + log): `cam58` + `view5`: kart 5's camera is built
  active, view 4 is bound to it (`view 3: target kart 4 -> kart 4's A`, active
  1), and the bottom-right view shows Funky Kong (kart 5, player 1's picks)
  from a normal chase camera, driven by controller 5 all race. First time a
  5th player has a screen.
- **user**: items don't work for kart 5. It picks them up (HUD shows Blooper,
  then triple mushrooms circling the kart), the item bit reaches the input
  (`input 200` / `209`), but pressing L only sounds the horn.
- **measured** (video): view 4's HUD shows kart 5's coins and items but its
  rank stays "10th" (probably player 4's own kart, idle at the start).
- **proven** (camprobe): `RenderEngine::draw_` (`3C6A20`) is never called in
  races ("draws 0"), so `alt4` never switched. The shown frame is drawn by
  `SystemTask::invokeDrawTV` (`705B4C`, "Draw(invokeDrawTV)").
- Static RE: the driver unit ctor (`16FA58`) sets `+0xD0` / `+0xD2` / `+0xD3`
  from the racer type; `+0xD2` (CPU) also selects the CPU stat row in the
  stats setup (`170738`), so kart 5 drove with CPU stats, not its parts'.

0.5.4: `human58` builds karts 5–8's units as human ones (racer type shown as
0 during the unit ctor, then restored): human camera, parts stats, and most
likely items; `drive58` accepts those karts. `alt4` counts shown frames in
`invokeDrawTV` and the calc applies the half for that count.

## 2026-10-27: run 9 (0.5.3): abort at boot, out of hook trampolines

Evidence: `hardware-runs/20261027-074222/log.txt` (crashlog caught it).
"The software closed because an error occurred" right at launch, before
the title screen. **proven**: `exl::hook::nx64::Hook` aborted on
`AllocForTrampoline` at `hook_impl.cpp:602` while installing hooks.

exlaunch's trampoline pool is `JitSize / 200 B` = 20 slots (0x1000), shared
by trampoline and inline hooks. The run 9 config installs 23 (20 trampoline +
3 inline). Its bound check was also off by one (`i > HookMax`), so 0.5.2 (21
hooks) used a slot past the end of the pool and only worked because a
trampoline uses the first few words of its slot. Fix (0.5.3 rebuilt):
`JitSize = 0x2000` (40 slots) and `i >= HookMax`. Same features, same config.

## 2026-10-27: run 8 (0.5.2): kart 5 gets player 1's picks; why kart 5's camera is dead

Evidence: `hardware-runs/20261027-072906/` (log, local) and the user's 99 s
capture (menus + race). No crash. User drove player 3 and controller 5.

- **proven** (log + video): `copypicks` works. The setters `setBuffered` and
  `setAndLoad` (model loading) got player 1's picks for racer 4, and the video
  shows kart 5 as Funky Kong in player 1's pink kart driving past player 2.
  Added to `configs/play.txt`.
- **proven** (camprobe): every kart has a registered kart camera in the race,
  but karts 5–8's cameras never move: their position stays (0,0,0) all race
  while kart 5 drives, whereas players 1–4's track their karts (~11 units
  above). Static RE: the kart camera ctor (`117DE8`) makes the camera inactive
  (`+0xC8 = 0`) when the unit's CPU flag `+0xD2` is set (`16FB20`: from the
  racer config type); inactive cameras are never placed (`11864C` checks it)
  nor updated. `drive58` only clears `+0xD3`. Fix in 0.5.3 (`cam58`): lower
  `+0xD2` while kart 5's camera is constructed, then restore it.
- **measured** (camprobe): `syncCameras` runs once per race logic frame (60/s,
  same count as KartCalcAI), so `alt4` still switched halves at 60/s and the
  ~30 fps screen kept showing the same half (video: right half frozen again).
  0.5.3 switches in `RenderEngine::draw_` (`3C6A20`, which copies the layer
  rects into the layer contexts) with measured pacing: every second draw if
  `draw_` also runs 60/s.
- The binding log ran out in the menus again; 0.5.3 logs it only after a 5–8
  player pick.

## 2026-10-27: run 7 (0.5.1): narrow columns work, pixels persist; cameras and picks need more

Evidence: `hardware-runs/20261027-065939/` (log, local) and the user's 60 s
capture (Switch Frame Tap, 1280×720, analysed frame by frame; not stored here).
No crash. 5 players, VS race, user drove player 2 and controller 5.

- **proven** (video): `halfviews` works. All 4 views draw their 3D scene and
  their HUD into the left half of their quadrant (the 8P column shape).
- **proven** (video): undrawn pixels persist. The right halves are never
  cleared: they still show the menu background from before the race. In
  player 4's quadrant both halves showed the game, so a picture drawn into a
  half stays there until something draws over it (option A is viable).
- **measured** (video): `alt4` did not alternate. Player 4's right half changed
  in 21 of 3404 captured frames. It was toggled from the race logic hook, and
  the 4-way split runs the race logic about twice per drawn frame (player 2's
  view changed in ~44 % of 57 fps capture frames, i.e. ~25–30 fps drawn), so
  every drawn frame saw the same half. Fix in 0.5.2: toggle per drawn frame.
- **proven** (log + video): `view5` retargeted view 4 to kart 5, but view 4
  showed a still, high camera over the start straight with no kart in it.
  Static RE afterwards: views take the camera of their target kart from the
  camera manager's 12-entry table (`C89CC`), and every kart registers a kart
  camera there (`1184E4` → `C8F24`). So kart 5's camera exists but did not
  follow kart 5: either it never got bound to view 4 or nothing updates it.
  0.5.2's `camprobe` logs the binding and the camera/kart positions.
- **proven** (log): `copypicks` did not change racer 5 (still char 45). The
  disassembly of the build is correct and the branch conditions held (view5
  ran 9 ms earlier on the same player count), so the table entry was most
  likely rewritten during the ~60 ms of probe logging (the CPU picks appear in
  the table at exactly this load phase). Fix in 0.5.2: substitute in the
  three racer info setters (`892080`, `8920EC`, `892338`), which the load step
  calls with a pointer into the config table; that's where the models load.
- `viewprobe` used up its 8 log entries in the menus; 0.5.2 logs changes only.
- Racer configs in the race: player 1 Funky Kong (char 49, body 8, tire 2,
  glider 10), players 2–4 char 0 (Mario) with default parts; CPUs 45, 35, 16,
  17, 26, 34, 46, 40.

## 2026-10-27 (overnight): Ghidra, 8-view design, 0.5.1 ready for run 7 (not on the card)

Tooling: Ghidra 12.1.4 + Temurin JDK 21.0.12 on the Crucial drive (both
checksum-verified), `tools/nso2elf.py` (NSO → ELF at base 0x7100000000 with
SDK names and our labels), headless analysis in 196 s, decompile scripts
(single functions, address ranges).

Research: official 8P layout from public footage (TARGET-LAYOUT.md: 4×2 grid,
each view = half a 4P quadrant, 4P HUD per view, shared character/kart screens).

RE (all **proven** from decompiled code; see RE-NOTES "Views", "Racers"):
- Views: view config `sys+0x7F8` → render engine's 4 screen slots → gsys
  layers; rect table of 13 rects; per-frame camera sync; 14 fixed layer slots.
  Design and options in DESIGN-8VIEWS.md.
- Racers: 12 racer configs at `sys+0x808 + 0x4D1C` applied (with model
  loading) in the racer manager's load phases; overriding configs 4–7 before
  those phases sets players 5–8's character and kart parts.

0.5.1 (built and verified on the PC, **not deployed: the card wasn't mounted**):
- `view5`: after the race view fill, view 4 follows kart 5.
- `halfviews`: the 4 quadrant rects become their left halves (8P column shape).
- `alt4`: every frame, view 4 alternates between the two halves of its
  quadrant: tests whether undrawn pixels persist (needed for option A).
- `viewprobe`, `racerprobe`: log view config, screen slots, rects, racer configs.
- `copypicks`: players 5–8 get the character and kart parts of players 1–4
  (Mii-like special characters 0x1D/0x34 skipped).
- configs: `configs/run7.txt` (all), `run7-views-only.txt`, `run7-racers-only.txt`,
  `play.txt` (everyday 4+N without experiments).

## 2026-10-26: run 6 (0.4.0): **controller 5 drives a kart**: milestone 3 done

Evidence: `hardware-runs/20261026-232710/` (local). No crash.
- **proven** (user + log): `drive58: player 5 drives kart[4] with controller No5`.
  The user saw a CPU kart obey controller 5 for the whole race.
- **proven** (log): input sent from controller 5 (full controller, style 1):
  A → `0x1`, B → `0x2`, ZR → `0x18` then `0x8`, ZL (+ZR) → `0x200`/`0x218`,
  stick → steering −1.0..+1.0.
- **measured**: during the countdown every kart's input reads `0x2`, and the
  two single-Joy-Con players read `0x1` right after the start with no button
  held (auto-accelerate assist); consistent with `0x1` = accelerate.
- Players 1–4's full-controller button check (step 5) wasn't done; the table
  for full controllers stays **inferred** but matched the user's experience.
- Only 4 screens, as expected: kart 5 has no view yet (milestone 5).

## 2026-10-26: 0.4.0 deployed for run 6 (first driving test)

- `drive58`: at race start, karts 4..3+extra (CPUs) get their CPU flag cleared
  (only if their human source exists). The human fill (`179940`) is hooked:
  for those karts the mod writes the input struct from controllers No5–No8
  (bits + steering); every other kart uses the game's fill. Per-style button
  tables: single Joy-Con R measured in run 5; full controller / Joy-Con pair
  and single Joy-Con L derived from the same button positions (**inferred**).
- `inputtrace` now covers players 1–4 (No1–No4 → karts 0–3) with both sticks
  and the steering floats, to confirm the inferred tables.
- The controller-screen check logs only changes (run 5 logged it every frame).
- The fake-controller draft is gone: the controller object's `+0x114` flags
  read 0 at the probe point, so writing the input struct is simpler and safer.

## 2026-10-26: run 5 (0.3.1): controller 5 works in a race; input mapping measured

Evidence: `hardware-runs/20261026-231610/` (local). No crash.
- **proven**: the controller screen opened because at the decision no
  controller was on No1–No4 (menus were driven in handheld mode, id `0x20`).
  After connecting 4 there, all 4 passed the check.
- **proven**: 12-kart race; No1 Joy-Con R (style `0x10`), No2 full, No3 Joy-Con L
  (`0x8`), No4 full, **No5 full controller connected**, and its presses were
  read (`No5: buttons=2/8/a...`). Milestone 2 done.
- **proven** (single Joy-Con R sideways → kart 0 input bits): X or B → `0x1`
  (accelerate); A → `0x2` (brake); SR → `0x18` first frame then `0x8`
  (hop, drift); SL → `0x200` + `in[7]=1` (item); Y → `0x400` (look back);
  stick → steering floats only (not logged in 0.3.1). Pause (+) changes nothing.
- **measured**: controller object 0's `+0x114`/`+0x8` read 0 at the probe point
  even while kart 0's input changed, so they're not usable as a source there.

## 2026-10-26: 0.3.1 deployed for run 5

- `skipapplet` removed from the card's config (it froze run 4).
- New log line per local player at the controller-screen decision (`8BE248`
  called from `4BAA00`): usable or not, and that controller's connection/style.
- `inputtrace` now only runs after a menu choice (the title demo race has no
  human input, which made run 4's trace all zeros).
- The game's own rule (see RE-NOTES): the controller screen opens only if one
  of the 4 players lacks a usable controller. With 4 usable controllers on
  No1–No4 it goes straight to character select and controllers 5–8 stay.

## 2026-10-26: run 4 (0.3.0): menu froze after picking 5

Evidence: `hardware-runs/20261026-230118/` (local). Two launches, identical, no crash.
- **proven**: the game called `ShowControllerSupport(min=4 max=4)`; `skipapplet`
  returned "4 players" without showing it; nothing was logged after that, and
  the user saw a frozen picture with music still playing. Probably the menu
  waits for the focus-lost / focus-regained messages a real applet produces
  (**inferred**). `skipapplet` is now off.
- **proven**: only 3 controllers were connected (No1 a Joy-Con pair as one
  dual controller, No2/No3 full controllers), so with 4 local players the game
  had to ask for a 4th.
- **proven**: controller 1 raw buttons read fine (A `0x1`, ZR `0x200`, ZL
  `0x100`, d-pad `0x2000/0x4000/0x8000`, stick). The traced action flags and
  kart 0 input stayed 0 because those frames were the title demo race.


## 2026-10-26: 0.3.0 deployed for run 4

- `skipapplet`: with more than 4 picked, `ShowControllerSupport` isn't shown;
  the mod reports 4 players and controllers stay as paired in HOME.
- `keep58`: with more than 4 picked, `nn::hid::DisconnectNpad(No5..No8)` is ignored.
- `inputtrace`: in races, log on every change: controller 1 raw buttons and
  stick, controller object 0 action flags (`+0x114`, `+0x8`), kart 0 input
  struct (`unit+0x170`: bits, bytes 4..8, floats `+0x1C`, `+0x20`). Run 4
  gives the button -> action -> input mapping needed to drive karts 4..7.

## 2026-10-26: run 3 (0.2.0): stable 4+8 race, controller 5 dropped

Evidence: `hardware-runs/20261026-224738/` (local). No crash.
- **proven**: picking 5 or 6 → `cap4` → menus and race as 4 players.
- **proven**: race has 12 karts; `kart[0..3]` humans (`isCpu=0`),
  `kart[4..11]` CPUs. All share vtable `main+11BAC70`. (The 4-kart race at boot
  is the title-screen demo.)
- **proven**: `npad8` forced the narrowing call (`7C54B0`) to 9 ids.
- **proven**: at race time only No1–No4 were connected (two sideways Joy-Cons,
  two full controllers). The game showed `ShowControllerSupport(min=4 max=4)`
  before character select; the applet keeps 4 controllers and drops the rest.
- No button changes on No5–No8 (nothing connected there).

Static work since (see RE-NOTES "Kart input"): the driver unit's input struct
(`+0x170`) is filled each frame by one of three sources; the human fill reads a
controller object through two lookups that can be redirected per kart.

## 2026-10-26: 0.2.0 deployed for run 3 (route change)

Run 2 showed the 4-local-player assumption is spread through the game (see
below), so the approach changed. **8 players = the game's 4 local players +
4 CPU karts driven by controllers No5–No8.** A VS race already has 12 karts,
and CPUs skip every menu/settings/controller limit. See ROADMAP.md.

0.2.0 is a data-gathering build that should not crash:
- `cap4`: picking 5–8 keeps the menu choice but runs the game as 4 local
  players; the requested count is remembered for later.
- `npad8`: `SetSupportedNpadIdType` is forced to No1–No8 + handheld. The game
  narrows it to No1–No4 + handheld in some mode (`7C54AC`), which would drop
  controllers 5–8.
- `probe`: in races, hook `KartDirector::CalcAI` (`13FA00`) and log the kart
  table once (pointer, vtable, `info+0xD3` CPU flag, `isHumanOrRemote`), the
  connection state of No1–No8, then every button change on No5–No8.
- `crashlog` reworked: inline hooks on both `nn::diag::detail::AbortImpl`
  variants (cond/func/file/line/result, caller, raw UserExceptionInfo words).

Questions for run 3: does the race start? Which kart indexes are the 4 humans
and which are CPUs? Do presses on controllers 5–8 show up during the race?

## 2026-10-26: run 2 (0.1.1): past the menu, crash on choosing VS Race

Evidence: `hardware-runs/20261026-223254/` (local). Three launches, identical.

- **proven** (log): the controller manager holds exactly **4** controller objects
  (`capacity 4`, ids 0–3, one class, vtable `main+11B8C50`). Player 5 shared
  ctrl[0] (`share`). Menus continued: page transitions from `4DA640`, then
  two from `435C24`.
- **proven** (crash reports): choosing VS Race crashed. My `crashlog` hook on
  `nn::os::detail::UserExceptionHandler` faulted on its first instruction
  (`PC = src+0x1000`, `LR = rtld+0xB4`). The SDK enters that handler before
  setting up a stack, so the report shows my fault, not the game's. **Bug of
  the hook; replaced in 0.2.0.**
- **proven** (frame chain + disassembly): the game's fault was in `3FDD70`
  (called from `4B72DC` with `&settings[0x1FA4]`). For each local player i it
  fetches `8BF158(i)` → `8BE068`, which returns NULL for slot index > 3, then
  reads `player+0x29C`. It also indexes three 4-entry arrays in the race
  settings (`+0x36C/+0x37C/+0x38C`).

Conclusion: at least three independent 4-player limits (controller pool, slot
accessor, fixed-size arrays inside race settings) before the race even starts.

## 2026-10-26: 0.1.1 deployed for run 2

Changes, each behind a flag (all on in the card's `config.txt`):
- `ctrlfix`: `GetFreeController` (`86A594`) replaced by the same logic over
  *every* controller object the manager holds, not just ids 0–3. Logs the
  manager's size, each controller's id and vtable, and every assignment.
- `share`: if no controller is free, share one (`player % n`) instead of
  returning NULL, so the run can show the next blocker.
- `crashlog`: hook `nn::os::detail::UserExceptionHandler`. On a crash, dump the
  kernel exception context (x0–x8, lr, sp, pc, esr, far) to `log.txt`, with
  `main+` offsets.

Questions for run 2: how many controller objects does the manager hold (4 or
more)? With player 5 placed, what's the next screen, and where does it fail?

## 2026-10-26: run 1 (0.1.0-m1): crash after picking 5 players

Setup: v23, emuMMC, flags `unlock split4 trace`. The game was launched twice;
both runs are identical. Evidence in `hardware-runs/20261026-221958/` (local).

What worked (**proven**, log):
- The module loads on this SDK 4.4.0 game, the SD log opens, all 9 sites match,
  and both patches apply ~37 s after boot (`MountRom("content")`).
- `title-select: decide button 0x17 (5 players)`. The Switch 2 dialog is gone.
- `race settings ...: local players = 5, split mode = 3`, then
  `PlayerMgr::setup(count=5, 1, 0)`, then nothing more.

The crash (**proven**, crash report + disassembly): `2168-0006`, user break
from the game's exception handler. Last game frame: return address
`main+869290`, in `PlayerMgr::setup`'s loop that activates slots 4..count-1.
- `Player::reset` (`8650E4`) tail-calls `Player::setState` (`864FCC`).
- For a player without a controller, that calls `GetFreeController(owner, 4)` (`86A594`).
- `GetFreeController` checks only controller ids 0–3. All four belong to
  players 0–3, so it returns NULL.
- `setState` passes NULL to the leaf `7CE99C`: `strb w8, [x0, #0x394]`, a fault.

The crash report alone doesn't name the faulting instruction (user break, not
data abort). The leaf-plus-tail-call chain explains the trace exactly
(**inferred**, high confidence). Run 2's crash logger will confirm.

## 2026-10-26: M1 built (0.1.0-m1), not yet run on hardware

Built: `subsdk9` + `main.npdm` (exlaunch, devkitPro Docker).

PC-side checks:
- All 9 code sites match v23; all 9 differ on v21, so the mod stays inert there
  (`tools/check_sites.py`). **proven**
- Every symbol the module imports is exported by the game's `sdk`/`rtld`.
  exlaunch's optional `g_LookupGlobalManualFunctionPointer` (not in SDK 4.4.0)
  was made weak. **proven**
- Generated `main.npdm` equals the game's (program id, services, thread info,
  kernel version, handle table, debug flags) apart from: all SVCs 0x00–0x7F,
  fs permissions all bits. **proven** (`tools/make_npdm.py --dump`)

Open questions for run 1:
- Does the module load and the SD log open on this SDK 4.4.0 game?
- With 5 players chosen: what does `ShowControllerSupport` get as min/max, and
  what comes after it? Where does the first failure happen?

Deployed to the test card 2026-10-26: `atmosphere/contents/0100152000022000/exefs/`
`{subsdk9 (66777 B), main.npdm (1484 B)}`, byte-identical to the build. Next: run 1
per [TESTING.md](TESTING.md).
