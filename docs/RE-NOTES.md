# RE notes (v23 `main`)

Offsets are memory offsets into the decompressed `main` (text at 0). Build id
`158C0C7399AABD7BF83795C2EF3484C7`. Confidence: **proven** = read from code or
data; **inferred** = from usage, not confirmed on hardware.

## Title select (player count)

| offset | what | conf. |
|---|---|---|
| `4D92E8` | `TitleSelect::onEvent(this, ev)`. `ev+0x08` button id, `ev+0x28` event type (0 = focus, 2 = decide), `ev+0x00` must be non-null | proven |
| `4D93DC` | decide: ids `0x64..0x6A` go to a 7-entry table (Record, Amiibo, MKTV, Manual, Labo, …) | proven |
| `4D9460` | decide, other ids: `sub w8,w8,#0x17; cmp w8,#3; b.hi 4D9748`. Ids `0x17..0x1A` (5–8 players) play `SE_SYS_DECIDE_M`, open the sub-page at `this+0x668` (the Switch 2 dialog) and set state `0x15` | proven (code), inferred (dialog text) |
| `4D9748` | normal decide path: jump table `0xF29604` over ids `0x0A..0x29` | proven |
| `4D9774` | ids `0x14..0x1A`: `players = id - 0x12` (2..8) | proven |
| `4D9894` | `cmp w21,#4; b.gt 4D9928`: for more than 4, skip writing split mode and use layout variant 0 instead of 4 | proven |
| `4D9920` | `str w9, [settings+0x1FA8]`: split mode, 2 for 2P, 3 for 3–4P | proven (values), inferred (meaning) |
| `4D99A8` | `str w21, [settings+0x1FA4]`: local player count | proven |
| `4D99BC` | `PlayerMgr::setup(mgr, count, 1, 0)` at `869180` | proven |
| `13D56C` | sets a layout/animation variant: `obj+0xEC = w1`, `obj+0xF0 = *x2`, `obj+0xEB = 1` | proven |

Telemetry names for the choices (`4DA308..`): `Single`, `Multi-2players`,
`Multi-3players`, `Multi-4players`, `Wifi-2players`, `Local-Single`,
`Local-2players`, `Wifi-Single`. Nothing for 5–8.

## Players and controllers

| offset | what | conf. |
|---|---|---|
| `5FBDC8` | `nn::hid::SetSupportedNpadIdType` with 9 ids (No1–No8 + Handheld), at boot | proven |
| `7C54AC` | `SetSupportedNpadIdType` with 5 ids (some mode switch) | proven |
| `861044` | wrapper calling `nn::hid::ShowControllerSupport(&result, this+0xF5)`. Stores `ok` at `+0x311`, player count at `+0x314`. vtable slot 12 of the class at `0xE10140` | proven |
| `869180` | `PlayerMgr::setup(mgr, count, bool, bool)`. Player objects at `mgr+0x58[i]`, count at `mgr+0x50` | proven |
| `869760` | per-player update loop over 12 slots (`mov w21,#0xC`) | proven |

Controller objects (run 1 crash path):

| offset | what | conf. |
|---|---|---|
| `868B0C` | PlayerMgr init: creates **16** player objects (size `0x2B0`) into `mgr+0x50` (sead::PtrArray), plus 16 `0x120`-byte objects into `mgr+0xE8` | proven |
| `868A80` | PlayerMgr reset: for players 0..15 sets `player+0x224` = 0 for 0, 1 for 1..11, 4 for 12..15, then `setup(mgr, 1, 0, 0)` | proven |
| `8650E4` | `Player::reset(player, state*, bool, bool)`: clears fields, tail-calls `setState` | proven |
| `864FCC` | `Player::setState(player, state*)`: state 0 with no controller (`player+0x200`) calls `GetFreeController(player+0x38, player+0x48)`, then `7CE99C(ctrl, player+0x208)` | proven |
| `86A594` | `GetFreeController(owner, playerIndex)`: controller ids **0–3 only**; first id not held by another player, from `GetControllerMgr()+0x50` array; NULL if all 4 are held | proven |
| `8ACE0C` | `GetControllerMgr()` = `(8ABA80())->[0x7F0]` | proven |
| `7CE99C` | `ctrl+0x394 = w1 & 1` (leaf) | proven |
| `86A708` | maps index 0..3 → table {0,1,2,3}, ≥4 → 4 | proven (code), meaning unknown |

