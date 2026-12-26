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

## Status Matrix (`v0.4.0`)
| Subsystem | Current Status | Notes |
|---|---|---|
| Core V.A.T.S. / AP / Hit-Chance / 3D Lock | Working (v0.4) | 3D-projected brackets, cover LOS raycasts, queued AP, Action Boy / Commando / Bloody Mess perks |
| DT / DR / Body-Part Damage & Limbs / RAD | Working (v0.4) | 20% DT-floor mitigation, 6-limb CND + crippling, RAD accumulation, Stimpak / RadAway / Doctor's Bag |
| Factions, Perks, Level-Up & Barter Economy | Working (v0.4) | 6 FNV factions (Fame/Infamy titles), 8 perks, `10 + INT/2` skill points, Barter buy/sell pricing, weapon CND + Repair |
| Inventory, Carry Weight & Real Ammo Pools | Working (v0.4) | `150 + 10*STR`, Medicine-scaled Stimpak, ammo-pool reloads (`9mm`, `5.56mm`, `20ga`) |
| Story / Dialogue / Skill Checks (`dialogue.pdlg`) | Working (v0.4) | Parses `DIAL`/`INFO`/`CTDA`/`QUST` `CNAM`+`NNAM`, Chet/Trudy barter & Doc Mitchell healing hooks |
| FormID → Asset Map (`world_assets.pmap`) | Working (v0.4) | Links `STAT`/`DOOR`/`NPC_`/`WEAP` FormIDs to `.pmdl` paths |
| Multi-Mesh `cell_refs.pref` & Interiors (`XTEL`) | Working (v0.4) | Up to 64 props & 24 `.pmdl` models per cell, Goodsprings ↔ Prospector Saloon interior transitions, 5-tab Pip-Boy |
| Active Enemy Combat AI & Memory Stick Saves | Working (v0.4) | Enemy red-tracer fire with cover LOS & player hurt flash; persistent `slot0.fnvsav` Save/Load + Continue |
| Embedded NIF Textures + 16-Slot LRU VRAM Cache | Working (v0.3+) | Reads `textures\...\*.dds` inside NIF; binds on `.pmdl` draw |
| Real `.kf` `NiTransformData` → `.panm` Baker | Working (v0.4) | Decodes Gamebryo NIF v20.2.0.7 quaternion + translation tracks (`flags \|= 2`) with procedural fallback |
| PSP Stereo Audio Mixer (`pspaudio`) | Working (v0.4) | 44.1 kHz stereo thread (`sceAudioChReserve`) + 6-voice SFX synthesizer |
| Havok Replacement v1 | Working (v0.2+) | Capsule/AABB sliding collision, jump gravity, ray-AABB LOS |
| GECK Script VM & Full MP3/AT3 Radio Streaming | Planned (`v0.5.0`) | Clean-room MIPS bytecode interpreter + Memory Stick streaming radio & voice playback |
