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

## Status Matrix (`v0.15.0`)
| Subsystem | Current Status | Notes |
|---|---|---|
| Pinned 256-Slot VRAM/RAM Texture Pool, Strict Model/Texture Filters & Full Surface Texturing (`engine_gfx.c`, `engine_assets.c`, `pipeline_main.c`) | Working (v0.15.0) | Pins all 17 core surface/NPC slots in EDRAM + 16-byte-aligned 64 MB Main RAM overflow (zero LRU overwrites!) + 96-char tags; filters Vault/cabinet/card-bush/ammo-box mis-matches; rejects tapered cone NPCs via `chest_x`; auto-aligns firearm barrels along `-Z`; textures porches, railings, trims, shutters, water towers, crates & horizon mega-landmarks |
| 2.4km 32-Hub Mojave, 24h Day/Night, Wait Menu, RAM+Save v7 World Memory & Overhauled 3rd-Person Camera (`world_stream.rs`, `engine_world.c`, `engine_save.c`) | Working (v0.15.0) | 2,400m × 2,400m continuous Mojave with 32 hubs (+Goodsprings Cemetery, Primm Pass, Gibson Scrap Yard, 188 Trading Post) & 35 highway corridors; dynamic 6-phase 24h sky/sun/moon/stars + Pip-Boy Flashlight (`GU_LIGHT1`) + 1–24h Wait menu; deterministic FNV-1a `WorldMemory` (permanent named kills, 72h generic respawn, looted crates & unlocked safes/terminals juggled across RAM & Save v7); overhauled right-shoulder 3rd-person camera (360° walk facing, aim-lock on fire, raycast wall pull-in, spring damping) & tighter atmospheric fog (`28–82m`) |
|---|---|---|
| Rigging, Sizing, Lossless Retail Models & Original Radio MP3s (`nif_tool.c`, `profile_tool.c`, `engine_anim.c`, `engine_assets.c`, `engine_audio.c`) | Working (v0.14.0) | Measured `arm_drop_rad` eliminates waist-crossed arm wings; calf-preserving sanitizer + torso width clamp fixes proportions; lossless NIF pass-through (`<=2,800` verts) binds retail weapons/flora/furniture/buildings; native 44.1 kHz stereo retail MP3 fast-copy (up to 320 kbps, even without `ffmpeg`, skipping `*_mono` duplicates) + official PSPSDK `sceMp3` + Black Mountain Radio (4 stations + Skip Track) |
| All 8 Companions, 8-Slice Wheel, Casinos, Caravan & 26 Quests (`engine_companions.c`, `engine_casino.c`, `engine_quest.c`) | Working (v0.14.0) | Boone, ED-E, Veronica, Cass, Arcade, Raul, Lily & Rex (1+1 party slots, active perks, AI & loyalty quests); playable Blackjack, Roulette, Slots & 3-Lane Caravan; 26 total quests incl. 14 flagship side quests & Vaults 3/11/19/22/34; Save v6 |
| PSP 333 MHz Media Engine Audio & Cutscenes (`engine_audio.c`, `engine_media.c`) | Working (v0.13.5+) | Hardware `sceMp3` 44.1 kHz MPEG-1 decode for 4 Radio stations, Inon Zur Ambient & retail NPC Voice Acting (auto-ducking!) + RAM-cached retail PCM WAV SFX + pure-integer LUT mixer (0 libm calls, locked 30 FPS!) + `sceMpeg` hardware cutscene decoder |
| VFPU `NiSkinInstance` Skinning, `.kf` State Machine & 4-Layer Mesh Fixes | Working (v0.13.5) | Real `NiSkinData` 8-bone export (`nif_tool.c`) + Allegrex VFPU `lv.q`/`vtfm4.q` 2-bone LBS skinning + Layer 4 impossible-edge pruner + wrist-locked Pip-Boy 3000 + multi-clip `.panm` cross-fade state machine |
| Multi-Material Retail `.pmdl` Buildings & Live 4-Layer `LAND` Terrain | Working (v0.13.5) | Per-submesh `BSShaderTextureSet` diffuse extraction (`FNVPSP_PMDL_FLAG_MULTIMAT`) + live bilinear `mojave_land.plnd` elevation blending + 4-layer Mojave terrain splatting (Sand, Scrub Dirt, Canyon Rock, Asphalt Highway) |
|---|---|---|
| 3-Layer Character Sanitizer & Rig Polish | Working (v0.13) | DSU connected-component pruning + Gamebryo ground-plane clip + 64-bin Y-density floor cut + index compaction (`engine_assets.c` + `nif_tool.c`) removes 100% of below-foot shards + flush hair/head/Pip-Boy/weapon grip |
| Core RPG Depth & Minigames (`engine_minigames.c`) | Working (v0.13) | Doc Mitchell 3-page CharGen (40-pt S.P.E.C.I.A.L., 3 Tags, 8 Traits), Lockpicking, RobCo Terminal Hacking (hex/likeness/brackets), Campfire/Workbench/Reloading crafting, 3-Slot Weapon Mods, Thrown Explosives & Melee/Unarmed V.A.T.S., Crime/Karma/Pickpocketing ("Shady Sands Shuffle") & Faction Disguises; Save v5 |
| `NiNode` Transform Baking, Zero T-Posing, High-Detail Env & Subtle Fog | Working (v0.12) | Real `NiNode` scene-graph transforms & `MeatCap`/`Gore` filtering, outlier shard clipping, `+74°/-72°` Rust de-T-pose, 6 distinct NPC outfits, gabled buildings/ribbed cacti/sculpted landmarks, subtle fog (`52m–250m`), outer desert skirt & 32-seg seamless sky dome |
| 12-Quest Multi-Objective Branching System, ESM `LAND`, `.bik` & Radio | Working (v0.12) | Split-pane Pip-Boy DATA checklist (`[X]`/`[ ]`/`[-]`/`(OPT)`), true FNV branches (*Run Goodsprings Run*, *NCR Primm*, *ARCHIMEDES II*, *Come Fly With Me*), `mojave_land.plnd` heightmaps, `.bik`→`480×272` MP4 transcoding & streamed Radio New Vegas / Mojave Music Radio |
| `no_std` Rust PSP Core (`psp_rust_core` → `mipsel-sony-psp`) | Working (v0.11) | Real compiled Rust MIPS2 core (inspired by `nv-rs` & `rust-psp`), build-time audited (`prepare_rust_psp_obj.py`) & linked into `EBOOT.PBP` via EABI32↔O32 trampoline (`rust_o32_trampoline.S`) for batch culling, 1-call `44×44` terrain grid, `.pmdl` limb skinning, O(1) sector planning & FNV ballistics |
| Vast `1,400m × 1,400m` 28-Hub Mojave & Skyline Horizon LODs | Working (v0.11) | `ReSA-PSP-DX` multi-ring streaming (Primary + 2 neighbors + in-between highway ruins + 480m mega-landmarks: Lucky 38, HELIOS, Dinky, Hoover Dam, Black Mountain) + 12 new frontier hubs |
| Graphics Presets, Live Perf Monitor & Live Ammo Subtypes | Working (v0.11) | `LOW/BALANCED/HIGH/HORIZON` presets, `[L+R+SELECT]` Perf Monitor (`CPU ms`, Sector, Culled %, VRAM KB) & full-mag Reload `STD/HP/AP/OC/MC` ammo swapping |
| Opening Intro Cutscene (`MODE_INTRO`) & 4-Slot Saves (v3) | Working (v0.10) | 2.35:1 widescreen 3D Benny cemetery ambush + `AUTOSAVE` & `SLOT 1..3` with auto-save hooks |
| Fixed Visible Courier 6, High-Res Diffuse Alpha Fix & 8 FNV Armors | Working (v0.10) | Disabled 3D alpha-blend (`GU_TCC_RGB`), forced opaque alpha=255 on non-UI diffuse DDS (doubling CLUT8 RGB fidelity), `256px` char textures, `128×128` fallbacks, 8 FNV Armors + 5 Headgears + Pip-Boy 3000 wrist + 10 Weapons |
| 13 Original FNV Skills, Difficulty, Hardcore & 16-Hub Mojave | Working (v0.10) | All 13 FNV skills, Normal/Hard/Very Hard, Hardcore `H2O`/`FOD`, `2.0×` Sneak Crits, expanded `520m × 520m` Mojave w/ 6 new in-between hubs & dashed asphalt highways |
| Subtle Mojave Distance Fog, FOV Culling & Zero-Stutter Streaming | Working (v0.9+) | PSP `GU_FOG` (`18m–52m`) + `55m` far cull + 2D FOV cone culling + scrolling cached `2.5m` terrain (zero guard-band holes) + zero mid-walk disk I/O |
| 5 Enclosed Furnished Interiors, Authentic HUD & 8 Act I→II Quests | Working (v0.8+) | 4-walled rooms w/ ceilings/furniture (Doc Mitchell → Lucky 38 Mr. House vs. Yes Man), Mojave Amber HUD & Pip-Boy 3000 Vault-Boy limbs |
| Retail FNV `user_ver==11` NIF, ESM `MODL`, CLUT8 & Win/Linux/macOS Builders | Working (v0.6+) | `O(log N)` disk streaming, 15× faster batched audio, Folder/ISO/CSO/ZSO exporter & 4-page PDF Controls Guide |
| Refined 1:1 Retail Parity Roadmap (`v0.15.0` → `v1.0.0`) | Documented | Complete 1:1 parity scorecard & engineering roadmap in [`docs/ROADMAP.md`](../docs/ROADMAP.md) |
