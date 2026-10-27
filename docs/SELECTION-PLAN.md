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
