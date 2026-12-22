# Testing the mod in the Eden emulator (working since 2026-10-27)

Goal: catch crashes, hangs and logic mistakes (race load, HUD pages, menus, layouts, virtual pads) without the console.
**Not** a substitute for the console where it matters most: the GPU timing behind the freeze / flicker of shared views is the
real hardware's.

## Setting it up from scratch (2026-10-28: rebuilt after the work drive lost its `dev` folder in ~8 minutes)

```bash
emu/setup.sh          # Eden AppImage (hash-checked), keys + firmware copies, nsz, NSZ -> NSP conversion (about 3 minutes)
emu/eden.sh setup     # first launch, pads 1-4 mirrored, update v23 installed into the virtual NAND (about 2 minutes)
```

Only the user's own dump, keys and firmware are needed (paths at the top of `emu/setup.sh`; override with `MK8P_DUMP`, `MK8P_KEYS`,
`MK8P_FW`, `MK8P_EMU`). The converted NSPs hash to the same values every time (base 398420a7...1a33, update b73b2af8...6437).

## Quick start

```bash
emu/eden.sh start configs/run22.txt   # installs the mod + config, starts Eden with the game (about 50 s to the title demo)
emu/eden.sh race 5                    # title -> multiplayer 5p -> Grand Prix -> race (about 80 s, keys go to the Eden window only)
emu/eden.sh shot /tmp/a.png           # screenshot of the Eden window (never the whole screen)
emu/eden.sh log                       # the mod's log from the emulated SD card
emu/collect-logs.sh yuzu /media/tomas/Crucial/dev/mk8dx-work/emu/xdg/data/eden   # -> hardware-runs/emu-<time>/
python3 -I tools/analyze_run.py hardware-runs/emu-<time>
emu/eden.sh stop
```

While `race` runs, don't click in other windows: `xtest.py` refuses to send a key unless the Eden window is the active one.

## Strict mode, regressions and the mirror (2026-12-22)

- **Strict mode** is the default of `emu/eden.sh start` (`STRICT=0` for Eden's defaults): Eden stops at a bad memory access and logs a
  backtrace, as a console would crash. It also turns Eden's fast memory path off (CPU accuracy "Debugging"): with it on, the same null
  read stopped one run and passed silently in the next. Without strict mode such reads return 0, which hid real crashes for weeks.
- `emu/regress.sh <players> [race seconds] [extra config words]`: the everyday config from the title through every menu into a race, strict,
  with pictures in `$MK8P_EMU/shots`; exit 1 if the game stopped or a player 5-8 got no kart or HUD. `RACEKEYS="18 k p b h"` presses keys in the race (numbers wait). `RULES="Down Down Down Left Left"` presses keys on the rules page
  (this one: "No COM"); `MODE=gp` / `MODE=battle` runs a Grand Prix / Balloon Battle instead of a VS race.
- `emu/bootcheck.sh <config> [boots]`: strict boots only. Not enough by itself: one crash only came when a player count was picked.
- `emu/mirror.sh`: a writable copy of the setup in the home folder, for when the work drive is read-only
  (`export MK8P_EMU=$HOME/.cache/mk8dx-emu`).
- `eden.sh start` waits for 6 GB of free memory (`MINMEM`): Eden killed by the kernel looks like a crash. Keys and pictures only go to a
  window whose class is Eden's; a title search once matched another application. `eden.sh stop` retries until Eden is gone.
- `STEP=2 emu/regress.sh ...`: seconds between the race's pictures (default 10; use 2 to catch the FINISH banners).
- `emu/padtypes.py <qt-config.ini> <8 types>` (Eden closed): the kind of each pad: 0 Pro Controller, 1 Joy-Con pair, 2 left, 3 right Joy-Con.
  For the button letters, controller pictures and the pause hand-over. The keys are kept in `<ini>.pads`; all zeros puts everything back.

## What is installed (all on the work drive, nothing in the repo)

Everything lives under `/media/tomas/Crucial/dev/mk8dx-work/emu/` (override with `MK8P_EMU`):

| path | what |
|---|---|
| `run/Eden-Linux-de7e6e01d4-amd64-gcc-standard.AppImage` | Eden nightly de7e6e01d4 (2026-10-18), from `nightly.eden-emu.dev` (the project's own site; its GitHub repos are DMCA-blocked, `ryujinx.app`'s servers were unreachable). Runs straight from the drive (FUSE), Vulkan on the RTX 4060 |
| `env.sh` | sets `XDG_DATA_HOME` / `XDG_CONFIG_HOME` / `XDG_CACHE_HOME` to `xdg/`, so Eden writes nothing in the home folder |
| `xdg/data/eden/keys/` | copies of `prod.keys` + `title.keys` |
| `xdg/data/eden/nand/system/Contents/registered/` | firmware 22.5.0 (238 NCAs copied from `~/switch-update-23/off-card/firmware/22.5.0`) |
| `xdg/data/eden/nand/user/` | the v23 update (installed with *File > Install Files to NAND*; Eden refuses base games there) |
| `xdg/data/eden/load/0100152000022000/mk8dx-8p/exefs/` | the mod (`subsdk9`, `main.npdm`) from `emu/install-mod.sh yuzu` |
| `xdg/data/eden/sdmc/mk8dx-8p/` | the emulated SD card: `config.txt`, `log.txt` |
| `games/mk8dx-base.nsp`, `games/mk8dx-update-v23.nsp` | the NSZ dump converted with `nsz 5.0.0` (`pip install --target run/pylib nsz`; `nsz -V` verified every NCA); the game boots from the base NSP, the update comes from the NAND |
| `xdg/config/eden/qt-config.ini` | Eden settings; pads 1-4 connected with the same keyboard keys (see below) |

Eden's `eden-cli` crashes inside its loader, so the GUI is used. The nightly shows the game as 4.0.1 (title screen "Ver. 4.0.1",
log "RomFS: Update (v0.23.0) applied", main build id `158C0C73...` = the mod's target).

## Controls (Eden's keyboard defaults)

C = A, X = B, V = X, Z = Y, Q / E = L / R, M = Plus, N = Minus, arrow keys = d-pad, WASD = left stick. `emu/mirror-pads.py
<qt-config.ini> 4` (Eden closed) binds pads 2-4 to the same keys, so one key press acts for all four and the character /
parts / course screens click through. Pads 5-8 stay unconnected: `vpad58` drives those players.
(Since 2026-12-13 the connected pads 5-8 have K = Plus, H = A, U = d-pad right, O / P = L / R, so their L / R no longer
press pads 1-4's.)

## Findings from the first emulator runs

- The mod loads and **all 52 code sites match** v23; the title demo, menus, 5p selection (the `unlock` / `split4` gates) work.
- A 5-player Grand Prix loads and runs with the full `run22` config including `hud58` (**no load hang** here), with the Switch 2
  grid (3 + 2 centred), virtual autopilot pads for player 5, random picks and the hud58 probes logging.
- Not like the console: the cells next to the centred bottom row show the game's menu background (white / yellow) instead of
  black, and the log has no frame-pairing problem (the emulator presents differently), so freeze / flicker cannot be judged here.

## What it can and cannot tell us

| can | cannot |
|---|---|
| hangs / crashes in our code and in the game logic they trigger (load, HUD pages, page flow with `selprobe`) | frame pairing, freeze / flicker, update rates (real GPU timing) |
| layout, grid, divider, menus, picks, virtual pads, HUD page logic, load guard stages | performance, overclock effects |
| repeat runs in about two minutes with the mod's own log (and screenshots) | whether the emulator behaves like the console in every detail (UI timing can differ) |
