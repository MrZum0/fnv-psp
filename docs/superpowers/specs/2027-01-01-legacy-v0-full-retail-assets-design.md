# Fallout: New Vegas PSP (`v0.22.0`) — Legacy Engine Rollback + Full Retail Asset Parity Design

**Date:** 2027-01-01  
**Target Version:** `v0.22.0` (rolling `main` back to `legacy-v0` `14cfef1`, preserving `v2.0.0-alpha.1` on `archive-v2-alpha`)  
**Chosen Approach:** Approach 1 — Full Retail World, Character & UI Replacement Inside `legacy-v0`

---

## 1. Intent & Why

The user wants to revert the repository back to the `legacy-v0` codebase (the `v0.20`/`v0.21` hybrid engine with the full playable Mojave RPG loop, 32-hub open world, quests, branching dialogue, 6 radio stations + real DJs + ~65,000 voice lines, casinos/Caravan, 8 companions, V.A.T.S., Hardcore mode, and Save system) **and upgrade it so the entire game looks as close to retail *Fallout: New Vegas* as possible on PSP-2000/3000 hardware.**

Specifically, the user's goal is: *"I want the whole game to look exactly like Fallout: New Vegas."*

### Root Causes Identified in `legacy-v0` (`14cfef1`)
Recon of `legacy-v0` revealed two distinct classes of problems that this design resolves together:

1. **Why `v0.21.0`/`v0.21.1` black-screened on PSP/PPSSPP:**
   - `psp_engine/src/main.c` calls `me_init()` -> `me_unlock_4mb_edram()`, which invokes `pspSdkLoadStartModule("fnv_edram.prx", PSP_MEMORY_PARTITION_KERNEL)` directly from a `THREAD_ATTR_USER` app **before** `engine_gfx_init()`.
   - `psp_engine/src/psp_vfpu_math.h` (`fnv_vfpu_memcpy16` / trig helpers) and `psp_engine/src/engine_anim.c` (`anim_vfpu_skin_mesh`) clobber VFPU banks 0–2 (`S000`, `C000..C030`, `C100..C130`, `C200..C220`), which collide with `libpspgum_vfpu`'s active matrix stack registers.
   - `engine_gfx_init()` runs before displaying any initial frame, and `engine_resolve_and_load_assets()` runs synchronously before the first `sceGuSwapBuffers()`, leaving the screen black during long loads or early failures.

2. **Why `legacy-v0` looked procedural instead of retail *Fallout: New Vegas* despite extracting BSAs:**
   - **Interiors:** `engine_world.c:build_interior_room()` ignores retail ESM `CELL`/`REFR` geometry completely for Doc Mitchell's House, Prospector Saloon, Vikki & Vance, The Tops, and Lucky 38, drawing a hardcoded `16m x 15m` box (`draw_interior_room_shell`) with procedural furniture boxes (`style = 1..30`). Even `engine_enter_retail_interior()` caps at 24 refs, scrambles coordinates via `fmodf()`, has an inverted `assets_lookup_form_disk(...)` check (`0` means success, not truthy), and spawns every retail ref as a generic dining table (`style = 7`) without binding `am->model_path`.
   - **Exteriors:** `engine_assets.c:assets_populate_cell_from_pref()` caps retail statics at `extra_statics < 6`, pushes center-town statics onto a fake 20m ring, forces them to `2.6m x 2.4m x 2.6m` bounding boxes, tags them `kind = 2`, and leaves town buildings drawn by procedural box helpers (`draw_western_building`, `draw_strip_casino`, `draw_rock_formation`, `draw_saguaro_cactus`).
   - **Renderer texture & scale overrides:** `draw_pmdl_prop()` discards multi-material submeshes and forces `s->rock_tex_slot` whenever `p->kind == 2`, and squashes every retail mesh into `p->scale` instead of authentic Gamebryo metric scale (`1/70` m/unit) + 3-axis Euler rotation + `XSCL`. `draw_pmdl_character()` overwrites real retail armor/outfit textures with flat procedural `s->npc_tex_slots[1..5]` and ignores multi-submesh character meshes and `MODS`->`TXST` overrides (causing Vault 101 to display instead of Vault 21).
   - **Pipeline exclusions & caps:** `pipeline_main.c` explicitly excludes walls, floors, ceilings, roofs, doors, windows, signs, stairs, interior kits, hats, helmets, hair, glasses, female outfits, and DLC gear from catalogs; `tex_is_non_western_surface()` strips vault, dungeon, cave, metro, bunker, neon, terminal, sign, door, and clutter textures; `esm_tool.c` does not parse `TXST`, `MODS`/`MO2S`/`MO3S`/`MO4S`, `RACE`, `NPC_` equipment, `CREA` `NIFZ`, or `LAND` `ATXT`/`VTXT` splats; `MAX_CAT_MODELS=32`, `MAX_LOADED_MODELS=64`, `MAX_PROPS=128`, and a single shared `cached_crea_slot` choke retail variety; DLC characters (Joshua Graham, Ulysses, Ghost People, Think Tank) are forced to `model_idx = -1` procedural rigs.
   - **UI:** `engine_ui.c` renders zero retail `textures/interface/` `.ptex` sprites (no retail Pip-Boy frame, Vault Boy icons, loading screens, title art, or HUD chrome).

