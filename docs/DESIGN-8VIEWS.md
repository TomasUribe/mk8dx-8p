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
