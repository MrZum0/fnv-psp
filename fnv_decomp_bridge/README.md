# `fnv_decomp` Hybrid Integration Bridge

This directory defines the clean seam between **`momusdigital/fnv_decomp`** (https://github.com/momusdigital/fnv_decomp) and the new Sony PSP-2000/3000 engine in [`psp_engine/`](../psp_engine/).

## Why a Hybrid Boundary?
`fnv_decomp` targets **PC Steam Fallout: New Vegas 1.4.0.525** (x86 Win32, MSVC 2008 SP1, Direct3D 9, Havok, Gamebryo). Those platform and rendering layers cannot run directly on the PSP's 333 MHz MIPS Allegrex CPU, 64 MB RAM, and 2 MB VRAM.

Therefore:
- **New PSP Engine (`psp_engine/`)** owns rendering (PSP GU), memory pools, streaming I/O, audio, third-person-only camera, R=Fire / L=VATS controls, and 480×272 HUD.
- **Game Logic Bridge (`fnv_decomp_bridge.h`)** isolates portable gameplay formulas and state machines (V.A.T.S. hit chance, AP costs, DT/DR mitigation, S.P.E.C.I.A.L., quests, factions, inventory).

## Linking Upstream `fnv_decomp`
Run:
```bash
./scripts/sync_fnv_decomp.sh /path/to/fnv_decomp
```
The script verifies the checkout exists and prints a portability inventory of candidate logic units (`Actor`, `Combat`, `VATS`, `Quest`, `TESForm`, `Inventory`). In the initial scaffold, `psp_engine/src/engine_logic_bridge.c` supplies clean, MIPS-safe implementations of the core combat/V.A.T.S./DT-DR formulas so `EBOOT.PBP` compiles and runs standalone today.

## Status Matrix (`v0.3.0`)
| Subsystem | Current Status | Notes |
|---|---|---|
| Core V.A.T.S. / AP / Hit-Chance / 3D Lock | Working (v0.3) | 3D-projected brackets, cover LOS raycasts, queued AP |
| DT / DR / Body-Part Damage | Working (portable C) | Matches New Vegas DT-floor behavior (20% min) |
| Inventory / Carry Weight / Stimpak / Level-Up | Working (portable C) | `150 + 10*STR`, Medicine-scaled Stimpak, weapon swap |
| Story / Dialogue / Skill Checks (`dialogue.pdlg`) | Working (v0.3) | Parses `DIAL`/`INFO`/`CTDA`/`QUST` `CNAM`+`NNAM`, interactive box |
| FormID → Asset Map (`world_assets.pmap`) | Working (v0.3) | Links `STAT`/`NPC_`/`WEAP` FormIDs to `.pmdl` paths |
| Cell Placements (`cell_refs.pref`) & Fast Travel | Working (v0.3) | 4-tab Pip-Boy `MAP` switches worldspace & atmosphere |
| Embedded NIF Textures + 16-Slot LRU VRAM Cache | Working (v0.3) | Reads `textures\...\*.dds` inside NIF; binds on `.pmdl` draw |
| `.kf`/`.nif` → `.panm` Animation Baker & Player | Working (v0.3) | Baked 6-bone keyframe clips + procedural fallbacks |
| Havok Replacement v1 | Working (v0.2) | Capsule/AABB sliding collision, jump gravity, ray-AABB LOS |
| Full Retail Multi-Mesh Cell Instantiation | Next (`v0.4.0`) | Populate every `cell_refs.pref` ref per loaded cell |
| GECK Script VM & Voice/Radio Audio Streaming | Planned | Clean-room MIPS bytecode interpreter + MP3/AT3 ring buffer |
