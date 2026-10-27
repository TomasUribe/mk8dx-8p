# MK8DX 8-player split screen on Switch 1: findings (2026-10-26)

**Verdict: an exefs patch can't unlock it.** The Switch 1 executable doesn't contain
8-player split screen behind a check. The feature lives in a separate
Switch 2 build of the game that Switch 1 never receives and couldn't run.
That's why this project is a code mod that has to build the missing parts
(see [ROADMAP.md](ROADMAP.md)), not a patch.

## What was analysed

| file | update version | `main` build id |
|---|---|---|
| `...[0100152000022800][v1507328] (4.52 GB).nsz` | v23 (new update: CameraPlay, GameChat) | `158C0C7399AABD7BF83795C2EF3484C7` |
| `backup-from-console-2026-10-26/...[v1376256][Update].nsp` | v21 (previous) | `FE941ED5BA14BE5D505698DA1BBF4FE7` |

`sdk` (`BA520906...`) and `subsdk0` (`D9DE423E...`) are byte-identical in both.
Both are NintendoSDK 4.4.0 (2017).

## Evidence (v23 addresses are memory offsets in the decompressed `main`)

1. **The ROM type is hard-coded.** The telemetry writer at `0x385438` writes the
   constant `"RomType": "Switch"` (strings `0xEE4096` / `0xEE409E`). The v21 build
   has no such field. Tagging the ROM type only makes sense if a second build
   (Switch 2) reports something else. *Proven (constant in code).*
2. **No way to detect a Switch 2.** v23 adds no new SDK imports (only four
   `nn::friends` overloads changed to take a `Uid`), and `main` contains no
   `svc` instructions. The SDK modules are unchanged. The Switch 1 binary has
   no API it could use to ask "am I on a Switch 2". *Proven.*
3. **Only 4 race views exist.** The UI layer enum has `RaceView0..3` /
   `RaceViewFront0..3` and character select `CharaS / CharaM2 / CharaM4`, the same as v21.
   The race HUD layouts are `rc_RaceView_1P_00`, `_2P_Ml`, `_4P_Ml` only (3P reuses
   4P). There's no 8P HUD, no 8-view layer and no 8P character select. *Proven (string tables).*
4. **Session names stop at 4.** The title-select logger (`0x4DA308..`) knows `Single`,
   `Multi-2players`, `Multi-3players` and `Multi-4players`, and nothing for 5–8. *Proven.*
5. **The new 5–8 buttons do exist in the menu.** In the title-select handler
   (`0x4D92E8`), button ids `0x14..0x1A` all go to `0x4D9774`, which computes
   `players = id - 0x12` (2..8). The new check at `0x4D9894` (`cmp w21,#4; b.gt`)
   skips the normal multiplayer setup for more than 4 players. The count is stored at
   `[raceSettings+0x1FA4]`. So the menu was shared with the Switch 2 build, and
   the Switch 1 build refuses 5–8 (the "Switch 2 only" message). *Measured (disassembly);
   the exact call that shows the message wasn't pinned down.*

## Why "overclock + lower resolution" doesn't get around it

Nothing exists to unlock: rendering more than 4 viewports, the 8P HUD,
8P character select and 8-player controller pairing aren't in this program.
Adding them means writing that code (plus new layout files) into the game by hand.
Even then, Switch 1 already drops to 30 fps at 4P, and doubling the views roughly
doubles CPU/draw cost.

## Tools (in `tools/`)

- `nxextract.py <prod.keys> <nsp|nsz> <outdir>`: decrypts the program NCA's exefs
  from an NSP or NSZ (streams only the needed part of the NCZ), writes each NSO
  plus a decompressed memory image `<name>.bin`. Needs `cryptography`, `zstandard`.
- `nxre.py`: loads a `.bin` image, applies relocations, names PLT imports,
  finds string xrefs (ADRP+ADD/LDR), BL xrefs and disassembles (capstone).
- `fdiff.py`: function-level diff of two builds (normalised instruction hashes).
- `rostrings.py`: printable strings from `.rodata` for diffing.

Offsets in this file are explained further in [RE-NOTES.md](RE-NOTES.md).
