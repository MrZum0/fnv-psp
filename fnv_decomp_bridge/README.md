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

## Status Matrix (`v0.9.0`)
| Subsystem | Current Status | Notes |
|---|---|---|
| Subtle Mojave Distance Fog, FOV Culling & Zero-Stutter Streaming | Working (v0.9) | PSP `GU_FOG` (`18m–52m`) + `55m` far cull + 2D FOV cone culling + scrolling cached `2.5m` terrain (zero guard-band holes) + zero mid-walk disk I/O |
| Color-Verified Multi-Surface Interior & Exterior Textures | Working (v0.9) | Decoded RGBA luminance/warmth filtering for `GROUND`/`WOOD`/`PLASTER`/`FLOOR`/`ROCK`/`METAL` + 8 swizzled 64×64 CLUT8 VRAM fallbacks (40 KB total) |
| Symmetric Full-Body Characters, Rounded Heads & Pre-Baked Idle | Working (v0.9) | Trimmed torso-mass & left/right symmetry validator, pre-baked `rest_verts` de-T-pose cache (0 CPU idle draw), rounded heads & monowheel Securitrons |
| 5 Enclosed Furnished Interiors & Western Mojave Visuals | Working (v0.8) | 4-walled rooms with ceilings, timber rafters, hanging lamps, sunlit windows, flush doors & multi-part furniture (Doc Mitchell, Saloon, Vikki & Vance, The Tops, Lucky 38) + Mojave sky dome, canyon mesas & warm desert sand |
| Authentic Fallout: New Vegas 480×272 HUD & Pip-Boy 3000 | Working (v0.8) | Unified Mojave Amber open corner brackets, 22-tick HP/AP meters, integrated bottom-left Compass, top-center Target HP bar, `[HIDDEN/CAUTION/DANGER]` & Vault-Boy limb screen |
| Act I → Act II Storyline (8 Quests + Lucky 38 Finale) | Working (v0.8) | Vigor Tester, Chet militia armor, Boone (`One for My Baby`), Fantastic (`That Lucky Old Sun`), Benny (`Platinum Chip`) & Lucky 38 (`Mr. House` vs. `Yes Man`) |
| Retail FNV `user_ver==11` NIF + ESM `MODL` + On-Disk Streaming | Working (v0.7+) | Fixed Skyrim-only `material_crc` over-read & `"meshes/"` ESM prefix; lowercase `disc0:/` paths; `O(log N)` disk binary search across 200k+ refs & 15k+ `pmap` entries |
| Seamless Walkable Open-World Mojave Wasteland | Working (v0.7+) | Continuous `350m × 350m` rolling desert terrain, paved I-15/US-95 highways, distant skyline landmarks & live Pip-Boy Map tracking |
| 15× Faster Cross-Platform Batched Audio & Win/Linux/macOS Builders | Working (v0.7+) | Pure-C MPEG header MP3 fast-copy (0 spawns) + 16-file batched `ffmpeg` (`-compression_level 7`, up to 16 workers) + macOS/Windows/Linux GUIs & pure-Python LZ4 `.zso` |
| PSP Hardware CLUT8 (`GU_PSM_T8`), Mipmaps, Lighting & PDF Guide | Working (v0.6+) | 24-slot LRU EDRAM cache, 256-color palettes, 3-level mipmaps, Mitchell-Netravali sharpening, `GU_LIGHT0` sun & 4-page PDF Controls Guide |
| Core V.A.T.S., DT/DR, Limbs/RAD, Factions, Perks, Barter & Saves | Working (v0.4+) | 3D-projected V.A.T.S., cover LOS, 7 factions, 8 perks, Level-Up, Barter, `pspaudio` stereo SFX & UMD-safe `ms0:/` `FSAV` v2 saves |
| Hardware `NiSkinInstance` Skinning, GECK VM & MP3 Radio | Planned (`v0.10.0`) | Multi-bone hardware skinning, MIPS bytecode interpreter & Memory Stick streaming radio/voice playback |
