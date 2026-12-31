# mk8dx-8p in detail

The short version is the [README](../README.md). Where things stand: [PROTOTYPE.md](PROTOTYPE.md); the full log: [STATUS.md](STATUS.md).

## Why this isn't a one-byte unlock

The official free update gives 8-player split screen only to Switch 2. The
Switch 1 build of that update (v23) has the 5–8 player buttons in its menu but
refuses them with a "Switch 2 only" dialog. It contains no 8-view rendering at
all: only 4 race-view slots and 1P/2P/4P HUD layouts (see
[docs/FINDINGS.md](FINDINGS.md)). The
mod has to build the missing pieces into the game, one milestone at a time.

## Status

**Status (0.12.1): complete in the Eden emulator; 0.12.0's automatic test passed on a real Switch, 8 of 8.** With `configs/play-dual8.txt`, 5–8 players pick
character and kart on one screen, race with eight real views and a HUD each in the Switch 2 layout, use items, pause and finish.
On the console (docked) 5 and 6 players run at 60 pictures/s, 7 at 59, 8 at 57-60 (once 46 for a moment), and races keep their full speed
(`realspeed`, `spread58`; up to 0.11.4 it was about 50 with 7 and 8, and the game slowed down with it). Nobody has played it with eight real controllers yet.

The mod targets the v23 update (`v1507328`, `main` build id `158C0C7399AABD7BF83795C2EF3484C7`). On any other version it checks its
code sites, finds a mismatch, logs it and does nothing. Unpacking a release zip replaces an existing `mk8dx-8p/config.txt`.

Known limits: the controller screen is the Switch 1 system's own, with a slot per player, and doesn't look like Switch 2's. Players
5-8's Mii is the console user's; there is no Mii list to choose from.

## Building from source

```bash
scripts/build.sh                      # devkitPro in Docker -> mod/deploy/
scripts/build-app.sh                  # the on/off app -> app/mk8dx-8p.nro
scripts/pack-release.sh               # both and the config as a release zip
scripts/deploy-sd.sh --config configs/play.txt "/media/$USER/SWITCH SD"
```

`configs/` holds ready-made flag sets: `play.txt` for normal 4+N play,
`play-dual8.txt` for 5-8 players picking on one screen with eight real views and 3D podiums for players 5-8 (`play-dual8-wide.txt` is
the same), `play-dual8-shared.txt` for time-shared views (two players per view; wrong pictures in the Eden emulator, console experiments only), `run<N>*.txt` for the hardware tests.

This writes `atmosphere/contents/0100152000022000/exefs/{subsdk9,main.npdm}`.
Remove that folder (`scripts/deploy-sd.sh --uninstall`) to get the stock game
back.

## The on/off app

