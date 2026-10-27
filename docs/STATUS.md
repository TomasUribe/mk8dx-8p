# Status log (newest first)

## 2026-10-26: 0.1.1 deployed for run 2

Changes, each behind a flag (all on in the card's `config.txt`):
- `ctrlfix`: `GetFreeController` (`86A594`) replaced by the same logic over
  *every* controller object the manager holds, not just ids 0–3. Logs the
  manager's size, each controller's id and vtable, and every assignment.
- `share`: if no controller is free, share one (`player % n`) instead of
  returning NULL, so the run can show the next blocker.
- `crashlog`: hook `nn::os::detail::UserExceptionHandler`. On a crash, dump the
  kernel exception context (x0–x8, lr, sp, pc, esr, far) to `log.txt`, with
  `main+` offsets.

Questions for run 2: how many controller objects does the manager hold (4 or
more)? With player 5 placed, what's the next screen, and where does it fail?

## 2026-10-26: run 1 (0.1.0-m1): crash after picking 5 players

Setup: v23, emuMMC, flags `unlock split4 trace`. The game was launched twice;
both runs are identical. Evidence in `hardware-runs/20261026-221958/` (local).

What worked (**proven**, log):
- The module loads on this SDK 4.4.0 game, the SD log opens, all 9 sites match,
  and both patches apply ~37 s after boot (`MountRom("content")`).
- `title-select: decide button 0x17 (5 players)`. The Switch 2 dialog is gone.
- `race settings ...: local players = 5, split mode = 3`, then
  `PlayerMgr::setup(count=5, 1, 0)`, then nothing more.

The crash (**proven**, crash report + disassembly): `2168-0006`, user break
from the game's exception handler. Last game frame: return address
`main+869290`, in `PlayerMgr::setup`'s loop that activates slots 4..count-1.
- `Player::reset` (`8650E4`) tail-calls `Player::setState` (`864FCC`).
- For a player without a controller, that calls `GetFreeController(owner, 4)` (`86A594`).
- `GetFreeController` checks only controller ids 0–3. All four belong to
  players 0–3, so it returns NULL.
- `setState` passes NULL to the leaf `7CE99C`: `strb w8, [x0, #0x394]`, a fault.

The crash report alone doesn't name the faulting instruction (user break, not
data abort). The leaf-plus-tail-call chain explains the trace exactly
(**inferred**, high confidence). Run 2's crash logger will confirm.

## 2026-10-26: M1 built (0.1.0-m1), not yet run on hardware

Built: `subsdk9` + `main.npdm` (exlaunch, devkitPro Docker).

PC-side checks:
- All 9 code sites match v23; all 9 differ on v21, so the mod stays inert there
  (`tools/check_sites.py`). **proven**
- Every symbol the module imports is exported by the game's `sdk`/`rtld`.
  exlaunch's optional `g_LookupGlobalManualFunctionPointer` (not in SDK 4.4.0)
  was made weak. **proven**
- Generated `main.npdm` equals the game's (program id, services, thread info,
  kernel version, handle table, debug flags) apart from: all SVCs 0x00–0x7F,
  fs permissions all bits. **proven** (`tools/make_npdm.py --dump`)

Open questions for run 1:
- Does the module load and the SD log open on this SDK 4.4.0 game?
- With 5 players chosen: what does `ShowControllerSupport` get as min/max, and
  what comes after it? Where does the first failure happen?

Deployed to the test card 2026-10-26: `atmosphere/contents/0100152000022000/exefs/`
`{subsdk9 (66777 B), main.npdm (1484 B)}`, byte-identical to the build. Next: run 1
per [TESTING.md](TESTING.md).
