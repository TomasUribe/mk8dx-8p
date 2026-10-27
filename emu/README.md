# Testing the mod in a Switch emulator (plan, 2026-10-27)

Goal: catch crashes, hangs and logic mistakes (the race-load hang, HUD page creation, menus, layouts, virtual pads) without
the console. **Not** a substitute for the console where it matters most: the GPU timing behind the freeze / flicker of
shared views is the real hardware's.

## What the machine has

- Linux (X11), RTX 4060 Laptop GPU (driver 595), 20 threads, 15 GB RAM, `gdb` (x86 only), ImageMagick `import` / `xwd`
  for screenshots, `zstd`; no `xdotool`, no sudo.
- Game dump: `/media/tomas/Crucial/Games/ROMS/Switch/Mario Kart 8 Deluxe [NSZ]/` base `[0100152000022000][v0]` (6.77 GB
  NSZ) and update `[0100152000022800][v1507328]` (4.52 GB NSZ, = v23); keys `~/Desktop/prod.keys`, `title.keys`;
  firmware dumps `~/switch-update-23/off-card/firmware/22.5.0` and `23.0.1`.
- No Switch emulator is installed.

## What is needed (one decision, then everything else is local)

1. **A Switch emulator for Linux** that handles game v23 (a 2026 update: new key revision, firmware 22+). Candidates: Ryubing
   (Ryujinx continuation) or Eden (yuzu continuation). Their official release pages are not on GitHub (Eden's repo is
   legally blocked there, Ryujinx's is gone), so pick and download one yourself from the project's own site, ideally
   into `/media/tomas/Crucial/Games/Emulators/`; the sources I found are unverified SEO pages, so whether a given release
   supports firmware 22 / 23 and this update is not confirmed (it is the first thing to try).
2. Whether it loads **NSZ**: if not, the dump has to become an NSP (`pip install nsz`, or a small converter written from
   `tools/nxextract.py`; ~14 GB on the Crucial drive).
3. Keys and firmware copied into the emulator's own folders (local copies of your own files).

## What I would then do

- `emu/install-mod.sh <ryujinx|yuzu> <data dir> [config]`: puts `subsdk9` + `main.npdm` in the emulator's mod folder
  (`mods/contents/0100152000022000/mk8dx-8p/exefs` for Ryujinx, `load/0100152000022000/mk8dx-8p/exefs` for yuzu / Eden;
  exlaunch mods are known to run this way) and the config on its virtual SD card (the mod mounts `sd:`).
- Start the game, drive the menus with keyboard input injected through XTest (no xdotool needed; goes to the focused
  window, so it only runs while you are away), take screenshots with `import`.
- `emu/collect-logs.sh <ryujinx|yuzu> <data dir>` copies the log into `hardware-runs/emu-<time>/` and
  `tools/analyze_run.py` reads it like a hardware run.
- Players 5-8 use `vpad58` (no controllers); players 1-4 are virtual controllers in the emulator.

## What it can and cannot tell us

| can | cannot |
|---|---|
| hangs / crashes in our code and in the game logic they trigger (load hang, HUD pages, page flow with `selprobe`) | frame pairing, freeze / flicker, update rates (real GPU timing) |
| layout, grid, divider, menus, picks, virtual pads, HUD page logic, load guard stages | performance, overclock effects |
| repeat runs in seconds, with a debugger-like loop (our log lines, `gdb` with an emulator GDB stub needs `gdb-multiarch`) | whether the emulator behaves like the console in every detail (UI timing can differ) |
