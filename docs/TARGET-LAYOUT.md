# What the official 8-player mode looks like (Switch 2, version 4.0.0)

Notes from public gameplay footage ("Mario Kart 8 Deluxe 8-Player Split Screen
Gameplay! Switch 2 Update!", 4 Gamers Gaming, YouTube `xyrQfoJ_hqw`) and press
coverage (GameSpot, Kotaku, Nintendo Life, Sept 2026). Descriptions only; no
footage is stored in this repo.

## Facts

- Version **4.0.0** (our v23 / v1507328), released 2026-09-01, free.
- 8-player mode reportedly runs at **30 fps** on Switch 2.
- A Switch 2 accepts at most 7 original-Switch controllers; the 8th must be a
  Switch 2 controller. **The original Switch has no such limit: 8 controllers.**

## Race screen (8 players)

- **4 columns × 2 rows.** Each view is 1/4 of the width and 1/2 of the height
  (480×540 at 1080p). Top row players 1–4 left to right, bottom row players
  5–8. (5-7 players: see below.)
- Each view is a normal chase camera, just narrower (portrait-ish, ~0.89:1).
- HUD per view, same element size as in 4-player:
  - item box (with second slot) at the top, on the **outer** side: top-left in
    columns 1–2, top-right in columns 3–4; ring in the player's colour;
  - position (1st, 2nd…) at the bottom, outer side;
  - coins and lap (`09 2/3`) at the bottom, same side as the position, on a plain dark background for every player.
- One small minimap with racer icons in the middle of the screen.

So the 8-player layout = the 4-player layout with every quadrant split
vertically, the 4P HUD reused per half (outer-side placement per column).

## 5-7 players (footage: "Mario Kart 8 Deluxe - 5 to 8 Player Splitscreen", Nathan DeBoer, YouTube `1YMfV90srJQ`, checked 2026-10-27)

- **5 players: 3 × 2 grid** of equal 640×540 cells. Players 1–3 in the top
  row, 4–5 in the bottom row left to right; the bottom-right cell shows a
  close chase camera on the race leader (plus the CameraPlay face if a
  camera is connected).
- **6 players: 3 × 2 grid**, all six cells players (1–3 top, 4–6 bottom).
- **7 players: 4 × 2 grid** of 480×540 cells, players 1–4 top, 5–7 bottom;
  the bottom-right cell is the spare camera view.
- **8 players: 4 × 2 grid**, all cells players.
- HUD per cell, 3 columns: item box top-left, position bottom-right, coins
  and lap bottom-left in every cell. 4 columns: item box and position on the
  outer side (left for columns 1–2, right for 3–4), coins and lap under the position.
- The minimap stays at the screen centre in every layout.
- Players 5–8 have their own colours (item box ring, position numbers).

## Results and post-race (8 players; xyrQfoJ_hqw, 4:22-4:30, checked 2026-12-13 in the in-app browser)

- The results board (12 rows) is drawn over the centre of the 4 x 2 grid; the cells keep showing every player's view around
  it (their karts drive on after the finish). Player rows are filled with the player colours, players 5-8 red / blue / purple /
  orange; CPU rows dark.
- The post-race menu (Next Race / View Highlight Reel / Quit, X = the star count) is the stock one, centred over the grid.
- The pause menu isn't in these two videos: see the next section.

## Pause menu (8 players; YouTube 9EMv4FRLoIA, 1:26-1:29, checked 2026-12-22)

- Every player has an assist panel centred in their column: players 1-4 at the top edge, 5-8 at the bottom edge.
- Three buttons each: L smart steering, Y motion control (picture of the player's controller), R auto-accelerate, letters in the player's
  colour; on a sideways Joy-Con SL, the d-pad icon, SR. Only player 1 has a fourth one, X (map).
- Resume / Quit in the centre. All HUDs and the minimap are hidden while paused.
- Not seen in footage: the menu with 5-7 players (ours keeps each panel centred in its player's cell).

## HUD sides, checked frame by frame (2026-12-13)

- 8 players (xyrQfoJ_hqw 2:30): item box top left in columns 1-2, top right in 3-4; place bottom left in columns 1-2, bottom right
  in 3-4; minimap at the screen centre. Coins and lap: bottom left in columns 1-2, bottom **right** in 3-4 (2:45, checked 2026-12-22;
  "bottom left in every cell" here before was wrong), dark background for all eight players. The minimap icons of all players have a
  ring in the player's colour.
- 5 players (1YMfV90srJQ 0:25): item box top left, place bottom right, coins and lap bottom left in every cell; the spare
  bottom-right cell is a chase camera on a kart (no HUD).

Measured 2026-12-22 by fitting circles to the item ring in both (cell pixels at 1920x1080; "side" = the cell's outer edge):

| | big ring centre | radius | small slot | place | coins and lap |
|---|---|---|---|---|---|
| 4 columns (480 x 540) | 116 from the side, 82 down | 40 | outer side: left in columns 1-2, right in 3-4 | 72-80 from the side, 452 down | 32 from the left / 52 from the right side, 510 down |
| 3 columns (640 x 540) | 131 from the left, 89 down | 40 | left | 102 from the right, 467 down | 48 from the left, 488 down |

A player without an item has no ring at all, on Switch 2 too.

Colours sampled from the same frames (screen values; vertex colours in the game are linear light): item rings P5 (238,102,94),
P6 (68,112,223), P7 (170,58,231), P8 (229,109,28); place numbers P5 (244,78,80), P6 (86,98,238), P7 (241,106,238), P8 (249,125,46);
results bars, top to bottom, P5 (237,104,86)-(233,49,44), P6 (75,130,228)-(87,95,220), P7 (177,71,233)-(151,37,229),
P8 (229,120,33)-(217,82,35), names dark. Minimap: two thirds of the 4-player one, about the screen centre. Place numbers appear about
two seconds after GO.

## Our deviation for 5 and 7 players (0.9.9; `spare58` removes it in wide mode, 2026-12-13)

With `spare58` and wide mode (`layers58`) the mod does what Switch 2 does: the bottom row starts at the left and the spare cell
shows the race leader's kart camera (every kart's camera is built active for this). Without them:

Switch 2 shows a leader camera in the spare cell. We can't afford a fifth
view (all four render slots are in use), so the spare space is black and the
incomplete **bottom row is centred**: half a cell of black on each side
instead of one empty corner. 5 players: P1-P3 on top, P4-P5 centred below
(the screen's centre line is the border between them). 7 players: P1-P4 on
top, P5-P7 centred below. The game's vertical divider (`P_Partition_y`) is
hidden for 5-7 players because it would cut through a view.

## Menus (8 players; footage "Mario Kart 8 Deluxe - All Courses 200cc (8 Player Split Screen)", ProsafiaGaming, YouTube
`Ro6H_nkBa5c`, first minute, checked 2026-10-27)

- **Player colours** (sampled 2026-10-30 from the character-select banners of the footage, median of the banner pixels; P1-P4 match the
  Switch 1 banners sampled in Eden): P1 yellow `#FBCC48`, P2 cyan `#0EEEF1`, P3 coral `#F4797D`, P4 green `#76E955`, **P5 red `#E43938`,
  P6 blue `#129CF9`, P7 purple `#AB39F9`, P8 orange `#F07F56`**. The same colours frame the controller slots, cursors, parts strips and the race
  HUD. (The earlier note "P5 pink" was wrong: P3 is the pinkish coral, P5 a deeper red.)
- **Controller screen**: one row of 8 numbered slots (coloured frames for joined controllers, plain "5 6 7 8" for the
  empty ones), "Press L + R on the controller you want to use", "Press A when you're ready". (Switch 1 uses the
  system controller applet for this; the mod can't change it.)
- **Character select**: **one shared character grid in the centre** (6 columns, all characters), **4 player panels on
  the left and 4 on the right**: each a kart with its driver and a name banner in the player's colour. Players
  alternate sides: left column P1, P3, P5, P7, right column P2, P4, P6, P8 (so P1 Mario, P2 Luigi, P3 Peach, P4 Daisy,
  P5 Rosalina, P6 Yoshi, P7 Donkey Kong, P8 Bowser in the footage's CPU-style order). The grid fades out when everyone is
  ready.
- **Kart parts select**: two columns of 4 rows; each row: the player's character on a kart at the outer edge with the
  kart name under it, and a strip of three slots (body, tires, glider) in the player's colour; a finished player shows a
  large "Ready!" banner instead; the focused player's stats panel replaces the strip's neighbour.
- **Cup / course select** is the stock screen (one cursor, any player decides).
- **Fewer than 8 players** (7-player footage "7/8 Players Split Screen Mode", IMZ9pAVPI2s, 2:15-3:45, checked 2026-12-13): the
  absent player's panel stays in place as an empty slot: a light grey "----" name banner without a kart on the character screen,
  and on the parts screen an empty grey strip (three blank slots) with the same grey "----" banner.
- **6 players** ("Mario Kart 8 Deluxe 6-Player Split Screen Gameplay! Switch 2 Update!", 4 Gamers Gaming, YFqs2kucoyE, 0:22-0:56, checked 2026-12-23): **three
  rows, no empty slots**, over the full height. In 1280 x 720: banners at x 160 / 1120, y 194, 404, 612, about 207 x 25 (8 players: 183 x 22); part strips
  about 256 x 178 at x 377-633 and 647-903. The character grid is the same. 5 players: no footage found; three rows with one empty slot assumed.
- **Colour list** (E3PGUMdxj9o 0:47-0:60 with 8 players, YFqs2kucoyE 0:30-0:37 with 6): a dark grey box of 3 x 3 heads over the player's own kart, just above the
  banner; about 118 x 110 with 8 players, 158 x 150 with 6. The banner names the colour under the cursor ("Green Shy Guy").
- **Parts icons** of players 5-8 are in their characters' colours like players 1-4's (e.g. a Luigi body in green).
- **Title menu**: Multiplayer offers 2p-8p in one row; **team races** sort all players into red / blue (4 / 3 with 7 players).

The Switch 1 `CharaM4` / `PartsM4` screens are the same design with 4 panels (2 left, 2 right) and 4 colours, so a second
pass for players 5-8 would show their panels with players 1-4's colours (docs/SELECTION-PLAN.md).

## Consequences for the mod

- Rendering: keep the 4 quadrant layers and split each into two halves;
  the extra 4 halves need their own 3D layer, view block and camera
  (`3D Main|Sub0..Sub3` → add 4 more), and their own HUD instance
  (`2D Sub0..Sub3` → add 4 more).
- Menus: the Switch 1 build has only the 1/2/4-player character and kart
  screens (`CharaS/M2/M4`, `PartsS/M2/M4`). Options, simplest first:
  1. players 5–8 keep the CPU's character and kart (current state);
  2. a second pass of the 4-player screens for players 5–8, then copy their
     picks into the racer setup of karts 4–7;
  3. a mod-drawn 8-player screen (most work).