Controller object: id at `+0x768`, release via vtable `+0x70`, flag at `+0x394`.

Readers of `[settings+0x1FA4]` (local player count), each a candidate for M3/M4:
`4443D4 4922DC 49235C 492698 492718 4B16F8 4B734C 4B7778 4B80A0 4B96AC 4B972C 4BA824 4BA9F4 4BAD7C 4BB924 4C0978 4C17BC 4C3754 4D4000 4DC388 4DC978 4DF3F0 4FB6C8 4FC62C 4FCF40 4FD358 53E480`.
Writers: `4D6B78 4D853C 4D99A8 4D9B70 4D9CCC 4D9E28 4D9F90 4DA0F8 4FA678 4FA774 4FA7F8 4FA810`.

Local-player slot accessors (run 2 crash path):

| offset | what | conf. |
|---|---|---|
| `3FDD70` | per-local-player setup over `settings+0x1FA4` block: count at +0, three 4-entry u32 arrays at `+0x36C/+0x37C/+0x38C` | proven |
| `8BF158` | local slot object `i` from a 5-entry table (`i >= 5` → slot 0) | proven |
| `8BE068` | slot object → Player: NULL if `slot+8 > 3`, else `PlayerMgr[86EBF8(idx)]` | proven |
| `7C54AC` | narrows supported npads to No1–No4 + handheld (table `F72E48`); boot uses No1–No8 + handheld (`F554AC`) | proven |

Controller screen decision:

| offset | what | conf. |
|---|---|---|
| `4BA994..4BAA98` | before character select: for each local player, `8BE248(slot, players==1)`; any failure (or `+0x9D0`) → page `+0x4E8` → `ShowControllerSupport`; else straight on | proven |
| `8BE248` | usable = slot ≤ 3, player's controller (`+0x200`) exists, `vtable+0xA0` true (connected), `vtable+0x80` true (style allowed) | proven |
| `861AE0..861B94` | `ControllerAppletThread`: worker thread runs the applet call (`861044`), then clears `+0xF4` | proven |
| `4B8A5C`, `4BAA9C` | only writers of `+0x9D0`, both clear it | proven |

## Karts (the 8-player route)

| offset | what | conf. |
|---|---|---|
| `13FA00` | `KartDirector::CalcAI(director)`: for each kart (`count +0xC0`, `Kart** +0xC8`) not `isHumanOrRemote`, queue AI unit `5ABCC(director+0xB0, i)` into job `director+0x238` | proven |
| `13F1D8`/`13F26C`/`13F36C` | `CalcPosition` / `CalcMove` / `CalcApply` job stages (labels `EDCC39/54/7B`) | proven (labels) |
| `16DCA0` | `isHumanOrRemote(kart)`: `kart+0x38 -> [8] == 2` or `kart+0x8 (info) -> [0xD3] == 0` | proven |

Pads and AI units (M3 groundwork, static only):

| offset | what | conf. |
|---|---|---|
| `5FC03C` | pad manager update: `for i = 0..[mgr+0x28]` (last index = handheld, id `0x20`), style via `GetNpadStyleSet`, state via the matching `GetNpadState` into `mgr + i*0xC40 + 0x58`; 9 blocks (No1–No8 + handheld) | proven |
| `5ABCC` | AI unit for kart i: `aiMgr->[0x60][i]->[0x58]` (`aiMgr = director+0xB0`) | proven |
| `62176C` | job list add: `list+0xB8[count++] = item` (capacity `+0xB0`) | proven |
| `6212C0` | job list ctor (7 lists in KartDirector at `+0x170..+0x620`, ctor `13D1xx`) | proven |
| `CB608..CC3FC` | methods of the 4 controller objects (vtable `11B8C50`); `+0x768` id read at `CB65C/CBEA8/CBEE4/CC0DC` | proven |
| `47DD20` | `ChangePlayerCPU` is a UI animation name (pane anim), not kart logic | proven |

Open: the per-kart input struct (written by the pad path for humans and by AI
units for CPUs) is not located yet. Next: the AI unit class (vtable of
`aiMgr[0x60][i][0x58]`) and the kart code that reads `player+0x200`.

## Kart input (M3)