---

## 2. Goals, Non-Goals & Anti-Goals

### Goals
1. **Safe Rollback & Archive:** Archive `v2.0.0-alpha.1` (`f520756`) to branch `archive-v2-alpha` locally and on GitHub; restore `legacy-v0` (`14cfef1`) forward onto `main` as `v0.22.0` (clean fast-forward history, no force-push).
2. **Zero-Black-Screen Boot Guarantee:** Fix the `v0.21` black-screen causes completely (no user-mode kernel PRX loading, zero VFPU bank 0–3 register clobbers, Frame-0 display immediately after `engine_gfx_init()`).
3. **True Retail Interiors & Exterior World:** Render retail ESM `CELL`/`REFR` room kits, architecture, buildings, doors, signs, furniture, clutter, rocks, and flora at authentic Gamebryo scale (`1/70` m/unit) and real 3D rotations across Base Game + all 5 DLCs, while anchoring `legacy-v0`'s interactive gameplay hooks (Vigor Tester, NPCs, terminals, safes, workbenches, doors, quest triggers) to their actual retail `REFR`s.
4. **True Retail Terrain:** Bake retail ESM `LAND` (`VHGT` + `BTXT` + `ATXT`/`VTXT` weighted texture splats via `LTEX`->`TXST`) into 1-pass swizzled CLUT8 `.ptex` tiles per exterior cell so the Mojave, Strip, Zion, Sierra Madre, Big MT, and The Divide look authentic at 1 draw call per cell.
5. **True Retail Characters, Creatures, Weapons & Animations:** Implement `TXST`/`MODS` texture swaps (Vault 21 shows **21**, authentic faction outfits), `RACE` head/face/hair + hats/helmets/glasses, per-NPC `CNTO`/template armor & weapon binding, per-species `CREA`/`NIFZ` models (every Mojave & DLC creature and DLC character uses its real retail `.pmdl`), and real `.kf` -> `.panm` animation playback.
6. **True Retail UI, HUD & Cutscenes:** Extract and draw retail `textures/interface/` `.ptex` assets (Pip-Boy bezel, Vault Boy limb diagram, loading screens, title art, HUD frames/crosshair/icons) via `GU_SPRITES` tinted to the user's HUD theme, plus `.bik` -> `.mps`/`.mp3` intro/ending movies.
7. **Smooth 30 FPS on PSP-2000/3000 & PPSSPP:** Dynamic per-cell mesh/texture streaming with LRU eviction, distance-tiered LOD culling (architecture > medium props > small clutter), concave-safe collision, subtle Mojave distance fog, and optional Hybrid `<1.8 GB` UMD ISO/CSO/ZSO + `ms0:/` sidecar export.
8. **Cross-Platform Builders & Full Release:** Ship rebuilt macOS Apple Silicon (`.app`/`.dmg`/`.zip`), Windows x64 (`.zip`), Linux x64 (`.tar.gz`), `EBOOT.PBP`, optional `fnv_edram.prx`, updated 4-page `FNV_PSP_Controls_Guide.pdf`, `ROADMAP.md`, preserved personal `README.md` note, and green GitHub Actions CI.

### Non-Goals
- Re-implementing Gamebryo's Havok ragdoll solver, dynamic point-light normal mapping, or PC-resolution shadows (PSP GE fixed-function hardware cannot run shaders/normal maps at 30 FPS).
- First-person view or Aim-Down-Sights (user locked controls to strictly third-person with R=Fire, L=V.A.T.S.).
- Supporting PSP-1000 32 MB RAM as a primary target (targets PSP-2000/3000 64 MB RAM & PPSSPP).

