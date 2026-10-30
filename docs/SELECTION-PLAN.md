# Character / kart selection for players 5-8 (research, 2026-10-27)

Goal: players 5-8 choose their character and kart in the game's own menus, like players 1-4 (Switch 2: one shared
character grid, 8 panels). Today: `p5=..` config picks, `copypicks` (copy of players 1-4), `randpicks58`.

## What is established

- Pages (UI page ids, `EE5434` table, id = index - 1; page factories from the registry table at `E85830` + id*0x18):

  | page | id | factory | |
  |---|---|---|---|
  | Lyt_CharaPartsS / M4 | 20 / 22 | `4090E8` / `409160` | layout holders for the 1 and 4 player screens (no M2 entry in this range) |
  | CharaPresent / PartsPresent | 38 / 39 | `4092C0` / `409350` | presentation (selected character on a kart) |
  | CharaList0..3 | 40..43 | `40A2AC`, `40A2D8`, `40A328`, `40A388` | one character grid per local player |
  | CharaS / CharaM2 / CharaM4 | 44 / 45 / 46 | `40A400` / `40A538` / `40937C` (0x260 B) | the select screens by player count |
  | PartsS / M2 / M4 | 47 / 48 / 49 | `40A564` / `40A590` / `40A624` (0x240 B) | kart parts screens |
  | Rule, CourseVS, RaceStart | 50, 54, 58 | `40A6A4`, `40A8A4`, `40A9D8` | what follows the select |

- The racer configs the race uses are the 12 entries of 0x1C bytes at `racerMgr+0x4D1C` (`RacerConfigs`): body, tire,
  glider, character, variant, type, ... The load step applies them (`882A1C`, setters `892080` / `8920EC` /
  `892338`); the mod already rewrites entries 4-7 in those setters (copypicks / picks / randpicks58).
- With `cap4` the game runs as 4 local players: the select screens are the 3-4 player ones (`CharaM4`, `PartsM4`)
  and read the 4 local Player controllers. Controllers 5-8 are never read by the game.
- Players 1-4's choices end up in racer configs 0-3 (the mod's `copypicks` reads them at the setters).

## Switch 2 reference

See TARGET-LAYOUT.md "Menus": one shared character grid, 4 + 4 player panels (left P1 P3 P5 P7, right P2 P4 P6 P8), player
colours yellow / cyan / red / green / pink / blue / purple / orange, a parts strip per player and a "Ready!" banner. The
Switch 1 screens have the same design for 4 players.

## Approaches (cheapest first)

1. **Config / random picks** (done). No menu.
2. **Second pass on the single-player screens.** After PartsM4 finishes for players 1-4, send the flow back
   through `CharaS` / `PartsS` once per extra player with the "player 1 controller" remapped to No5..No8, and copy
   each result into racer config 4+k. Needs: the page flow (which sequence object decides CharaM4 -> PartsM4 -> Rule,
   how to re-enter), the remap point (the Player 0 controller object's npad id), and a way to know a pass is
   finished (the decide event on PartsS). Risk: the 4-object controller pool; a re-entered flow that reuses
   state and hangs.
3. **A mod-drawn picker** (no game pages): needs a way to draw; none yet. Not planned.

## What the next hardware run will tell (`selprobe`, configs/run22.txt)

`ui: open page ID (Name) layer L from main+X`, `ui: show page` and `ui: hide page` for every UI page: the order
and timing of CharaM4 / PartsM4 / Rule / CourseVS / RaceStart for a 5 player start, plus the callers
(`main+X` = the code that opened each page: the menu sequence's functions to hook for a second pass). Together with
the existing `trace` lines (`page transition`, controller screen, title-select decide) that is the flow.

Not started: anything that changes the flow. Doing it blind risks hangs; the load guard only covers race loads.


## Findings, 2026-10-30 (emulator, 8 players, `selprobe` + `padstack` + Ghidra)

The factory column of the table at the top is wrong for some rows (40937C is RaceStart, `mn_RaceStart_00`). Ground truth now comes from
the log: `ui: show page` prints the page's vtable and its layout name (vtable slot 13).

- The menu scene opens one fixed set of pages at boot (callers 4047D4..4058xx): 22 `mn_Page_Lyt_CharaParts_Multi` (the player panels: banners, part
  strips, `N_Chara_00` = the character grid, `N_Player_00..03`, `L_CameraPlay_0N`), 25 the background, 39 / 40 CharaPresent / PartsPresent, 41-44
  CharaList0..3 (one page per local player), 46 the character select flow (class vtable `main+1278940`, layout `cm_Page_Dummy`, no layout of its own).
- **Page 46's object is the select logic** (`selcalc:` probe): `FUN 4B99C8` is its per-frame calc. It loops `i = 0 .. count (+0x8C0)` with
  `slot = i > 3 ? 0 : i`, so every array it touches is four entries: state at `+0x904 + slot*8`, panels page at `+0x728` (page 22), grid part
  embedded at `+0x1B0`, per-slot pages 41-44 looked up by id (`0x28 + slot`, helper `8BF0EC`), picks in the race settings
  (`+0x1FB4 / 0x1FC4` ...). The pad read happens inside it (`padstack: main+1a58be4 <- 1a555d4 <- 4baa04`, 4BAA04 is in 4B99C8).
- Pads: the game reads No1-No4 through four controller objects; the mod's `PadId` hook (select.cpp) remaps ids globally, which is why round 2
  exists. The calc function runs on the menu thread and reads pads synchronously, so a remap scoped to one calc call is possible.

### Design: dual context ("instance B")
A second set of pages for players 5-8 (22 copy = done in sel8, 39, 41-44, 46 at spare ids), created like hud58's extra RaceView pages. Around
instance B's calc the mod switches the context: the UI manager's id -> page table entries (22, 39, 41-44, 46) point at B's pages, the race-settings
pick arrays hold B's picks, and `PadId` maps slot i to pad i + 4; afterwards everything is switched back. Instance B's grid icons are hidden
(only its cursors show over A's grid), its panels fill rows 3-4. Open problems: the 3D podiums (4 render slots, see sel8 `PlacePodiums`), the parts
screen needs the same treatment (ids 40, 49), banner colours 5-8 (the layout animation has 4 frames), what instance B's decide event does to the
shared flow (page 8BC4A8 transitions).