| offset | what | conf. |
|---|---|---|
| kart `+0x08` | driver unit ("info"); kart `+0x40` = kart index (`16DC98`) | proven |
| `16FA60..` | unit ctor (unit, ?, kart, racerSetup): type = `setup+0xD54` (0 human → `+0xD0`, 1 CPU → `+0xD2/+0xD3`, 3 → `+0xD4`); sources: `+0x10` human (ctor `179850`, 0x70 B), `+0x18` AI (ctor `17A14C`), `+0x20` ghost? (ctor `18D800`) | proven |
| `173E9C..` | per frame: clear input `unit+0x170..`; if `+0xE7` ghost source fills; if `+0xD3` AI source fills, else human source fills (`src->vtable[+0x20](src, &input)`); then `173FE4(unit, &input)`, then apply via `unit+0x28` (`183128`) | proven |
| `1730AC` | `setCpu(unit, b)`: `+0xD3 = +0xD2 = b`; `+0xE7 = b ? 0 : +0xE8` | proven |
| `175F08` / `176054` | auto-drive on / off (`+0xD3 = 1` / `+0xD3 = +0xD2`) | proven |
| `179940` | human fill: idx = `8ACF8C(kart index)`; idx < 0 → `input+0x20 = 0`, return; ctrl = `8ACF3C(idx)`; input bits from `ctrl+0x114` (bit0→0x1, 3→0x8, 4→0x20, 5→0x40, 6→0x80, 7→0x100, 9→0x400, 2→0x200), `ctrl+0x8` bit3 → 0x10, bytes `input+4..8` from `ctrl+0x35C/+0x344/+0x114`, floats `input+0x1C`, `+0x20`; stick via `179EC8` | proven (code), meaning of bits from run 4 |
| `8ACF8C` | kart index (0..11) → controller index via a 12-entry table at `sys->[0x800]+0x1CC`, -1 = none | proven |
| `8ACF3C` | controller index → controller manager entry (`sys->[0x7F0]`, 4 entries) | proven |
| `7C6xxx..7CFxxx` | controller class computes `+0x114` action flags (23 writers, control-scheme dependent) | proven (writers) |

Controller fields read by the human fill (`179990`): `+0x114` action flags,
`+0x344` mode, `+0x35C` tilt byte, `+0x370` (read-modify-write), `+0x380/+0x38C/+0x398`
(only when mode == 1). Stick via `179EC8`: `ctrl+0x120/+0x124` (f32) → clamped into
`input+0x0C..+0x18`; with `input+4` set it uses gyro (`7C8924`) instead. `7C8904(ctrl, &v)`
always runs: `ctrl+0x358 = v`, then `ctrl->vtable[+0x98](ctrl)` (virtual call).
`8ACF8C` callers: `3FD00`, `3FD38`, `179960` (human fill), `8781AC`.

Input struct bits (run 5, measured): `0x1` accelerate, `0x2` brake, `0x8`
drift held, `0x10` hop (first frame of the drift press, together with `0x8`),
`0x200` item (+ `input+7 = 1`), `0x400` look back. Steering floats at
`+0x0C` (x), `+0x10` (y), `+0x14` (x again); `+0x18`, `+0x1C`, `+0x20` stay 0
in normal steering mode.

Plan for driving karts 4..7 (superseded by the input-struct fill in 0.4.0): clear `+0xD3` on those units, hook `8ACF8C` to
return 4..7 for them, hook `8ACF3C` to return a mod-owned controller block for
4..7, filled each frame from `nn::hid` No5–No8 with the mapping from run 4.

## Views (Ghidra, 2026-10-27)