### Anti-Goals (Failure Conditions)
- **Black screen or boot hang** on real PSP-2000/3000 (ARK-4 / PRO-C2 / LME) or PPSSPP.
- **Procedural boxes overriding loaded retail cells/buildings/characters** or flat fake `npc_tex_slots` / `rock_tex_slot` overwriting retail `.ptex` textures.
- **Vault 101 texture appearing on Courier 6's Vault 21 jumpsuit** when retail `FalloutNV.esm` + BSAs are present.
- **Player trapped or ejected by concave room-kit bounding boxes** when walking inside retail interiors (e.g., Doc Mitchell's House, Prospector Saloon).
- **Any copyrighted Bethesda/Obsidian files** committed to the repository or bundled in release downloads.

---

## 3. Hardware & Project Constraints

- **Target Hardware:** Sony PSP-2000/3000 (333 MHz MIPS Allegrex + 333 MHz Media Engine, 64 MB user RAM with `PSP_LARGE_MEMORY=1`, 2 MiB default eDRAM / 4 MiB when user enables `fnv_edram.prx` via `ms0:/seplugins/PLUGINS.TXT`, 480×272 display, 30 FPS target).
- **UMD / Memory Stick Storage:** PSP ISO-9660 UMD images cap at 1.8 GB (`1792 MiB` safe limit); full Base + 5 DLC retail assets + audio exceed 1.8 GB, so ISO/CSO/ZSO export keeps the Hybrid `<1.8 GB` core + `ms0:/PSP/GAME/FNVPSP/` sidecar split alongside standard Memory Stick folder export.
- **Licensing & Legal:** MIT open-source; zero copyrighted assets distributed; prominent WIP, MIT/no-assets, and AI-powered disclaimers on GitHub releases and README; user's personal `README.md` note preserved verbatim.
- **No-Data Fallback:** Launching `EBOOT.PBP` without extracted retail data (or running `--self-test`) must still boot cleanly, render immediately, and fall back to legacy geometry so automated tests and demo runs never break.

---

## 4. Approaches Considered

| Approach | Summary | Trade-offs |
|---|---|---|
| **Approach 1 (Selected)** | Roll back to `legacy-v0`, fix the `v0.21` black screen, and replace procedural interiors, towns, terrain, characters, creatures, weapons, and UI across the whole game with true retail ESM/BSA/NIF/DDS/KF/BIK data + per-cell 30 FPS streaming. | Largest upgrade to `legacy-v0` pipeline & renderer; requires re-running the builder once; dense hubs (Strip/Freeside) require careful clutter LOD culling & concave-safe collision. **Best match for making the whole game look like retail *Fallout: New Vegas*.** |
| **Approach 2** | Keep `legacy-v0`'s compact 32-hub street grid & rectangular room boxes, swapping only individual prop/character/UI meshes and textures to retail assets. | Lower collision/doorway risk, faster to wire — **but** rooms and towns still look like simplified approximations rather than authentic *New Vegas* layouts. |
| **Approach 3** | Same full retail architecture as Approach 1, enabled only on the main campaign path first (Doc Mitchell → Strip), leaving outer hubs & DLCs procedural until a later pass. | Tighter early scope, **but** leaves much of the open world and all 5 DLCs visibly inconsistent with the main path. |

**Why Approach 1:** The user explicitly wants *the whole game* to look like retail *Fallout: New Vegas*. Fixing the pipeline and renderer once for true ESM cell/architecture/terrain/character/UI fidelity delivers authentic visuals across Base Game + all 5 DLCs while preserving `legacy-v0`'s complete playable gameplay systems.

---

## 5. Technical Design

### 5.1 Branch Rollback & Versioning *(Settled Call — Architecture Housekeeping)*
- **GitHub & Local Ref Alignment:** Local `HEAD` (`7be931c`) and GitHub `MrZum0/fnv-psp` `refs/heads/main` (`f520756`) share the exact same Git tree (`256da7f092ed35bfc23f638c7e5da285a4a00f42`, `v2.0.0-alpha.1`).
- Create branch `archive-v2-alpha` pointing to `7be931c` locally and `f520756` on GitHub so `v2.0.0-alpha.1` remains preserved and addressable.
- Restore the exact `legacy-v0` (`14cfef1`) tree as a clean forward commit on `main` (descending from `7be931c` locally / `f520756` on GitHub — zero force-push), bumping `FNVPSP_VERSION` to `0.22.0` (`v0.22.0`).

### 5.2 Boot-First Safety & Black-Screen Fix (`psp_engine/src/`)
- **`engine_me.c`:** Remove all user-mode `pspSdkLoadStartModule("fnv_edram.prx", ...)` calls. Detect available eDRAM strictly via `sceGeEdramGetSize()` (2 MiB default; automatically uses 4 MiB if the user opted in via CFW `ms0:/seplugins/PLUGINS.TXT`). Keep `fnv_edram.prx` built and shipped as an optional opt-in plugin (default OFF in `fnv_psp.cfg` and both GUIs).
- **`psp_vfpu_math.h` & `engine_anim.c`:** Eliminate ALL writes to VFPU banks 0–3 (`S000..S333`, `C000..C330`, `M000..M300`) so `libpspgum_vfpu`'s projection/view/model matrix stack is never corrupted. Use clean single-precision hardware FPU (`-fsingle-precision-constant -Wdouble-promotion`) or VFPU banks 4–7 only, with an automated `psp-objdump` ELF audit verifying `0` `pspSdkLoadStartModule`, `0` double-precision FPU ops, and `0` `C0xx..C3xx` VFPU clobbers in our object files.
- **`main.c` & `engine_gfx.c`:** Initialize GU (`GU_DIRECT` with 64-byte-aligned alternating display lists flushed cleanly from DCache) **before** `engine_resolve_and_load_assets()`, and draw an immediate Frame-0 boot/loading screen (using retail loading screen art once available, or clean Amber Pip-Boy status text before data mounts) with stage progress updates during load.

### 5.3 Asset Pipeline Upgrade (`pipeline_core/`)

#### A. Deterministic BSA Extraction (`bsa_tool.c`, `pipeline_main.c`)
- Process BSAs in canonical Bethesda load order: `Fallout - Meshes.bsa`, `Fallout - Textures.bsa`, `Fallout - Textures2.bsa`, `Fallout - Sound.bsa`, `Fallout - Voices1.bsa`, `Fallout - Misc.bsa`, followed by `DeadMoney`, `HonestHearts`, `OldWorldBlues`, `LonesomeRoad`, `GunRunnersArsenal`, and pre-order BSAs so DLC files deterministically override base files.
- Extract `.nif`, `.dds`, `.kf`, `.mp3`/`.ogg`/`.wav`/`.xwm`. Stop stripping `textures/interface/` and stop dropping indoor/vault/neon/clutter/architecture/armor/head/hair/hat assets.

#### B. Full Retail ESM Indexing (`esm_tool.c`)
Extend `esm_tool.c` (bumping `FNVPSP_FMT_VERSION` to `2u` so stale v1 data is cleanly flagged) to parse and export:
1. **`TXST` (`TX00` diffuse path):** Map every TextureSet FormID -> normalized `.ptex` path.
2. **`MODS` / `MO2S` / `MO3S` / `MO4S` Alternate Textures:** Parse Gamebryo alternate-texture subrecords on `ARMO`, `ARMA`, `WEAP`, `STAT`, `ACTI`, `CONT`, `FURN`, `DOOR`, `MSTT`, storing `(submesh_3d_index, txst_diffuse_str_id)` in `world_assets.pmap`. This ensures Courier 6's Vault 21 jumpsuit (`0x0010D8DF`) and every faction armor/variant static receive their exact retail texture override.
3. **`RACE`, `NPC_`, `CREA`:**
   - `RACE`: default male/female head mesh, face diffuse, body mesh, default hair.
   - `NPC_`: `RNAM` (race), `HNAM` (hair), `CNTO` / `TPLT` equipped armor, clothing, hat/helmet, glasses, and weapon FormIDs, plus `VTCK` voice type.
   - `CREA`: `MODL` skeleton directory + `NIFZ` null-separated body mesh list (resolving every Mojave & DLC creature species to its actual retail `.pmdl` meshes!).
   - `ARMO`/`ARMA`: prefer `MOD2` (male biped) / `MOD3` (female biped) world models over ground `_go.nif` models, preserving `MODS`->`TXST` overrides.
4. **Indexed `cell_refs.pref` (Full Retail Cell Layouts):**
   - Store a sorted `FnvPspCellSpan` directory table `(cell_form_id, world_form_id, grid_x, grid_y, flags, first_ref_idx, ref_count)` in `cell_refs.pref` so the PSP can O(log N)-seek directly to **all** refs of any interior or exterior cell without truncating at 48 refs or scanning RAM arrays.
   - Preserve exact Gamebryo `pos[3]`, `rot[3]` (`RX, RY, RZ`), `scale` (`XSCL`), `dest_form_id` (`XTEL`), `lock_level` (`XLOC`), `owned` (`XOWN`), and `kind` (`STATIC`, `ARCH_KIT`, `FURN`, `CLUTTER`, `DOOR`, `CONT`, `NPC`, `CREA`, `LIGHT`, `FLORA`, `ACTIVATOR`), while filtering out editor markers, `DELETED` (`0x0020`), and `INITIALLY_DISABLED` (`0x0800`) refs.
5. **Retail `LAND` Height + Texture Splat Baking (`esm_tool.c` + `tex_tool.c`):**
   - Parse `LTEX` (`TNAM` -> `TXST` FormID) and `LAND` (`VHGT` 33×33 heightmap + `BTXT` base quadrant textures + `ATXT`/`VTXT` alpha-weighted overlay quadrants across `WastelandNV` and all 5 DLC worldspaces).
   - Key every `FnvPspLandCell` in `mojave_land.plnd` by `(world_form_id, grid_x, grid_y)` so `WastelandNV` and each DLC worldspace (`DeadMoney`, `HonestHearts`, `OldWorldBlues`, `LonesomeRoad`) stream their own independent elevation grids.
   - Bake each exterior cell's 4-quadrant weighted blend into a single 1-pass `128×128` CLUT8 swizzled + mipmapped `data/land_tiles/land_<world_hex>_<gx>_<gy>.ptex` tile (reusing already-decoded diffuse `.dds` cache during build so baking stays fast!).

#### C. Gamebryo v34 NIF + Havok Bounds + `.kf` Compiler (`nif_tool.c`)
- Keep multi-material submesh packing, bumping `FNVPSP_MAX_SUBMESHES` from `8` to `16`.
- Record per-submesh flags: `NiAlphaProperty` (alpha-test threshold & alpha-blend bit) and `NiStencilProperty` (double-sided draw bit, fixing foliage, signs, curtains, and capes).
- Parse `NiTriShapeData` and `NiTriStripsData` cleanly (handling dynamic `num_extra_data`, `has_tangents` `0x1000`, `BSShaderPPLightingProperty` + `BSShaderNoLightingProperty` + `BSShaderTextureSet`, and `NiSkinData` overall skin transform + bone weights).
- Extract Havok `bhkBoxShape` / `bhkConvexVerticesShape` bounds when present (or classify interior-kit concave shell vs solid prop via mesh volume/bounds/path heuristics) into `FnvPspModelHeader` so `engine_physics.c` knows whether a static is a walkable interior room shell (floor/walls/ceiling) vs a solid obstacle!
- Store exact un-squashed Gamebryo local bounds (`bounds_min[3]`, `bounds_max[3]`) directly in `FnvPspModelHeader` so `draw_pmdl_prop` renders every retail architectural piece flush with its neighbors with zero gap or overlap!
- Expand `.kf` -> `.panm` baking to compile retail humanoid locomotion/combat clips (`mtidle`, `mtforward`, `mtfastforward`, `sneakmtforward`, `1hpattackright`, `2haattackloop`, `1hpreload*`, `death`) and primary creature clips into `data/anims/`.

#### D. Textures (`tex_tool.c`), UI Sprites & Audio/Video
- Retain `legacy-v0`'s Mitchell-Netravali downscaler + unsharp mask + Median-Cut 256-color CLUT8 quantizer + 4×4 Bayer dithering + 3-level swizzled mipmaps.
- Audit and verify BGRA8888 / BGR888 channel decoding (`rmask == 0x00FF0000`) so uncompressed DDS UI/character textures never swap red and blue.
- Convert retail `textures/interface/` DDS assets (HUD brackets, Vault Boy limb icons, Pip-Boy frame/tabs, loading screen backgrounds, main menu backdrop/logo, compass ticks, crosshair, lockpick/terminal graphics) into `data/textures/interface/*.ptex` with `FNVPSP_PTEX_FLAG_UI_SPRITE` and exact `src_width`/`src_height` preserved.
- Retain `legacy-v0`'s full Base + 5 DLC music/radio/DJ/65k voice pipeline (`voice_index.pvox`).
- **Cutscene Transcode & Audio Pairing *(Settled Call)*:** Update `pipeline_main.c` to transcode retail `.bik` intro, ending, and DLC videos via `ffmpeg` (`posix_spawn`/`_spawnvp`, zero shell injection) into PSP `sceMpeg`-compatible 480×272 H.264/MPEG-PS `.mps` (`-f mpeg -c:v libx264 -profile:v main -level 3.0 -bf 0 -an`) plus paired 44.1 kHz stereo `.mp3` audio (`-vn -ac 2 -ar 44100 -b:a 128k`). In `engine_media.c`, launch the paired `.mp3` through `engine_audio` alongside `sceMpegAvcDecode()` video playback, gracefully falling back to the 3D Goodsprings Graveyard / ending slideshow + `.mp3` narration if `sceMpeg` rejects the stream or `.mps` is absent.

### 5.4 PSP Engine Retail-First Rendering & Streaming (`psp_engine/src/`)

#### A. Memory, Cache Sizing & Dual-Root VFS (64 MB PSP-2000/3000 RAM)
- `MAX_PROPS`: `128` -> `512` (supports full retail interior rooms + 3×3 exterior cell streaming with LOD sorting).
- `MAX_LOADED_MODELS`: `64` -> `192` with **true LRU eviction** on cell change (freeing `verts`, `rest_verts`, `flat_verts`, `skin_weights`, `indices` cleanly so RAM stays comfortably under 42 MB).
- `MAX_TEX_SLOTS`: `384` -> `512` (2 MiB / 4 MiB eDRAM first, 16-byte-aligned 64 MB Main RAM overflow with LRU eviction for unpinned cell textures; UI & player/core textures pinned).
- **Dual-Root Loose-File VFS *(Settled Call)*:** Retain `legacy-v0`'s loose-file asset layout (rather than rewriting all I/O to `PPAK`/`PVPK`) and add a single `assets_resolve_file_path(s, rel_path, out_path, out_sz)` helper checking `s->data_dir` (`disc0:/PSP_GAME/SYSDIR/data/` or `ms0:/PSP/GAME/FNVPSP/data/`) first and falling back to `s->sidecar_dir` (`ms0:/PSP/GAME/FNVPSP/data/`) across `engine_assets.c`, `engine_audio.c`, `engine_media.c`, and `engine_anim.c`.

#### B. Full Multi-Level Interactive Retail Interiors *(User Decision: Option A)*
- Replace `INT_RETAIL_CELL`'s single `ext_return_pos` with a **Cell Transition Stack (`cell_stack[8]`)** storing `(world_form_id, cell_form_id, return_pos, return_yaw, is_interior)` plus direct `XTEL` target resolution (`dst_cell_form_id`, `dst_pos`, `dst_yaw`) so recursive interior→interior chains (Lucky 38 Lobby → Penthouse, The Tops → Suites, multi-level Vaults, casinos, bunkers) and interior→exterior returns work at any depth.
- Map both the 5 flagship interiors (`INT_DOC_MITCHELL` -> `0x00104C1C`, `INT_SALOON`, `INT_VIKKI_VANCE`, `INT_THE_TOPS`, `INT_LUCKY_38`) and every retail `XTEL` door's `dst_cell_form_id` directly into `cell_refs.pref`.
- When `cell_refs.pref` contains retail refs for the target `cell_form_id`:
  - Anchor the cell origin cleanly using true Gamebryo metric scale (`1.0f / 70.0f` m/unit), spawning the player at the exact `XTEL` arrival coordinates/yaw (or Doc Mitchell's exam bed on new game).
  - Spawn retail interior architecture kit pieces, walls, floors, ceilings, doors, furniture, lights, containers, and key clutter (prioritized up to `MAX_PROPS`: room shell -> interactive doors/containers/stations -> furniture -> clutter) with **`use_raw_scale = 1`**, full 3-axis Gamebryo Euler rotation `(rx, ry, rz)`, exact `XSCL` scale, and exact `world_assets.pmap` model + `TXST` override.
  - Suppress `draw_interior_room_shell()` whenever retail architecture kit geometry loads for the room (keeping it only as a fallback when no retail data is installed).
  - **Live Interactive Entities Across ALL Retail Interiors:**
    - `CONT` containers spawn as lootable & lockpickable (`XLOC` lock level + `XOWN` crime ownership), persisted by FormID in Save v11 `world_mem`.
    - `ACHR` NPCs and `ACRE` creatures spawn as live interactive/combat actors with real `world_assets.pmap` models/armor/weapons/`TXST`, `dialogue.pdlg` + `voice_index.pvox` binding, AI/hostility, and dead-state persistence by FormID in Save v11 `world_mem`.
    - `DOOR` (`XTEL`) refs spawn as live transition doors targeting their exact `dst_cell_form_id` + arrival coordinates; `ACTI`/`FURN`/`TERM` stations spawn as interactive crafting/hacking/rest hooks.
    - In the 5 flagship interiors, anchor `legacy-v0`'s bespoke hooks (Vigor Tester CharGen, Doc Mitchell, clinic safe/terminal, casino tables, Benny/House/Yes Man) to matching retail `REFR`s by FormID/editor-name; if any individual flagship hook has no matching retail `REFR` in a given build/fixture, spawn that missing hook cleanly inside the loaded cell's walkable interior bounds so quests never soft-lock.

#### C. True Retail Gamebryo Exterior World & Save v11 *(User Decision: Option A)*
- **True Gamebryo Worldspace Coordinates (`WastelandNV` + All 5 DLCs):**
  - Convert exterior world coordinates completely to true Gamebryo metric scale: `x_m = raw_x / 70.0f`, `z_m = -raw_y / 70.0f`, `y_m = raw_z / 70.0f`, with exact exterior cell stride `CELL_SIZE_M = 4096.0f / 70.0f` (`58.514286f` m).
  - Lift `MOJAVE_WORLD_LIMIT` from `1180.0f` to full WastelandNV bounds (`±3600.0f` m).
  - Update `psp_rust_core/src/world_stream.rs` and `terrain.rs` to plan 3×3 cell streaming rings around `(floor(x / 58.514286f), floor(-z / 58.514286f))` and disable synthetic hub pad-flattening / synthetic road overlays whenever retail `mojave_land.plnd` is active (retaining the legacy synthetic hub fallback strictly for no-data / self-test mode).
  - Re-anchor all `legacy-v0` quests, vendors, companions, map markers (`world_markers.pmrk`), teleport doors (`world_doors.pdr`), and DLC worldspace spawn points onto their real ESM Gamebryo coordinates (`WastelandNV`, `NVDLC01SierraMadreWorld`, `NVDLC02ZionCanyonWorld`, `NVDLC03BigMT`, `NVDLC04TheDivide`).
- **Per-Cell Retail Exterior Streaming & 1-Pass `LAND` Rendering:**
  - Stream a 3×3 exterior cell ring around the player from `cell_refs.pref` + `mojave_land.plnd` (keyed by `world_form_id`) + baked `land_<world_hex>_<gx>_<gy>.ptex` tiles (1 draw call per cell tile!).
  - Render retail exterior buildings, signs, power lines, fences, rocks, flora, and landmarks at true Gamebryo scale/rotation/multi-submesh textures with **3-tier distance LOD**:
    - Tier 0 (Large buildings, landmarks, terrain, towers): full `fog_far` distance (`85–110m`).
    - Tier 1 (Medium structures, rocks, trees, fences, vehicles, furniture): `45–65m`.
    - Tier 2 (Small clutter, pickups, signs): `22–32m`.
- **Save v11 Format (`engine_save.c`):**
  - Bump save version to **Save v11**, storing `world_form_id`, `current_cell_id`, `cell_stack[8]`, true metric `player_pos`, and FormID-keyed `world_mem` dead/looted/unlocked tables.
  - Incompatible `v0.20`/`v0.21` Save v10 files are cleanly rejected with an on-screen incompatibility banner (never spawning the player at mismatched synthetic coordinates).

#### D. Retail Characters, Armor/TXST, Heads, Hats, Creatures & Weapons (`engine_assets.c`, `engine_gfx.c`)
- **`draw_pmdl_prop()`:** Support `use_raw_scale = 1` (Gamebryo `1/70` m/unit × `XSCL`, XYZ Euler rotation, no forced bounding-box squashing, no rock-texture override on `kind == 2`). Always draw all `m->submeshes[]` with per-submesh `.ptex`, per-instance `TXST` texture swap, `NiAlphaProperty` alpha-test/blend, and `NiStencilProperty` double-sided culling control.
- **`draw_pmdl_character()`:**
  - Remove the flat `s->npc_tex_slots[1..5]` overwrite whenever the loaded retail outfit/armor `.pmdl` has real `.ptex` or `TXST` textures.
  - Render all character submeshes with `TXST` override (so Vault 21 jumpsuit shows **21**, NCR armor shows NCR textures, Powder Gangers show NCRCF denim, Doc Mitchell wears his real field-hand outfit, etc.).
  - Attach real retail `RACE` head `.pmdl` + face `.ptex` + hair `.pmdl` + equipped hat/helmet/glasses `.pmdl` at the neck/head bone, and attach real retail equipped weapon `.pmdl` at the right wrist bone.
  - Bind real retail `CREA`/`NIFZ` `.pmdl` meshes per creature species and real retail DLC outfit `.pmdl` meshes for Joshua Graham, Ulysses, Christine, Dean Domino, Father Elijah, Ghost People, Lobotomites, and Think Tank (removing the `model_idx = -1` procedural-rig hardcoding when retail `.pmdl` exists).

#### E. Concave-Safe Retail Collision (`engine_physics.c`)
- Classify static props cleanly:
  - **Walkable Room Shells & Floors / Ceilings / Doorframes / Rugs / Small Clutter / Flora:** do NOT treat outer room-kit AABBs as solid filled cubes (prevents ejecting the player from inside Doc Mitchell's House or Saloon!). Use room-perimeter wall planes / sub-component solid colliders for walls, and solid oriented/rotated AABBs for furniture, boulders, exterior closed buildings, and containers.
  - Add 2D circle-vs-rotated-OBB sliding in `engine_physics.c` so rotated retail furniture and exterior walls collide tightly without invisible giant axis-aligned boxes blocking doorways.

#### F. Retail UI, HUD & Cutscenes (`engine_ui.c`, `engine_media.c`)
- Add a lightweight `ui_draw_sprite(tex_slot, x, y, w, h, u0, v0, u1, v1, tint_abgr)` helper using PSP hardware `GU_SPRITES` (`GU_TRANSFORM_2D`).
- At boot, bind converted retail `data/textures/interface/*.ptex` sprites for:
  - Title screen backdrop & *Fallout: New Vegas* logo
  - Loading screen art (cycled during zone/interior transitions)
  - HUD corner brackets, crosshair, compass ticks, HP/AP tick bars
  - Pip-Boy 3000 bezel, Vault Boy condition/limb diagram, and category icons
  - Lockpicking bobby-pin/lock dial & RobCo terminal screen overlay
- Fall back gracefully to `legacy-v0`'s clean amber/green/white vector HUD whenever any specific interface `.ptex` is missing.
- Play converted `.mps`/`.mp3` intro & ending cutscenes via `engine_media.c` with skip support.

### 5.5 Builders, Hybrid Exporter, Docs & Verification
- Restore `legacy-v0`'s macOS SwiftUI (`macos_app/`), Windows x64 (`desktop_builder/` + `scripts/build_windows.ps1`), and Linux x64 (`scripts/build_linux.sh`) builders as `v0.22.0`, adding:
  - Safe opt-in `edram_4mb_prx` toggle (default OFF) with `ms0:/seplugins/PLUGINS.TXT` instructions.
  - **Hybrid `<1.8 GB` UMD Exporter Partition *(Settled Call)*:** Keep `EBOOT.PBP`, `fnv_psp.cfg`, all ESM/voice indexes (`*.pidx`, `*.ptxt`, `*.pref`, `*.pmap`, `*.pdlg`, `*.pnot`, `*.pmrk`, `*.pdr`, `*.plnd`, `*.pvox`), `textures/interface/`, `sfx/`, `anims/`, and core `meshes/`/`textures/`/`land_tiles/` on the core UMD (`disc0:/PSP_GAME/SYSDIR/data/`). Whenever total payload exceeds `1792 MiB`, automatically split `voices/`, `music/`, `movies/` first — and excess DLC asset folders if still needed — into the `ms0:/PSP/GAME/FNVPSP/data/` sidecar folder, failing loudly if even the un-splittable core exceeds `1792 MiB`.
  - Updated `docs/FNV_PSP_Controls_Guide.pdf` and `docs/ROADMAP.md`, preserving `README.md`'s personal user note verbatim.
- Comprehensive verification:
  - Host C11 tests covering BSA deterministic order, ESM `TXST`/`MODS`/`RACE`/`NPC_`/`CREA`/`LAND` `ATXT`+`VTXT`/indexed `cell_refs.pref`, NIF v34 `NiTriStripsData`/`NiStencilProperty`/`NiAlphaProperty`/Havok bounds/16 submeshes, BGRA DDS + 1-pass `LAND` baking, retail interior/exterior loader (verifying Doc Mitchell spawns retail refs with `use_raw_scale = 1`, zero `rock_tex_slot`/`npc_tex_slots` overwrite, concave-safe movement inside retail rooms), UI sprite binding, and Hybrid `<1.8 GB` exporter.
  - Rust `psp_rust_core` tests + `mipsel-sony-psp` ELF audit (`0` double-FPU ops, `0` `pspSdkLoadStartModule`, `0` VFPU bank 0–3 clobbers, `0` `-Werror` warnings).
  - Full GitHub Actions CI green on both `ubuntu-latest` and `windows-latest`, attaching all 8 cross-platform release assets to `v0.22.0`.

---

## 6. Left to the Builder

- Exact binary packing of `FNVPSP_FMT_VERSION = 2u` extensions in `common/fnvpsp_formats.h` (e.g., `FnvPspCellSpan`, `FnvPspAssetMapEntry` alternate-texture fields, `FnvPspModelHeader` raw bounds & Havok/shell flags).
- Exact heuristics distinguishing walkable concave interior kit meshes (e.g., `architecture/goodsprings/gs_house_int*`, `int*`, `room*`, `hall*`, `floor*`, `ceil*`) from solid obstacle props (`furniture*`, `clutter*`, `rocks*`, exterior building shells).
- Exact filename search lists for retail `textures/interface/*.ptex` UI sprites across Steam/Ultimate/GOG layouts and fallback behavior when an individual sprite is absent.
- Splitting overly large `.c` modules if edits make maintenance awkward, while preserving `legacy-v0`'s clean build structure.
- Exact per-tier LOD distance curves tuned for 30 FPS on PSP-2000/3000.
