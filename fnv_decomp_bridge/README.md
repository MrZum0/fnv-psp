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

## Status Matrix (`v0.7.0`)
| Subsystem | Current Status | Notes |
|---|---|---|
| Retail FNV `user_ver==11` NIF + ESM `MODL` + On-Disk Streaming | Working (v0.7) | Fixed Skyrim-only `material_crc` over-read & `"meshes/"` ESM prefix; lowercase `disc0:/` paths; `O(log N)` disk binary search across all 200k+ cell refs & 15k+ `pmap` entries + `model_catalog.txt` binding |
| Seamless Walkable Open-World Mojave Wasteland | Working (v0.7) | Continuous `350m × 350m` rolling desert terrain, paved I-15/US-95 highways, distant skyline landmarks (Lucky 38, Dinky, Bison Steve, Helios One), seamless hub/roadside streaming & live Pip-Boy Map tracking |
| 10×–25× Faster Cross-Platform Batched Audio Optimizer | Working (v0.7) | Pure-C MPEG header MP3 fast-copy (0 spawns) + 16-file batched `ffmpeg` (`-compression_level 7`, up to 16 workers, Win32 & POSIX) |
| Cross-Platform Desktop Builders (macOS + Windows + Linux) | Working (v0.7) | Apple Silicon SwiftUI app + cross-platform `tkinter` desktop GUI + pure-Python LZ4 `.zso` fallback + GitHub Actions Windows/Linux CI |
| PSP Hardware CLUT8 (`GU_PSM_T8`), Mipmaps & Lighting | Working (v0.6+) | 24-slot LRU EDRAM cache, Median-Cut 256-color palettes (50% VRAM savings), 3-level `GU_LINEAR_MIPMAP_LINEAR`, Mitchell-Netravali sharpening, Bayer dithering & `GU_LIGHT0` Mojave sun |
| Illustrated 4-Page PDF Controls Guide | Working (v0.6+) | `docs/FNV_PSP_Controls_Guide.pdf` embedded in macOS/Windows/Linux packages and Releases |
| Act I Main Storyline & Classic Mojave Side Quests | Working (v0.5+) | *Ain't That a Kick in the Head* → *They Went That-a-Way* → Benny / Platinum Chip + *Ghost Town Gunfight*, *My Kind of Town*, *Boulder City Showdown* |
| Multi-Format PSP Exporter (Folder / ISO / CSO / ZSO) | Working (v0.5+) | `psp_image_export.py` (UMD ISO-9660, CISO zlib, ZISO LZ4) + `disc0:/` & `ms0:/` asset/save support |
| Core V.A.T.S., DT/DR, Limbs/RAD, Factions, Perks, Barter & Saves | Working (v0.4+) | 3D-projected V.A.T.S., cover LOS, 7 factions, 8 perks, Level-Up, Barter, `pspaudio` stereo SFX & UMD-safe `ms0:/` `FSAV` v2 saves |
| Real `.kf` `NiTransformData` → `.panm` Baker & Havok v1 | Working (v0.4+) | Quaternion + translation tracks (`flags \|= 2`), capsule/AABB sliding, terrain-height walking & ray-AABB LOS |
| Skeletal Skinning (`NiSkinInstance`), GECK VM & MP3 Radio | Planned (`v0.8.0`) | Multi-bone hardware skinning, MIPS bytecode interpreter & Memory Stick streaming radio/voice playback |
