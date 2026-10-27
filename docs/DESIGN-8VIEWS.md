# Design: 8 screens on Switch 1

Goal (from the official mode, see TARGET-LAYOUT.md): a 4×2 grid of 480×540 views
(at 1080p), i.e. every 4-player quadrant split into a left and a right half,
the 4P HUD reused per view, one minimap in the middle.

## How the game draws its views (static RE, 2026-10-27, Ghidra)

Addresses are `main+` offsets in v23. Details and the rest in RE-NOTES.md "Views".

```
race start
  ViewConfig::fillRace (7E76B8)          view config at sys+0x7F8
    entry i (5 x 0x18 at +0x38): slot, kind=1, target kart (+0x14)
    slot map +0xB0[4], split +0xCC (0 = 1 view, 1 = 2, 2 = 4)
  RenderEngine::setupViews (3CBD94)      render engine object (~0xC80 B)
    4 screen slots (+0x9BC, 0x20 each): entry, 3D layer, 2D layer, rect index
    rect index from a per-layout table (0x133EACC[layout*4 + slot])
  RenderEngine::applyLayout (3CD194)
    rect = table at +0xA38 (13 rects, built by 3C9E30 from the screen size)
    layer3D.rect (+0x30..+0x3C) = scale * rect, view block aspect = w/h
    layer2D (HUD) gets the same rect + per-layout HUD scale

every frame
  RenderEngine::syncCameras (3CC218)
    for each slot: layer3D.ctx (+0x68) = per-camera context (+0x958[entry])
                   view block (+0x238 + layer*0xC0) <- camera (+0x978[entry]):
                   fovy / near / far / two offsets
  gsys layer calc: copies layer.rect into its render context (x, y, w, h)
  renderer: draws the 14 fixed layer slots (3D Back, 4x 3D Sub, 4x 2D Sub, ...)
  camera engine (C6000..CB000): chase cameras look at the target kart of their
    view entry (C9200: entry.target -> racer object -> position)
```

Hard limits found: 4 screen slots, 4 camera/context pointers, 5 view blocks and
5 view entries, all fixed fields; the layer renderer iterates exactly 14 slots,
all used. So there is no spare slot to switch on for views 5–8.

## Options

### A. Alternate frames (first target)

Even frames: the 4 3D layers draw players 1–4's cameras into the left halves of
their quadrants. Odd frames: the same 4 layers draw players 5–8's cameras into
the right halves.

- GPU cost = 4-player cost (the Switch 1 bottleneck). Each view refreshes at
  half the game's frame rate (~15 fps per view at 30 fps), game logic stays 30.
- Needs: (1) the pixels of the half not drawn this frame survive until the next
  frame (**run 7 `alt4` tests this**); (2) 4 more camera states (one per extra
  kart), swapped in on odd frames, so chase-camera smoothing isn't shared
  between two karts; (3) the 4 extra HUDs (2D layers) — first version without.
- Camera states: the camera engine object (ctor C8328) holds 4 camera sets
  (look-at + projection + controller). Plan: duplicate the per-view controller
  state per extra kart and swap the 4 sets on odd frames, or retarget the view
  entries' target kart on odd frames and keep a second copy of each set.

### B. Four extra 3D layers (true 8 views)

