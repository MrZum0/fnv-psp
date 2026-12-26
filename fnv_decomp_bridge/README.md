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

## Status Matrix (`v0.6.0`)
| Subsystem | Current Status | Notes |
|---|---|---|
| Original Character `.pmdl` Models & Diffuse Textures | Working (v0.6) | Binds extracted character/armor/creature `.pmdl` meshes onto Courier 6 & Mojave NPCs + textured building facades |
| PSP Hardware CLUT8 (`GU_PSM_T8`), Mipmaps & Lighting | Working (v0.6) | 24-slot LRU EDRAM cache, Median-Cut 256-color palettes (50% VRAM savings), 3-level `GU_LINEAR_MIPMAP_LINEAR`, Mitchell-Netravali sharpening, Bayer dithering & `GU_LIGHT0` Mojave sun |
| Illustrated 4-Page PDF Controls Guide | Working (v0.6) | `docs/FNV_PSP_Controls_Guide.pdf` embedded in `.app`, `.dmg`, and Releases |
| Act I Mojave Map (10 Zones + 4 Interiors) & 2D Map UI | Working (v0.5+) | Doc Mitchell's House, Goodsprings, Prospector Saloon, Primm (Bison Steve + Vikki & Vance), Novac (Dinky T-Rex), Boulder City, New Vegas Strip (Lucky 38 + The Tops) + 5 DLC zones |
| Act I Main Storyline & Classic Mojave Side Quests | Working (v0.5+) | *Ain't That a Kick in the Head* → *They Went That-a-Way* → Benny / Platinum Chip + *Ghost Town Gunfight*, *My Kind of Town*, *Boulder City Showdown* |
| Multi-Format PSP Exporter (Folder / ISO / CSO / ZSO) | Working (v0.5+) | `psp_image_export.py` (UMD ISO-9660, CISO zlib, ZISO LZ4) + `disc0:/` & `ms0:/` asset/save support |
| Core V.A.T.S. / AP / Hit-Chance / 3D Lock | Working (v0.4+) | 3D-projected brackets, cover LOS raycasts, queued AP, Action Boy / Commando / Bloody Mess perks |
| DT / DR / Body-Part Damage & Limbs / RAD | Working (v0.4+) | 20% DT-floor mitigation, 6-limb CND + crippling, RAD accumulation, Stimpak / Sunset Sarsaparilla / RadAway / Doctor's Bag |
| Factions (7), Perks (8), Level-Up & Vendor Barter | Working (v0.5+) | Fame/Infamy titles (incl. Great Khans), `10 + INT/2` skill points, Cliff Briscoe (*That Gun*) & Vendortron (*Cowboy Repeater*) |
| Story / Dialogue / Skill Checks (`dialogue.pdlg`) | Working (v0.5+) | 18+ iconic Mojave NPCs with branching skill checks & combat triggers + real ESM `DIAL`/`INFO`/`CTDA` injection |
| FormID → Asset Map (`world_assets.pmap`) & `XTEL` Doors | Working (v0.4+) | Links `STAT`/`DOOR`/`NPC_`/`CREA`/`ARMO`/`WEAP` FormIDs to `.pmdl` paths and `cell_refs.pref` placements |
| Active Enemy Combat AI & UMD-Safe Saves (`FSAV` v2) | Working (v0.5+) | Enemy red-tracer fire with cover LOS; persistent `ms0:/PSP/SAVEDATA/FNVPSP000/slot0.fnvsav` restores zone, interior & story state |
| Real `.kf` `NiTransformData` → `.panm` Baker | Working (v0.4+) | Decodes Gamebryo NIF v20.2.0.7 quaternion + translation tracks (`flags \|= 2`) with procedural fallback |
| PSP Stereo Audio Mixer (`pspaudio`) | Working (v0.4+) | 44.1 kHz stereo thread (`sceAudioChReserve`) + 6-voice SFX synthesizer |
| Havok Replacement v1 | Working (v0.2+) | Capsule/AABB sliding collision, jump gravity, ray-AABB LOS |
| Skeletal Skinning (`NiSkinInstance`), GECK VM & MP3 Radio | Planned (`v0.7.0`) | Multi-bone hardware skinning, MIPS bytecode interpreter & Memory Stick streaming radio/voice playback |
