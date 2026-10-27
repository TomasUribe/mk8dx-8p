# Status log (newest first)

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
