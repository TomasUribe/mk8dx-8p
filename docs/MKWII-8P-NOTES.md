# How MKWii 8P Splitscreen does it, and what that means for MK8DX

Reference: [therenow9/mkwii-8p-splitscreen](https://github.com/therenow9/mkwii-8p-splitscreen) (GPLv3), game code in the
[rr-pulsar fork](https://github.com/therenow9/rr-pulsar) branch `splitscreen8`, `PulsarEngine/SplitScreen8/` (21 files, ~8,700
lines). Read 2026-10-31; nothing copied, only the approach.

## Their approach

- **Races: real screens, not time sharing.** `RaceScene::GetScreenCount` answers 6 or 8 (5-6 locals: 3x2 tiles, 7-8: 4x2),
  `GameScreen::CalcDimensions` gets a grid rect per screen, camera routes are copied per screen. MKWii's engine builds its
  screens from that count, so each player gets a real view every frame. The scenario's own `screenCount` stays 4 for the
  ~100 code paths sized by it.
- **Players 5-8 never go into the game's 4-wide arrays.** Side tables sized 8 (`hudPlayerIdsExt`, `extPicks`, `extPads`);
  locals past the 4th are hidden as "no player" while the game sets up 4-wide state, then given slots 4-7 afterwards.
- **Spare-tile models**: CPUs shown on spare tiles use the light models the game already uses for 3-4 player split.
- **Memory**: sized per feature, in fixed arenas, built before anything fragments the heap; tracks that do not fit at 5-8
  players are greyed out.
- **Menus (character / kart previews)**: the game renders each player's preview model into a texture (4 passes, 4 textures).
  For players 5-8 they build their own preview models (the game's model class in raw storage, set up field by field, one
  fixed heap arena per player, loaded the way the game loads a player's model), their own 4 textures, and make the draw loop
  run 8 passes, showing only that player's model in each pass. The textures go on 2D layout panes.

## What carries over to MK8DX

| MKWii piece | MK8DX counterpart | State |
|---|---|---|
| Side tables for 5-8, never index 4-7 of 4-wide arrays | dual8 instance B, `select::SetExtraPick`, hud58 | done |
| Hide locals 5-8 while 4-wide setup runs | drive58 / copypicks / human58 | done |
| Screen count 6/8 with grid rects | `grid58` rects + `views58` (time-shared 4 layers) or `layers58` (8 real layers) | time sharing works; `layers58` blocked: gsys models keep 4 per-view slots |
| Own preview models for 5-8 in fixed arenas | podium models for 5-8: MK8DX's podiums are models owned by the menu UI presenter (`398898()+0x270`, 4 inline entries 0x138 apart at +0x568), drawn straight into the 4 podium layers, not into textures | to build |
| Extra draw passes, one player shown per pass | draw each podium layer with its own visibility; two podiums per layer (P1+P3, P2+P4, P5+P7, P6+P8) with an off-axis projection (view block offset +0xB4) | to build |

Main difference: MKWii's engine already takes a screen count and its menu previews already go through textures, so adding
passes is cheap. MK8DX's gsys renderer is built around 4 views (per-model view slots), so the race side stays time-shared
unless `layers58` gets past the model view slots, and the podiums need their own models plus regrouped views.

## MK8DX podium findings so far (2026-10-31, night)

- The menu 3D stage is the UI object `398898()+0x270` (vtable 1267148; setup `425C70`: a 100 MB "HeapResident" heap, the
  presenter `new(0xD30)` + ctor `42FC84` at +0x70, init `430154`). It also owns the "EarthFlare" / "ShootingStar" effects.
- The presenter's four player entries (+0x568, +0x6A0, +0x7D8, +0x910; vtable 1267358) are the **podium platforms**: each has
  a model at +8 (vtable 12B51B0; bones "Center", "Ticket"; effect "NewParts"; anim "Ticket_Change"), shown per view with
  `68FA38(model, on, view)`. The director tells it which ones to show (`148600` -> `427648` -> `430CC4`).
- The kart and driver standing on a platform are a separate object. Hiding director kart 0 through `173020` / `E0C14` /
  kart+0x48 did not hide P1's kart, but the model-level switch (`173448` -> `141590`) was left on, so the director's karts
  are still the likely kart models. Next test: switch `141590` off for kart 0 in view 0.
- So players 5-8 need: four more platforms (entry objects of the presenter's kind, own heap) and four more karts (the
  8-kart director already builds them), placed in the regrouped views.