`app/` is a homebrew app (`switch/mk8dx-8p.nro`). It renames `subsdk9` and `main.npdm` in the game's `exefs` folder to `subsdk9.off` and
`main.npdm.off` and back; Atmosphère loads only the exact names, so with the mod off nothing of it runs. It recognises the mod by the version
text inside `subsdk9` and never touches another mod's files. The picture is drawn by the processor (`draw.c`, `ui.c`), without game assets.
**Updates** (X in the app; nothing goes online before that). `update.c` reads GitHub's list of this project's releases and takes the newest one above the installed version; betas are offered only to who has a beta.
`net.c` fetches the zip over HTTPS (libcurl with the console's own TLS). It must have the size and SHA-256 that GitHub lists and hold a mod of that version; a zip with a file the app doesn't know is refused.
All files are first laid out in `mk8dx-8p/update` and read back, then renamed into place, so an update cut off by a power loss is finished when the app starts again. A mod that is off stays off.
The settings: `config.txt` stays the player's own. `config.default.txt` holds the release's settings as they came; words that are new in a release are added, words it dropped go, and whatever the player changed stays.
`tests/run_update_test.sh <release.zip>` checks all that on the PC, with the power cut at every step; `NET=<version>` before it also asks GitHub and downloads.

`tests/run_app_test.sh` checks the renaming on the PC (also interrupted and failing switches); `tests/run_app_test.sh shots <dir>` draws every screen.

## Settings

On first launch the mod creates `sd:/mk8dx-8p/config.txt` (feature flags) and
writes `sd:/mk8dx-8p/log.txt` (previous run kept as `log.prev.txt`).

| flag | effect |
|---|---|
| `unlock` | 5–8 players skip the "Switch 2 only" dialog in the title menu |
| `split4` | 5–8 players get the split-screen setup the game uses for 3–4 |
| `trace`  | log menu decisions, page transitions, controller-applet calls |
| `ctrlfix` | controller assignment searches every controller object, not just ids 0–3 |
| `share` | if no controller is free, share one instead of crashing (debug aid) |
| `crashlog` | on an abort/crash, write the reason and registers to `log.txt` |
| `cap4` | picking 5–8 runs the game as 4 local players (rest become CPU-kart drivers) |
| `npad8` | keep controller slots No1–No8 alive (the game narrows to No1–No4) |
| `probe` | in races, log the kart table and button presses on controllers 5–8 |
| `keep58` | with more than 4 picked, ignore disconnects of controllers 5–8 |
| `inputtrace` | in races, log controllers 1–4 and their karts' input |
| `drive58` | players 5–8 drive CPU karts 5–8 with controllers 5–8 |
| `copypicks` | players 5–8 get players 1–4's character and kart parts |
| `view5`, `halfviews` | screen experiments (DESIGN-8VIEWS.md) |
| `viewprobe`, `racerprobe` | log the view setup / racer configs |
| `camprobe` | log which camera each view gets, and camera/kart positions in races |
| `cam58` | karts 5–8 get an active kart camera like players 1–4 (needed for their views) |
| `human58` | karts 5–8 are built as human karts: player camera, kart-parts stats |
| `items58` | players 5–8 use items (item button and stick feed their karts' item owners) |
| `views58` | quarter i shows player i (left half) and player i+4 (right half), for every player 5–8 present |
| `bind58`, `flip58` | `views58` by per-frame rebinding (fallback) / with the halves swapped |
| `slow58`, `phase58` | switch the halves every two frames (needed: the game takes its drawing state every other frame) / pairs on odd frames; Minus/Plus on controller 5-8 shifts the pairs live |
| `ahead58`, `target58` | the shared views' camera one frame early / the view's target kart following the half |
| `noclip58` | shared quarters ignore course clip areas (no track pieces hidden for players 5-8) |
| `hudalt` | `target58` + a shared quarter's HUD alternates between its two players' halves |
| `blank58` | `views58 slow58`: shared views drawn only on the second frame of each pair, so the pairing can't come out a frame off (Minus on controller 5 switches it; Plus shifts the pairs) |
| `grid58` | the Switch 2 layouts: two rows of equal cells, 3 columns for 5–6 players and 4 for 7–8, players left to right, top row first (instead of split quarters); HUD sides as on Switch 2 (3 columns: item box and coins / lap left, place right; 4 columns: all of them on the screen's outer side) |
| `spare58` | with wide mode (`layers58`), 5 / 7 players: the bottom row starts at the left and the spare bottom-right cell shows a chase camera on the leader, as on Switch 2 (otherwise the bottom row is centred with black sides) |
| `vpad58` | players 5–8 without a controller are driven by a virtual autopilot pad (accelerates, weaves, pulses the item button): test 5–8 players with the controllers at hand |
| `vmirror58` | ... or by a copy of player 1's pad |
| `hwtest` | the automatic test for a console without 8 controllers: eight virtual controllers and a script play through menus, races, pauses and quits with 2-8 players and write `hwtest-report.txt` (docs/TESTING.md "Automatic test"); `configs/hwtest.txt`, + and - for 2 s stop it |
| `randpicks58` | players 5–8 get random characters (distinct, no Mii) and kart parts every race; `p5=`..`p8=` fields win |
| `hud58` | `views58`: players 5-8 get a race HUD in their half (an extra RaceView page per shared quarter) |
| `sel8` | the select screens in the Switch 2 arrangement: four rows of half-size player panels per side around the character grid |
| `dual8` | with `sel8`: players 5-8 pick on the same screens at the same time as players 1-4 (a second instance of the select pages, pads 5-8, Switch 2 colours red / blue / purple / orange); `configs/play-dual8.txt` |
| `layers58`, `wide58` | eight real 3D views instead of time sharing (every cell drawn every frame), with particle effects, ink and Lakitu in all eight; emulator-proven through a whole 8-player Grand Prix, VS races and Balloon Battle, console memory untested; `configs/play-dual8.txt` |
| `widebattle58` | with `layers58 wide58` and the time-shared views58: battles drawn with eight real views, races time-shared |
| `podium8` | with `layers58 wide58`: players 5-8's 3D podiums on the character screen |
| `podium58`, `podium8chars` | an 8-kart podium director on the character screen whose karts 5-8 show the characters players 5-8 pick (emulator: dozens of changes, light to heavy characters, no crash) and speak when picked; in `configs/play-dual8.txt` |
| `hudcol58` | with `hud58`: players 5-8's item box, place number and minimap ring in red / blue / purple / orange, as on Switch 2 |
| `pause58` | players 5-8 pause with Plus / Minus and run the pause menu with their controller; while paused, all players have their assist panel in their own column in their own colour, players 1-4 at the top and 5-8 at the bottom (as on Switch 2), and L / Y / R (SL / d-pad / SR on a sideways Joy-Con) switch their own smart steering / motion control / auto-accelerate. |
| `lan4` | wireless and LAN play with 3 or 4 players on this console, too: 1p to 4p on the main menu's wireless row (two emulators; [notes](LAN-NOTES.md)) |
| `realspeed` | full game speed below 60 pictures a second: a race runs the missing steps of its logic without drawing them, down to 20 pictures/s (`pace.cpp`); real races only, from the countdown on; proven on a console |
| `redraw60` | off by default, not tested on a console: with 3 and more players every view is drawn anew in every frame. The game draws players 1-4's views only every other frame there (about 30 new pictures a second each) and shows a copy in between. More work for the graphics chip: with 8 players everything may get slower. The place in the code was found by [Palawizard](https://github.com/Palawizard/mk8dx-60fps-splitscreen) (MIT) |
| `full58` | off by default: without `redraw60`, players 5-8's views are drawn in turns like players 1-4's, about 30 new pictures a second each (less work, steadier). With this word they are drawn in every frame, as up to 0.13.0-beta.12 |
| `spread58` | players 5-8's views are recorded by all three cores at once like players 1-4's (their draw commands get their place in the picture by sort key); console: 8 players 46-56 -> 57-60 pictures/s, 7 players 50 -> 59 |
| `sound58` | players 5-8 hear their own kart (engine, drift, sparks, boost, gliding ...) like players 1-4, wherever it is (needs `layers58`) |
| `wind58` | several players in a slipstream at once: their wind noise together is as loud as that of one (5-8 players only) |
| `turbo` | testing: the race runs several times faster than normal, to reach the results quickly (with `autodrive58`) |
| `nobgm` | testing: no music and no course sounds |
| `sndsolo=N` | testing: of the karts' sounds only those of kart N (0-9) start |
| `fpscap=NN` | testing: at most NN pictures a second in races (10-99), to try `realspeed` |
| `calcprof` | testing: logs at the end of a race what a logic step and its picture spend their time on |
| `windtest` | testing, with `wind58`: every kart keeps a slipstream's wind going, `wind58` off and on every 2.5 s |
| `sndlog`, `sndprobe` | testing: logs each sound effect by name as it starts; the race's kart sounds every 4 s |
| `p1wild`, `nosndsteps` | testing: player 1 drives straight into the wall; catch-up steps without the sound jobs |
| `autodrive58` | testing: 25 s into a race every player's kart is driven by the CPU, so races finish without input (`configs/emu-autodrive.txt`) |
| `frametrace` | probe: per-frame order of the game's calc / camera / draw steps in short windows, written to the log during pauses |
| `sel58` | players 5-8 pick in a second round of the select screens (the older alternative to `dual8`) |
| `applet8` | the controller screen is opened for up to 8 players, so controllers 5-8 stay connected |
| `steady58` | time-shared views: three frames per half, so no pairing can freeze a view |
| `wait58` | the race waits for players 5-8 to finish too |
| `rumble58` | controllers 5-8 rumble like players 1-4's: the game's own patterns, at the same moments, and only with its rumble setting on |
| `padcpu58` | the CPU drives a player 5-8 whose controller is gone for 3 s, until it is back |
| `assist58` | testing: players 5-8 start with auto-accelerate on (smart steering is on from the start for everyone, as in the game) |
| `autodrive14` | testing: `autodrive58` for players 1-4 only |
| `verbose` | also write the periodic and per-button log lines (each one is an SD card write on a game thread) |

Probes and dead ends, not for playing: `selprobe`, `stateprobe`, `rateprobe`, `padstack`, `hudtest`, `iconstress`, `showb`, `drivemanual`,
`camhalf1`, `occl58`, `cap58`, `xhide58`, `skipapplet` (freezes the menu). Each is described in `mod/source/program/config.hpp`. A word the
mod doesn't know is reported in the log (`config: unknown words`).

## Picks for players 5-8

With `dual8` players 5-8 pick on the select screens. Without it they either
copy players 1-4 (`copypicks`) or take what the config file says, one token per
player (it wins over `copypicks`; left-out parts keep the other value):

```
p5=yoshi
p6=funkykong/prancer/roller/mktvparafoil
p7=shyguy@3/7/0/1
p8=/teddybuggy//paraglider
```

`character/kart/tires/glider`, by name (lower case, no spaces) or the game's
number; `@N` picks a colour variant (only for characters that have colours,
e.g. Yoshi, Shy Guy, Birdo, Inklings; an unknown variant is untested). `mii` is
the console user's own Mii.

- Characters (0-52): mario luigi peach daisy yoshi toad toadette koopatroopa
  bowser donkeykong wario waluigi rosalina metalmario pinkgoldpeach lakitu
  shyguy babymario babyluigi babypeach babydaisy babyrosalina larry lemmy
  wendy ludwig iggy roy morton (mii) tanookimario link villagerboy isabelle
  catpeach drybowser villagergirl goldmario drybones bowserjr kingboo
  inklinggirl inklingboy linkbotw birdo kamek peteypiranha wiggler diddykong
  funkykong peachette pauline (mii). Short forms: koopa dk villager inkling
  championlink petey diddy funky.
- Karts (0-40): standardkart pipeframe mach8 steeldriver catcruiser
  circuitspecial trispeeder badwagon prancer biddybuggy landship sneeker
  sportscoupe goldstandard standardbike comet sportbike theduke flamerider
  varmint mrscooty jetbike yoshibike standardatv wildwiggler teddybuggy gla
  w25silverarrow 300slroadster bluefalcon tanookikart bdasher mastercycle
  streetle pwing citytripper bonerattler koopaclown splatbuggy inkstriker
  mastercyclezero.
- Tires (0-21): standard monster roller slim slick metal button offroad sponge
  wood cushion bluestandard hotmonster azureroller crimsonslim cyberslick
  retrooffroad goldtires glatires triforcetires leaftires ancienttires.
- Gliders (0-14): superglider cloudglider wariowing waddlewing peachparasol
  parachute parafoil flowerglider bowserkite planeglider mktvparafoil
  goldglider hyliankite paperglider paraglider.

The order is the game's own (its name tables at `main+412B5C` and
`main+40C5F4`); names for the newer parts are inferred from their internal
names and the usual list order, so a few may be off by one in that group.

## How it works

[exlaunch](https://github.com/shadowninja108/exlaunch) (GPL-2.0) builds a
`subsdk9` module that the game's loader runs before the game starts. It hooks
`nn::fs::MountRom` to know when the filesystem is up, opens the SD log, checks
every code site against the expected v23 instruction, then applies patches and
hooks. `main.npdm` is generated from `mod/config.json`. It mirrors the game's
own npdm (same program id, services, thread and memory settings) and adds the
memory-mapping SVCs exlaunch needs plus SD-card access.

## Testing 5-8 players with the controllers at hand

Players 1–4 are normal local players and need real controllers (the game's own rule). Players 5–8 only
need one if you want to drive them:

- `vpad58`: a player 5–8 without a controller is driven by a virtual autopilot pad (accelerates, weaves,
  pulses the item button every ~6 s), so each shared view, HUD and item box has something to show.
- `vmirror58`: the same, but the virtual pad copies player 1's pad (karts drive like player 1).
- `randpicks58`: every race players 5–8 get other characters and karts without editing the config.
- `configs/test8.txt` is these plus the Switch 2 grid, ready to deploy.

The same setups run in the Eden emulator on the PC without any console or controller: `emu/eden.sh start`, `emu/eden.sh race 5`
(see `emu/README.md`).

Connect a real controller No5.. and that player is driven by it again (Plus on it shifts the frame pairs,
Minus switches blank58). A hang while a 5–8 player race loads is handled by the load guard: the race is tried once more, and
after two in a row the next start switches the newest suspect off (stage 1 the eight real views and the
podiums made for them, 2 hud58, 3 grid58 / steady58 / blank58, 4 every shared view) and says so in
`sd:/mk8dx-8p/log.txt` (`loadguard: ...`). A race that loads takes it one stage back for the next start, so
nothing has to be deleted from the card.
With `podium58`, closing from HOME in the first 600 menu frames (about 10 seconds) can leave `bootguard.txt`
behind just like a crash. The next start retries once. Two consecutive interruptions disable the 3D podiums
for players 5–8 on the following start (`bootoff.txt`). The same rule applies to interrupted kart reloads
on the character screen (`podiumguard.txt` and `podiumoff.txt`). A completed reload resets its own counter.
After 600 menu frames in fallback mode, the mod clears both off files, including those from older versions.
The next start uses the configured podium settings again.

A PC-side alternative exists as separate homebrew: [sys-hidplus](https://github.com/PaskaPinishkes/sys-hidplus)
(a sysmodule that takes gamepads over the network; documented limit 3 controllers) and the
[sys-hidplus-client-rs](https://github.com/kenesu-h/sys-hidplus-client-rs) client (up to 8, experimental).
Not installed or tested here: it needs a download, runs beside this mod, and the virtual pads above need none of it.


## Repo layout

| path | what |
|---|---|
| `mod/` | the exlaunch-based mod (`source/program/` is ours, the rest is exlaunch) |
| `mod/source/program/game.hpp` | every game offset, with the instruction expected there |
| `tools/` | PC tools: decrypt/extract exefs from your NSP/NSZ, RE helpers, site checker |
| `docs/` | findings, RE notes, roadmap, test procedure, hardware-run log |
| `scripts/` | build (Docker), deploy to SD, collect logs after a run |

## PC tools

```bash
# decrypt the update's exefs with your own keys (needs: cryptography, zstandard)
python3 tools/nxextract.py ~/prod.keys "MK8DX [v1507328].nsz" work/v23
# check every offset in game.hpp against it
python3 tools/check_sites.py mod/source/program/game.hpp work/v23/main.bin
```

## Ghidra

```bash
# ELF at base 0x7100000000 (address = 0x7100000000 + main offset), with SDK import names,
# game.hpp sites and tools/labels_v23.txt as symbols
python3 tools/nso2elf.py work/v23/main.bin work/v23/main main_v23.elf mod/source/program/game.hpp tools/labels_v23.txt
# headless import + analysis (JDK 21; stops itself if the machine runs low on memory)
tools/ghidra/analyze.sh <ghidra dir> <jdk dir> <project dir> mk8dx_v23 main_v23.elf
# decompile functions by main offset
tools/ghidra/decompile.sh <ghidra dir> <jdk dir> <project dir> mk8dx_v23 out.c 179940 3FDD70
```
