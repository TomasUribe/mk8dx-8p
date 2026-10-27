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

Readers of `[settings+0x1FA4]` (local player count), each a candidate for M3/M4:
`4443D4 4922DC 49235C 492698 492718 4B16F8 4B734C 4B7778 4B80A0 4B96AC 4B972C 4BA824 4BA9F4 4BAD7C 4BB924 4C0978 4C17BC 4C3754 4D4000 4DC388 4DC978 4DF3F0 4FB6C8 4FC62C 4FCF40 4FD358 53E480`.
Writers: `4D6B78 4D853C 4D99A8 4D9B70 4D9CCC 4D9E28 4D9F90 4DA0F8 4FA678 4FA774 4FA7F8 4FA810`.

## Rendering / UI (leads for M4–M6)

- UI layer enum (string table at `rodata`): `RaceView0..3`, `RaceViewFront0..3`,
  `CharaS/CharaM2/CharaM4`, `PartsS/PartsM2/PartsM4`, `CharaList0..3`.
- Race HUD layouts: `rc_RaceView_1P_00`, `rc_RaceView_2P_Ml`, `rc_RaceView_4P_Ml`,
  `rc_RaceView_Front_*`, `rc_RaceView_Cmn_00`.
- Strings `SplitWidth`, `Scope_1P`, `Scope_2P`, `cViewport`, `cInvViewport`.
- NVN imports `nvnCommandBufferSetViewport(s)`, `nvnCommandBufferSetViewportSwizzles`.
- Message text comes from `LayoutMsg/%s.msbt` per layout and `UI/%s/message.sarc`.

## Version detection

- Telemetry writer `385438` hard-codes `"RomType": "Switch"`.
- No new SDK imports v21 → v23 (only `nn::friends` overloads now take a `Uid`).
  No `svc` in `main`. `sdk`/`subsdk0` identical to v21 (NintendoSDK 4.4.0).