Create 4 more `gsys::Layer3D` (ctor 68D0E4, 0x1090 B) with their own view
blocks, contexts and cameras, and draw them from a hook after the 4 main
layers (they can't join the 14 fixed renderer slots). Every view at full rate,
but twice the scene submissions per frame: on Switch 1 probably ~15–20 fps
without an overclock. Needs the per-layer calc (culling, GPU calc) to run for
the extra layers too. More RE: layer calc/draw entry points, model scene per
layer.

### C. Draw each layer twice per frame

Rejected for now: per-layer GPU uniform data (view matrices) is written once per
frame; a second draw in the same frame would reuse the second camera's data
for both draws.

## Run 7 results (2026-10-27)

- `halfviews` works: 3D and HUD of every view draw into the left half of
  their quadrant.
- Pixel persistence is **proven**: nothing clears the undrawn halves (they kept
  the menu background), and a half drawn once keeps its picture. Option A holds.
- The toggle must run per drawn frame, not per race logic frame (the 4-way
  split runs the logic ~2× per drawn frame).
- Cameras: every kart registers a kart camera with the camera manager, and
  `bindViews` (`C89CC`) gives each view its target kart's camera. Option A
  can then alternate the 4 views' targets (karts i / i+4) and rebind per drawn
  frame, if the cameras of karts 4–7 are updated (run 8's `camprobe`).

## Runs 9–11 (2026-10-27)

- A view can follow kart 5 once kart 5's kart camera is active (`cam58` /
  `human58`); alternating a view's rect per **shown** frame (`invokeDrawTV`)
  makes both halves of a quadrant live (`alt4`, run 10).
- Draw timing (run 11, measured): every view is drawn on every shown frame
  (60/s); the scene changes every other frame (~30/s). Alternating each view
  between kart i (left half) and kart i+4 (right half) per shown frame costs
  no more GPU time than 4 players and gives every one of 8 views ~30 new
  pictures a second.
- Camera switching per frame, first try (`share4`, 0.6.0, never run): rebind
  view 4 with `bindViews` every logic frame, kart 5's camera standing in for
  kart 4's on right-half frames.

## 0.7.0: `views58` (all four quadrants)

Static RE (2026-10-27, no hardware): `CameraMgr::calc` (`C8B60`) copies each
view's bound kart camera (position, look-at, up, fovy) into the view's own
output camera every logic frame, without blending (`C8D1C` / `C9568`). So a
view can show a different kart camera on any frame by applying that camera
again right after `CameraMgr::calc`.

- Pairing: quadrant v = player v+1 (kart v, left half) and player v+5
  (kart v+4, right half), for v < number of extra players. Other quadrants
  stay whole. (The official 8P grid has players 1–4 on top and 5–8 below; the
  same mechanism can do that by giving slot v the rects "top row column v" /
  "bottom row column v" once players 5–8 have their own HUD.)
- Layout: at `applyLayout` the shared quadrants' rects become their left
  halves, so the game itself fits 3D view and HUD (player v+1's) into it.
- Per frame: `syncCameras` hook puts each shared slot's 3D layer into the
  left or right half from the shown-frame count (run 10's proven pacing);
  `CameraMgr::calc` hook applies kart v+4's camera (alternate camera when its
  flag is set, as `bindViews` picks) on right-half frames. A counter logs
  frames where the two disagree; `flip58` swaps the camera side.
- Fallback `bind58`: run 12's per-frame `bindViews` method for all quadrants.
- HUD for players 5–8: not yet. `hudalt` tries alternating the quadrant's 2D
  layer rect and view-entry target with the half (HUD widgets keep per-view
  state, so this may flicker); the proper fix is a second HUD instance per
  shared quadrant (RE of the race HUD pages `RaceView0..3` / `rc_RaceView_4P`).

### HUD findings (static, 2026-10-27)

The race HUD pages are fixed members of the UI page enum (string table at
`EE5434`: `… RaceView0, RaceView1, RaceView2, RaceView3, Race, RaceViewFront0
… RaceViewFront3, Race_Intro …`), with layouts `rc_RaceView_1P_00`,
`rc_RaceView_2P_Ml`, `rc_RaceView_4P_Ml` (+ `_Front_`). So there are exactly
four HUD page instances and four "front" overlays; extra pages would mean
growing that enum and every array sized by it. Options, cheapest first:

1. `hudalt` (built, untested): one HUD page per quadrant, retargeted every
   frame. Risk: per-page state (rank / coin / lap animations, item roulette)
   reacting to the other player's values each frame.
2. Per-frame state swap: keep two copies of each RaceView page's dynamic
   state and swap them with the half (needs the page's state layout).
3. Draw-only second pass: render each RaceView page twice per frame into the
   two halves with different data, bypassing its animations.

Next RE step: find the RaceView page class (its ctor takes the view index;
callers of `C8F48`, the view target accessor, include the HUD), list what it
reads per frame (rank, coins, lap, item slot) and how its animations are
triggered.

## HUD for players 5-8 (`hud58`, 0.9.0, static RE 2026-10-27)

How the 4-player race HUD is built:

- The race scene's UI setup (`406870`) opens the Race page (id 0x69) and, per
  view entry v, a RaceView page (id 0x65+v) and a RaceViewFront page
  (0x6A+v): it writes the factory and owner into the page registry
  (`8BCC5C()`, +8 / +0x448 per id) and calls `openPage(scene, &id, layer)`
  (`8B3CB0`). Page ids are the UI enum (`EE5434`, id = index - 1).
- The Race page builds one view object (0x118 bytes, `54FCC4`) per view entry
  into a list at +0x350 (count, capacity 5, data at +0x358, inline storage at
  +0x360). A view object holds the entry's kart (+0xF4), player (+0xF8) and
  slot (+0x100) and the kart's race objects.
- RaceView onCreate (`547D20`) takes view object
  `list[viewSlot(kind - 0x65)]` (`86EB84` = view config +0xB0[view]) and
  builds the HUD parts from it (`547F78`: item box, rank, lap/coins, alarms;
  each keeps the kart index) and stores the parts back in the object.
- The Race page sends HUD events to every view object whose kart matches
  (`5355D8`); its list walks are bounded by the count.
- The UI manager (`8BDC8C()`) keeps pages by id (+0x30) and a draw layer per
  id (+0x40, u8, 0xFF = not drawn), written by the page show / hide calls
  (`724464` / `724484`).

`hud58`, per shared quarter v:

1. After the Race page's list is built, add a view object for kart v+4 (a
   copy of view entry v targeting kart v+4) and point the list at a 9-slot
   array.
2. After the UI setup, open one more RaceView page for it under a page id a
   one-console race never opens (97+v, local-wireless lobby and trial
   pages, right below RaceView0 so the scene's opened-id range only grows
   by these), with the factory, owner and layer of page 0x65+v. Its onCreate
   runs with kind 0x65+v and `viewSlot` returning the new object's index.
3. Show / hide of page 0x65+v are mirrored onto the extra page.
4. Every frame both pages run; the draw table holds only one: player v+1's
   page on left-half frames, player v+5's on right-half frames, neither on
   blank58's hidden frames. The quarter's 2D layer follows the half.

Checked statically since: the scene closes its pages by id from its lowest
to its highest opened id where the page's owner is the scene (`8B3B3C`), so
the extra page is closed with the others at the race end; and the draw
table is the UI's set of active pages (`72DD5C`, cursor navigation, walks
only entries that aren't 0xFF).

Unknowns for the hardware run: whether the draw table is what the UI draws
from (else both HUDs overlap in the left half, or the extra never shows),
whether hidden pages still update every frame, and the item box ring colour
(player v+1's: the copied entry keeps player v+1's player index).

## HUD style and colour per cell (0.9.11 notes)

Switch 2 (5-8 player footage): in 3-column layouts (5-6 players) every cell has the item box top left, position bottom
right and coins / lap bottom left; in 4-column layouts (7-8) item box and position sit on the outer side of the screen
(left for columns 1-2, right for 3-4). The stock 4-player HUD of slot v is left-style for v = 0, 2 and right-style for
1, 3 (item box and rank on the same side, coins / lap bottom). The style belongs to the RaceView page of slot v
(`50EFA8(root, view)` picks it), i.e. to the player index, and the player index also fixes camera, controller and
HUD data, so a player's cell can't take another slot's style without moving the player. For the grid the styles come
out as: 5-6 players P1 left, P2 right, P3 left (Switch 2: item left / rank right everywhere); 7-8 players P1 left, P2
right, P3 left, P4 right (Switch 2: P1, P2 left, P3, P4 right). Matching the style would need per-pane edits of the HUD
layout: not planned. Player colours (item ring, rank numbers) come from `420D18(player)`, a table for players 1-4 and
team colours 5 / 6, so players 5-8 use their partner's colour (Switch 2: pink, blue, purple, orange).

## `grid58` (0.9.2): the Switch 2 grids for 5-8 players

Switch 2 (TARGET-LAYOUT.md "5-7 players") uses two rows of equal cells:
3 columns for 5-6 players, 4 for 7-8, players left to right, top row first.
`grid58` moves every slot v to player v+1's cell at applyLayout and, on
shared slots, to player v+5's cell on that player's frames: the 4 render
slots can draw anywhere, so the cell order doesn't have to follow the slot
pairing. Same pairing, HUD and camera logic as split quarters.

Differences from Switch 2 that remain:
- shared cells get ~15 new pictures a second (unshared ~30);
- the spare cell with 5 or 7 players gets no leader camera (nothing draws
  there, so it keeps whatever was on screen before the race);
- HUD orientation follows the slot's 4-player quadrant (players 1 and 3 left
  style, 2 and 4 right style; players 5-8 copy their slot partner), not
  Switch 2's per-column placement;
- players 5-8 have players 1-4's colours.

## Steps

1. Run 7: `view5` (a view follows another kart), `halfviews` (8P column shape),
   `alt4` (pixel persistence across frames), probes. **Done**, see above.
   Run 8: `camprobe` (camera binding and updates), `alt4` per drawn frame,
   `copypicks` at the setters.
2. If `alt4` shows persistence: camera-state duplication for 4 extra karts and
   the odd-frame swap (option A), then HUD for players 5–8.
3. If not: look at where the 3D layers' colour buffer is cleared / resolved
   (`gsys::RenderBuffer`, `agl::RenderDisplay`) and either stop the clear for
   the other half or composite from a copy; else go to option B.
4. Performance: Horizon OC profile, resolution scale (`+0xBDC`), LOD.
