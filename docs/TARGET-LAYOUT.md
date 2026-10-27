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
  (480×540 at 1080p), i.e. **a 4-player quadrant split into a left and a right
  half**. Top row players 1–4 left to right, bottom row players 5–8.
- Each view is a normal chase camera, just narrower (portrait-ish, ~0.89:1).
- HUD per view, same element size as in 4-player:
  - item box (with second slot) at the top, on the **outer** side: top-left in
    columns 1–2, top-right in columns 3–4; ring in the player's colour;
  - position (1st, 2nd…) at the bottom, outer side;
  - coins and lap (`09 2/3`) at the bottom.
- One small minimap with racer icons in the middle of the screen.

So the 8-player layout = the 4-player layout with every quadrant split
vertically, the 4P HUD reused per half (outer-side placement per column).

## Character select (8 players)

- One shared character grid in the centre; 8 player panels at the sides
  (4 on the left, 4 on the right), each with the character on a kart and a
  name banner in the player's colour; cursors on the shared grid.

## Kart parts select (8 players)

- Two columns of 4 player rows. Each row: body / tires / glider strip in the
  player's colour, character preview on the outer edge, kart name below,
  stats panel (speed, acceleration, weight, handling, traction) for the
  focused player.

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