| offset | what | conf. |
|---|---|---|
| `3CA4A4` | render layer setup: `3D Main\|Sub0`, `3D Sub1..3` (layer ids 2–5, `gsys::Layer3D` 0x1090 B, ctor `68D0E4`), `3D Back`, `3D Extra` (11), `2D Back` (1), `2D Sub0..3` (6–9), `2D Main/Front/Overlay`; 3D list at `re+0x120`, 2D list `re+0xB8`, back `re+0x158`, extra `re+0x178` | proven |
| `3C6A20` | `RenderEngine::draw_`: iterates the layer renderer's **14** fixed slots | proven |
| `3C9E30` | rect table `re+0xA38`, 13 × `{x0,y0,x1,y1}`: 1 full, 2/3 left/right half, 4 `{0,h/2,w/2,h}`, 5 `{w/2,h/2,w,h}`, 6 `{0,0,w/2,h/2}`, 7 `{w/2,0,w,h/2}`, 8–11 offset by constants | proven |
| `3CBD94` | `setupViews`: view config → 4 screen slots `re+0x9BC` (0x20 each: entry, 3D layer, 2D layer, 3D id, 2D id, rect idx `+0x14`, flags `+0x18`); layout `re+0xBD8` | proven |
| `3CD194` | `applyLayout`: `layer.rect (+0x30) = re+0xBDC (scale) * rect[slot.rect]`, view block (`layer+0x70`) aspect `+0xB0`, dirty `+0x8`; same rect for the slot's 2D (HUD) layer (`re->[0xC0][slot+0x08]`, count `re+0xB8`) + its 2D projection from the layout's HUD scale tables `133EB0C/14` (`3CE73C`); slot flags `+0x18` 3D on, `+0x19` 2D on, `+0x1A` | proven |
| `3CC218` | per frame: `layer.ctx (+0x68) = re+0x958[entry]`, view block `re+0x238+layer*0xC0` ← camera `re+0x978[entry]` (fovy/near/far via vtable `+0x30/+0x28/+0x20`, `+0xB4/+0xB8`) | proven |
| `665xxx` | gsys layer calc copies `layer.rect` into its context (`ctx+0x370..+0x37C` x, y, w, h) each frame | proven |
| `8AC320` | view config = `sys+0x7F8`, created by `8ACC24` (0x128 B) | proven |
| `7E76B8` | `ViewConfig::fillRace`: split `+0xCC`, per local player i: entry i `{slot=i, kind=1, target=kart of player i}`; `7E7AF8` rebuilds slot map `+0xB0` | proven |
| `7E7950` | view config modes (1/7 single, 2 four fixed, 3 race fill, 4/5, 6 two) | proven |
| `C9200` | camera target: view entry kind 1/3, `entry.target` → racer object → position | proven |
| `C8328` | camera manager ctor (0xB00 B, created by `C7B74` at `cameraScene+0x1F8`): 4 look-at cameras (`+0x5B0/+0x610/+0x670/+0x6D0`) + 4 projections (`+0x730..`, ctor `61BD1C`) | proven (structure), roles inferred |
| `C8F48` | `viewTargetRacer(view)`: `entry.target` (kind 1/3), unless a scene override at `scene+0x228` (replay/spectate) answers; 19 callers (HUD, kart, sound…) | proven |
| `C9380` | per-view target info used by the per-view loop at `112440` (kart-camera region `110000..116000`) | proven (call), meaning open |
| `13D778` | KartDirector ctor: for every kart (0..count-1) `new 0x368` kart (`16E3DC`), `16CA28` creates its parts incl. the kart camera (ctor `117DE8`), and sets `kartCam+0xCB = 1` (`119CE4`) | proven |
| `1184E4` | kart camera init (from the kart's virtual `16CF70`): registers `{kartCam+0x8, +0x40, +0x78, &kartCam[0xCA]}` for its kart index (`kartCam+0xB0` → kart, index `+0x40`) | proven |
| `C8F24` | `CameraMgr::setKartCameras(mgr, kart, rec)`: copies 0x28 B to `mgr+0x3D0 + kart*0x28` (12 entries; only caller `1184E4`) | proven |
| `C89CC` | `CameraMgr::bindViews(mgr)`: per view v: `target = C8F48(v)`; camera = entry `+0x3D0` (or the alternate `+0x3D8` when `*entry[+0x18]`); new node at `mgr+0x3B0+v*8`, `node+0 = camera`. Callers `13EF00` (KartDirector), `CEDB0`, `3D763C` | proven |
| `C8B60` | `CameraMgr::calc(mgr)` (vtable, every logic frame): per view v, if its request list (`+0x78 + v*0xD0`, count `+0x80 + v*0xD0`) has a top node, `C8D1C(mgr, v, node->camera)`, else `mgr->[0x60][v] = mgr->[0x68][v] = 0`; then each `mgr->[0x60][v]`: `vtable+0x20(cam, cam+8)` and bit 0 of `mgr+0xAF0 + v*4` cleared | proven |
| `C8D1C` | `CameraMgr::applyView(mgr, v, camera)`: by `camera+8` type: 0 → `mgr->[0x60][v] = camera+0x10`, `[0x68][v] = camera+0x18`; 1 → `C9568`; 2 → `C9698` | proven |
| `C9568` | type 1 (kart cameras: `kartCam+0x10` / `+0x48` = 1): copies position / look-at / up (`camera+0xC..+0x2C`) into the view's output camera `mgr+0x5B0 + v*0x60` (`+0x38..`), fovy (`camera+0x30`) into its projection `mgr+0x730 + v*0xC0` (`61BDD0`), and points `mgr->[0x60][v]` / `[0x68][v]` at them. No blending: a view can be switched to another kart camera any frame | proven |
| `11864C` | kart camera placement (start / respawn, from `16D82C`, `173144`): pose from the kart matrix, `kartCam+0x20` = kart position + offsets, `+0x14` look-at | proven (code), field roles inferred |
| `3CC218` | `RenderEngine::syncCameras`, called once per drawn frame from `3C495C` | proven (call); rate measured in run 8 |
| `UnitPosition` | driver unit `+0x2A8` f32 x/y/z (read by `11864C`) | inferred |

| `117DE8` | kart camera ctor `(kartCam, kart)`: active flag `+0xC8` starts 1, cleared if unit `+0xD2` (CPU) or `+0xE7` (ghost), forced 1 if unit `+0xE9`; when active (and mode 2) it also creates a 0x338 helper (`3AF77C`) at `+0xD0` | proven |
| `16FB20` | driver unit ctor: `unit+0xD2 = (racer config type == 1)` | proven |
| `1730B4` | `unit.setCpu(b)`: writes `+0xD3` and `+0xD2` together | proven |
| `3C6A20` | `RenderEngine::draw_(re, u32*)` (sead task vtable): runs the calc of the 14 fixed layers (`664F80`, copies `layer.rect` into the context); **never called in races** (run 9) | proven |
| `705B4C` | `gsys::SystemTask` "Draw(invokeDrawTV)" `(task, drawCtx)`: draws the TV image, once per shown frame; only caller `7044D0` ("Draw(TV)") | proven (code), rate in run 10 |
| `703A90` | `SystemTask::calcFrame(task)` (vtable `E95FD0`): profile scopes "CalcFrame" … "CalcCommand"; calls `705504` (resource editor calc, then the frame manager calc) and `667358` | proven (code) |
| `666E54` | gsys frame manager calc `(sys, flag)`: per-renderer layer calc (`683274`), snapshot of each renderer's `+0xC78..+0xC88` to `+0xC98`, then `sys+0x57A`++ (u8 frame counter). `sys = *(*(main+0x12FA5E0))` | proven (code) |
| `66771C` | draw gate `(sys, drawCtx, renderer index)` from invokeDrawTV: draws (`6845F8` / `6842E0`, then `6831B0`) and returns 1 when `+0x57A % +0x57B == 0`. `667358` (calcCommand) and `6676BC` use the same test. The ctor (`666740`) sets `+0x57B` = 1 and no code writes it again: every frame is drawn | proven |
| `16FA58` | driver unit ctor `(unit, kart index, kart, racer info, f32)`: `+0xD0 = type==0`, `+0xD2 = +0xD3 = type==1`, `+0xD4 = type==3` (type = `info+0xD54`); human units get a 0x120 component (`150498`, `unit[0x14]`); stats via `170738` (CPU stat row `0x14` when `+0xD2`) | proven |

Run 7 (`view5`): view 4 retargeted to kart 5 showed a still, high camera
with no kart in it. Run 8 (`camprobe`): karts 5–8's cameras are registered
but inactive (position 0,0,0 all race, flag `+0xC8` from the ctor above);
players 1–4's follow their karts. 0.5.3 `cam58` builds them as active.
Rates (run 8): KartCalcAI and `syncCameras` both 60/s in the 4-way split.

## Items and horn (run 10)

| offset | what | conf. |
|---|---|---|
| `173E30` | unit input step: clear input, fill (ghost / AI / human source), `unit+0x1CC` bit 16 = `input+7` (item button), `173FE4` (start boost), `183128` (apply), … | proven |
| `1300F8` | kart effect object: on the edge of `unit+0x1CC` bit 16 starts the horn effect (`HandleELink`) and sound 10; also `+0x16E7` of the sound object (`1750AC`) | proven |
| `3F6D4` | `ItemOwner` ctor `(owner, kart index)`: `+0x38 = 0`, `+0x3C = 0`, `+0x40 = kart index` | proven |
| `3FC70` | `ItemOwner::calcInput(owner)` (from `3F814`): `isCpu` (`14222C`) → button held `owner+0x38`, direction `owner+0x3C`; else Player (`owner+0x50`) controller `+0x200`: held `+0x14C` bit 2, direction `+0x164`, return if no controller. Press / release edges via `owner+0xED`, then `97DC` uses / throws | proven |
| `718E0` | CPU driver `setButtons(this, flags)`: `this+0x90`: `+0x74/+0x75/+0x76` = bits 0/1/3, item owner `this+0x98`: `+0x38` = bit 2 | proven |
| `71A2C` | CPU driver steering: `owner+0x3C` = same u32 as its input `+0x70` (next to a float at `+0x6C`) | proven |
| `162F0` | `item.setThrowDir(f32 y)`: `+0x218 = y`; back = `y < -0.5` (`y < 0.5` for kind 2), kind 5 never | proven |
| `14222C` / `142238` / `142268` | kart getters (`kart+0x48` = unit): `+0xD2` isCpu, `+0xD3` AI driving, `+0xD4` | proven |

## Course clip areas (run 13)

| offset | what | conf. |
|---|---|---|
| `8005B4` | course map data ctor: object lists incl. `ClipArea` (`+0x90`), `EffectArea` (`+0xB0`); `ClipPattern` (`8009D8`) | proven |
| `7FFB60` | ClipArea list accessor (`scene+0x220` → `+0x190` → `+0x90` / `+0x98`); only callers in the kart-camera code (`1117B4`, `111C84`, `111F6C`, `112408`) | proven |
| `112440` | `ClipMgr::calc` (from `10B154`): per view v, clip pattern = the racer's (`C9380` → racer table `+0x78`) or the ClipArea containing the view target kart's position (`C8F48`); on change `vtable+0x1E0(v, pattern)` and `19BF14(obj, visible, v)` per clip object: pattern objects hidden, -1 (no target) all shown, -2 (non-racer view) all hidden | proven |
| `F7337C` | invalid racer handle (u16 `FFFF`, `FFFF`) returned by `C9380` | proven |

## Character and kart part ids

| offset | what | conf. |
|---|---|---|
| `412B5C` | builds the character name table (54 entries, `Sample` at 0): character id = index - 1. `Mario` 0 … `DK` 9 … `Mii` 29 … `FK` (Funky Kong) 49, `Kinopeach` 50, `Pauline` 51, `Mii` 52; 29 and 52 are the two ids kart creation special-cases (`16DEF4`) | proven (ids 0 and 49 match runs 7-11) |
| `40C5F4` | builds the parts name tables: bodies at `+0x90` (`Sample_Body`, `K_Std` …, 41), tires `+0xA0` (`T_Std` …, 22), gliders `+0xB0` (`G_Std` …, 15); id = index - 1 | proven (body 8 `K_Pch` Prancer and glider 10 `G_Ptv` MKTV Parafoil match run 8's player 1) |

Internal names in id order are in `mod/source/program/picks.cpp`; English
names for the newer parts are inferred from them.

## Racers (character / kart parts)

| offset | what | conf. |
|---|---|---|
| `8AC21C` | racer manager = `sys+0x808` (0x9A50 B) | proven |
| `882A1C` | racer manager load step `(mgr, phase 1..12)` (vtable method); phase flags table `F73D50`; bit 2 applies the 12 configs at `mgr+0x4D1C` (0x1C each) to the racer infos, bit 3 loads models | proven |
| `892080` / `8920EC` / `892338` | racer info setters: copy config into `info+0xD40` (body, tire, glider, character, u16 variant, type, ?); `8920EC` also requests the character model (`info+0x2C0`) and vehicle model (`info+0x360`). The load step calls them with `cfg = mgr+0x4D1C + slot*0x1C` (`8830B4`, `883074`, `883280`, `88304C`, `88309C`) | proven |
| `884B50` | racer info by id: `mgr + id*0x20`, double-buffered `+0x160/+0x168`, index `+0x170`; fallback `mgr+0xF8[id]` | proven |
| `16DEF4` | kart driver creation from the racer info: body class from `+0xD40`, character size table from `+0xD4C` (0x1D, 0x34 special) | proven |
| `89FC4C` | racer info for a kart: kart → player (`86E8E4`: `PlayerMgr+0x1CC[k]`), player `+0x230` id → `884B50` | proven |
| `8ACE28` | `PlayerMgr` = `sys+0x800` | proven |

## The 3-player layout's 4th cell (fillRace 7E76B8, 2026-10-27)

`fillRace` computes the view count from the human count (1 -> 1 view, 2 -> 2, 3 or 4 -> 4 views, split mode 2)
and fills one view entry (0x18 bytes at config+0x38 + i*0x18; +0x08 kind, +0x0C camera variant, +0x10
player, +0x14 target) per human racer view; the remaining entries up to the view count are filled by the
second loop: **kind 1 (racer view), camera variant 2** (or 1 in some modes), player index = min(i, human
count), i.e. an ordinary racer-view entry with a different camera variant, drawn by the same four render
slots. There is no spare 3D layer for it: the 3-player cinematic view uses the 4th slot a 4th player
would use. So with 5-8 players (all four slots busy) a leader / cinematic camera in the spare cell would be a
fifth picture and has to time-share a slot (costing a player's update rate); black is the free choice.
`7E7AF8` maps view entries to render slots (config+0xB0[slot] = entry index) and sets the per-slot flag
bits at +0xC0.

## Race HUD (hud58, 2026-10-27)

| offset | what | status |
|---|---|---|
| `406870` | `RaceScene::setupUi(scene)` (vtable `1266010`): Race page 0x69 (or 0x75), then per view entry RaceView 0x65+v / RaceViewFront 0x6A+v: registry factory + owner, `openPage` | proven (code) |
| `8BCC5C` | page registry: `+8 + id*8` factory, `+0x448 + id*8` owner scene, ids 0..0x87 | proven (code) |
| `8B3CB0` | `openPage(scene, &id, layer)` → `726330(uiMgr, scene+0x10, id, layer, 0, 0)`; widens scene `+0x20` / `+0x24` (min / max opened id) | proven (code) |
| `726330` | creates the page through the registry, `page->init` (vtable +0x48, `7240D8`: +0xA0 id, +0xDC layer, loads `<layout>.bflyt`), `mgr+0x30[id] = page` | proven (code) |
| `8BDC8C` | UI manager: +0x28/+0x30 pages by id, +0x38/+0x40 draw layer per id (0xFF = none) | proven (code), draw use inferred |
| `724464` / `724484` | page show / hide (vtable +0x28 / +0x30): pending state +0xDD, draw table entry = +0xDC / 0xFF | proven (code) |
| `40B498` | RaceView factory: `new(0x258)`, ctor `5479DC` (vtable `1289240`) | proven |
| `547D20` | RaceView onCreate (vtable +0x248): kind +0xE8 - 0x65 = view, view object = Race page list[`86EB84`(view)], parts via `547F78` | proven (code) |
| `547F78` | RaceView parts: `L_ItemBox_00` (`51035C`, kart at +0xC0), `L_Rank_00` (`50E824`, +0x1D0), `L_LapCoin_00`, alarms (+0xB4), all from view object +0xF4; part pointers stored back in the object | proven (code) |
| `5326DC` | Race page view list: 5 × `54FCC4(new(0x118), v, viewConfig+0x38+v*0x18, page)` into +0x350 (cap 5, inline +0x360) | proven (code) |
| `54FCC4` | race view object: +0xF4 kart (entry +0x14), +0xF8 player (+0x10), +0x100 slot (+4), kart objects at +0x18 / +0x20, a Win/FinishLogo 2D layout | proven (code) |
| `5355D8` | Race page event to a kart: every view object with +0xF4 == kart (and +0x110 set) | proven (code) |
| `86EB84` | `viewSlot(view)` = view config +0xB0[view] | proven |

## Rendering / UI (leads for M4–M6)

Race mode `settings+0x1FA8` (menus write 1 single, 2 two players, 3 three/four
players; 4–7 other session types) has predicates `isMode1..7` at
`7C6D8..7CA44` and `3FE6EC..3FE7F0`, `4070EC..407274`, plus ~30 more readers
(`495C78`, `49EB4C`, `4A0D50..4A1988`, `4B1098`, `4B134C`, `4B8718`, `4B8AFC`,
`4C124C`, `4CBB64..4CE008`, `4E6020..4E8FDC`, `4FA520`, `4FA700`, `51DE98`).
The view layout is chosen from this mode and the local player count.

Camera leads (static, unconfirmed): `CameraEngine` (`C7A88`, `7B2E48`),
`CameraHeight` (`7E2F30`), `camera_velocity_map` (`70C084`), `cCamWorld` /
`cViewport` shader params (`67C794`, `67DD08`), `RecorderKartCamera` (replay
recorder, `3B0260`). `ReplayCamera` / `IntroCamera` / `SplitWidth` near
`800D0C` / `80AFFC` are course-data object types, not render setup.


- UI layer enum (string table at `rodata`): `RaceView0..3`, `RaceViewFront0..3`,
  `CharaS/CharaM2/CharaM4`, `PartsS/PartsM2/PartsM4`, `CharaList0..3`.
- Race HUD layouts: `rc_RaceView_1P_00`, `rc_RaceView_2P_Ml`, `rc_RaceView_4P_Ml`,
  `rc_RaceView_Front_*`, `rc_RaceView_Cmn_00`.
- Strings `SplitWidth`, `Scope_1P`, `Scope_2P`, `cViewport`, `cInvViewport`.
- NVN imports `nvnCommandBufferSetViewport(s)`, `nvnCommandBufferSetViewportSwizzles`.
- Message text comes from `LayoutMsg/%s.msbt` per layout and `UI/%s/message.sarc`.

## The frame loop and its time steps (realspeed, 2026-12-23)

- One thread, one logic step per picture: `procFrame` (A8475C) = tasks (60436C), draw (A8482C), calc (`procCalc`, A84AF4), reset (6243B4), wait for the
  screen (A84D44; +0xA0 = pictures per present), A84F30. Nothing measures time: fewer pictures = a slower game.
- Calc walks a tree of `sead::MethodTreeNode` (6020DC; root = framework[+0x40] + 0x48, lock at root+0x78). Node: child link +0x28 (node at link+0x20), next
  +0x30, delegate +0x58 (object +0x60, function +0x68, adjust +0x70, bit 0 = virtual), pause bits +0x84. Order: scene switch (7E4BA4), render engine (3C4858), gsys
  preCalc_ (7034F8); managers (controllers 6192A4, sound); the scene (race, karts, items, cameras); 3DF4C4, 3FEBA8 (menus), syncCameras (3C4918), calcFrame (703A90).
- `SystemTask::calcFrame` runs the game's own jobs in 12 stages (seen: menus 1, race 0, sound 2 and 8): callback object at task+0x598 (`3DE50C(obj, stage, &queue)`): "UIEngineWrapper::calcUI" (all
  menu and HUD updates, 8B1074), "GameEffectDirector::calcImpl", "Sound and Recorder". They are logic and belong to every step.
- The scene switch (7E5050, state +0x238 / +0x240) goes one step per picture *drawn*. Steps without a picture during it: the race never loads.
- Time steps in calcFrame: models SystemTask+0x5C0 (f32 1.0, times each scene's rate in 6AB60C); particles, one f32 per effect group (64) at `**(main+0x12FBE58)`
  +0xC258, all of them overridden by the f32 at main+0x12BA92C unless negative.

## The order of the draw commands (spread58, 2026-12-24)

- Every step of every layer is recorded into a command list of its own, on whichever core runs the job: 684FA4 begins one with a sort key, 6838EC files it with
  the renderer (+0xFC8), 684590 sorts by the key (record +0x160), 6845F8 submits in that order. So **the key decides what is painted over what, not the core or time**.
- Key = 0xFFFF + layer id * 0x102 + step; 0 = begin, 0x201FF = end. Ids: 0 3D Back, 1 2D Back, 2 3D Main|Sub0, 3-5 3D Sub1-3, 6-9 2D Sub0-3, 10 2D Main (HUD), 11 3D Extra,
  12 2D Front, 13 2D Overlay, 14-17 ours (players 5-8). Ours sorted behind the HUD; `spread58` gives them keys right after 3D Sub3.

## Sound effects by name (wind58, 2026-12-24)

- `78C92C(user, asset, handle)` starts one (xlink2): name = u32 at *(asset+8) in the name table (12FA2E8 / 12FA2E0); handle = {event, id}, running while event +0x20 == id.
  Volume (as A28B8 sets it): event +0x98 |= 1, f32 +0x9C, +0x9A |= 1. One user per kart.
- `7859F0` holds one: starts it once and keeps it while called each step; if it is over, it starts it again. Karts 5-8 and CPU karts are refused their own loops this way.
- The slipstream's noise is `SE_KT_SLIP_STREAM_DASH` (shelf up to 16.8 kHz). The kart sound's own copy (AF53C) never plays: its test is y < y - 200.

## Version detection

- Telemetry writer `385438` hard-codes `"RomType": "Switch"`.
- No new SDK imports v21 → v23 (only `nn::friends` overloads now take a `Uid`).
  No `svc` in `main`. `sdk`/`subsdk0` identical to v21 (NintendoSDK 4.4.0).
