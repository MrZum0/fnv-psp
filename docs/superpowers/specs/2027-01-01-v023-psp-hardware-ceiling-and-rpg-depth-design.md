# Design Specification: `v0.23.0` — Sony PSP-2000/3000 Hardware Ceiling & Deep Retail ESM RPG Overhaul + Master Roadmap (`v0.23.0 → v1.0.0`)

**Date:** 2027-01-01  
**Repository:** `MrZum0/fnv-psp`  
**Base Commit:** `0aa8d22` / `v0.22.0` (`main`)  
**Target Release:** `v0.23.0` (macOS Apple Silicon `.dmg`/`.zip`, Windows x64 `.zip`, Linux x86_64 `.tar.gz`, `EBOOT.PBP`, opt-in `fnv_edram.prx`, `FNV_PSP_Controls_Guide.pdf`, `SHA256SUMS.txt`)

---

## 1. Intent & North Star

Push `fnv-psp` decisively closer to a **true 1:1 playable port of retail *Fallout: New Vegas* (v1.4.0.525) + all 5 major DLCs** by pushing Sony PSP-2000/3000 hardware to its engineering ceiling—without compromising the hard-won `v0.22.0` **zero-black-screen boot**, **62 MB user heap (`MEMSIZE=1`)**, or **locked 30 FPS**—and codify the complete hardware-maxed trajectory (`v0.23.0 → v1.0.0`) across `docs/ROADMAP.md`, `README.md`, and both GUI builders.

In `v0.22.0`, retail assets, true Gamebryo `1/70` m world streaming, recursive `XTEL` interiors, and non-POT retail UI sprites came online, **yet** significant PSP hardware silicon and retail ESM depth remain untapped:
- **Untapped PSP Silicon:** The GE currently uses CPU software vertex skinning instead of hardware 8-bone `sceGuBoneMatrix` skinning, leaves `GU_LIGHT2` and `GU_LIGHT3` completely off, skips `GU_SPECULAR` highlights, runs zero VFPU instructions (even in safe banks 4–7), and draws simplified skyline blocks instead of retail `meshes/landscape/lod/` terrain/landmark LOD meshes.
- **Untapped Retail ESM Depth:** Gameplay still caps at 16 perks, 12 armors, 16 weapons, 28 inventory items, 7 factions, 32 quests, generic container loot, no chems/addiction/Stealth Boys, no deployable landmines, no enemy limb crippling, no companion inventory sharing, and no runtime `CTDA` dialogue/quest condition evaluator.

`v0.23.0` ships **both** the core PSP hardware-ceiling leap and the core retail ESM RPG/simulation leap in one cohesive vertical slice (**Format v3 + Save v12**), and establishes the multi-release hardware-ceiling roadmap through `v1.0.0`.

---

## 2. Goals, Non-Goals & Anti-Goals

### Goals
1. **Update & Synchronize the Full Hardware-Maxed Roadmap (`v0.23.0 → v1.0.0`)** across `docs/ROADMAP.md`, `README.md` (preserving the author's personal note verbatim), `macos_app/Sources/ContentView.swift`, and `desktop_builder/fnv_psp_builder.py` (removing stale `v0.22.0` "Next" labels).
2. **Unlock Four Major PSP-2000/3000 Hardware Subsystems in `v0.23.0`:**
   - **GE Hardware 8-Bone Vertex Skinning** (`sceGuBoneMatrix(0..7)` + `GU_WEIGHT_8BIT | GU_WEIGHTS(8)`).
   - **All 4 GE Hardware Lights (`GU_LIGHT0..3`)** driven by retail ESM `LIGH` point lights (`cell_lights.plgt`), gunfire/explosion muzzle flashes, and `GU_SPECULAR` material highlights.
   - **Safe-Bank Allegrex VFPU Acceleration (banks 4–7 only)** with static ELF verification proving `0` writes to `libpspgum` banks 0–3.
   - **Retail Distant Landscape LOD Streaming (`lod_index.plod`)** from `meshes/landscape/lod/` across the 200 m–3,600 m horizon.
3. **Unlock Deep Retail ESM RPG & Combat Simulation in `v0.23.0`:**
   - **Data-Driven `CONT`/`LVLI`/`ALCH`/`AMMO` Loot & Catalogs (`world_loot.plut`)** straight from user ESMs.
   - **Expanded Retail Caps:** `96` inventory items, `48` weapons, `48` live perks (`uint64_t` bitmask), `28` armors, `12` factions, `64` quests, `8` dialogue choices.
   - **Chems, Addiction, `Stealth Boy` Cloaking & Deployable Landmines** (`Jet`, `Turbo`, `Psycho`, `Buffout`, `Med-X`, `Mentats`, `Stealth Boy`, `Hydra`, `Fixer`; `Frag`/`Pulse`/`Bottlecap` mines).
   - **Enemy Limb Crippling** (6 live limb pools per `ActorEntity` with speed/accuracy/stagger penalties) + **True Light/Noise Stealth Evaluator** factoring active `LIGH` illumination.
   - **Companion Inventory & Equipment Sharing** (trade & equip weapons/armor/chems via Companion Wheel).
   - **Runtime Retail ESM `CTDA` Condition Evaluator** (`dialogue.pdlg` v3) evaluating 10 core Bethesda condition opcodes live.
4. **Ship Complete Cross-Platform `v0.23.0` Release (`8/8` assets, green Linux & Windows CI)** with updated Controls & Hardware Guide PDF.

### Non-Goals for `v0.23.0` (Explicitly Scheduled for `v0.24.0 → v1.0.0`)
- Full FaceGen `.egm`/`.tri` NPC vertex morphing & `.lip` mouth animation (`v0.24.0`).
- Real-time projected/stencil character shadows & cube/env-mapped reflections (`v0.24.0`).
- Full ~88 perks, ~120+ weapons / 40+ mods, multi-cell Vaults 3/11/19/22/34, and DLC temporary companions (`v0.24.0`).
- Clean-room GECK `SCPT`/`SCDA` bytecode VM, `PACK` Radiant AI schedules, `NAVM` A* pathfinding, and hardware-validated MIST/VME dual-core PRX (`v0.25.0`).
- Direct MIPS compilation of `momusdigital/fnv_decomp` & physical PSP-2000/3000 30 FPS certification (`v1.0.0`).

### Anti-Goals (Hard Invariants That Must Never Regress)
- **Zero Black Screen:** Never load `fnv_edram.prx` from user mode (`pspSdkLoadStartModule` count in `fnv_psp.elf` MUST stay `0`); keep `edram_4mb_prx` default OFF in all builders; always draw Frame 0 before asset I/O; never touch VFPU banks 0–3 (`ELF AUDIT 2 == 0`); never emit double-precision FPU ops (`ELF AUDIT 1 == 0`).
- **Zero Copyrighted Assets:** Never bundle Bethesda/Obsidian files; keep WIP + MIT + AI-powered disclaimers on GitHub and preserve the user's personal `README.md` note verbatim.
- **No Unbounded RAM Bloat:** Total `EngineState` + static buffers growth for `v0.23.0` MUST stay under `+256 KB` (leaving >45 MB free on 64 MB PSP-2000/3000 for streamed `.pmdl`/`.ptex` pools).
- **Third-Person PSP Ergonomics Preserved:** Strictly third-person camera, no first-person/ADS, `R` = Fire, `L` = V.A.T.S., Analog Nub = Move.

---

## 3. Approaches Considered & Selected

- **Approach A — Clean Format v3 + Hardware-Ceiling Vertical Slice *(Selected)***: Bump `FNVPSP_FMT_VERSION = 3u` and `FNV_SAVE_VERSION = 12u` (cleanly rejecting stale v2 data and Save v11 with explicit HUD banners), add compact cell-indexed binary files (`cell_lights.plgt`, `world_loot.plut`, `lod_index.plod`) and `dialogue.pdlg` v3 `CTDA` conditions, and keep `FnvActorStats` / `FnvInventory` / `EngineState` unified with zero split-save hacks.
- **Approach B — Bolt-On Sidecar Extensions (Freeze Format v2 & Save v11):** Rejected because splitting expanded stats/perks/companions across dual `.fnvsav2` sidecars fragments saves, prevents upgrading `dialogue.pdlg`, and creates permanent dual-schema RAM overhead across `v0.24.0 → v1.0.0`.
- **Approach C — Full GECK `SCPT` Bytecode VM + `NAVM` Pathfinding Before GE Hardware:** Dropped because it delays the PSP hardware graphics jump requested alongside RPG depth.

---

## 4. Master Hardware-Ceiling Roadmap (`v0.23.0 → v1.0.0`)

All four roadmap surfaces (`docs/ROADMAP.md`, `README.md`, `macos_app/Sources/ContentView.swift`, `desktop_builder/fnv_psp_builder.py`) will be updated to this unified ladder (also fixing the stale `[v0.22.0]` "Next" rows currently in both builders):

| Release | Focus & Hardware / 1:1 Retail FNV Deliverables |
|---|---|
| **`v0.23.0` (This Release)** | **PSP Hardware Ceiling Phase 1 & Deep Retail ESM RPG (Format v3 + Save v12):** GE hardware 8-bone vertex skinning (`sceGuBoneMatrix`), all 4 GE lights (`GU_LIGHT0..3`) w/ retail ESM `LIGH` point lights + `GU_SPECULAR` + muzzle flash, safe-bank VFPU (`banks 4–7` only), retail distant landscape LODs (`lod_index.plod`), data-driven `CONT`/`LVLI` container loot (`world_loot.plut`), chems + addiction + `Stealth Boy` + deployable landmines, 48 live perks, 28 armors, 48 weapons, 96 inventory slots, 12 factions, 64 quests, enemy 6-limb crippling, real light/noise stealth, companion inventory sharing & runtime ESM `CTDA` condition evaluator |
| **`v0.24.0`** | **FaceGen Morphs, Real-Time Shadows, Env-Map Reflections & Full Vault/Catalog Parity:** FaceGen `.egm`/`.tri` NPC morphs + `.lip` dialogue lip-sync; projected/stencil character shadows & `GU_ENVIRONMENT_MAP` metallic/water reflections; multi-cell Vaults (Vault 3, 11, 19, 22, 34) + multi-cell DLC sub-worlds; expand to ~88 perks, ~120+ retail/GRA weapons & 40+ mods; weighted Hardcore ammo, sleep/bed Well Rested bonus & DLC temporary companions (Dean Domino, Christine, Dog/God, Follows-Chalk, Waking Cloud, Divide ED-E) |
| **`v0.25.0`** | **Clean-Room GECK `SCPT` Bytecode VM, `PACK` Radiant AI, `NAVM` Pathfinding & Dual-Core ME/MIST/VME:** Execute retail `SCPT`/`SCDA` script bytecode, trigger boxes (`TRIG`), `PACK` AI schedules & `NAVM` A* pathfinding straight from user ESMs; ~75+ side quests; hardware-validated dual-core Media Engine (`mcidclan` MIST/VME) async audio/clipping/decompression PRX |
| **`v1.0.0`** | **1:1 `fnv_decomp` Parity & Physical PSP-2000/3000 30 FPS Certification:** Direct MIPS compilation of portable `momusdigital/fnv_decomp` logic + full Base & 5-DLC quest/script parity certified at locked **30 FPS** on real Sony PSP-2000/3000 hardware (both 2 MiB standard eDRAM and optional 4 MiB eDRAM) |

---

## 5. Format v3 Binary Contracts (`common/fnvpsp_formats.h`)

Bump `FNVPSP_VERSION_MINOR = 23`, `FNVPSP_FMT_VERSION = 3u`, and `FNV_SAVE_VERSION = 12u`. All structs remain 4-byte aligned with explicit static/runtime alignment assertions in `tests/test_v23_formats.c`.

### 5.1 Retail Cell Point Lights (`data/cell_lights.plgt`)
- Magic: `FNVPSP_MAGIC_PLGT` (`"PLGT"`).
- Layout: `FnvPspPlgtHeader` → `FnvPspLightSpan[span_count]` (sorted by `(world_form_id, cell_form_id)`) → `FnvPspPointLight[light_count]`.
- `FnvPspPointLight` (36 bytes):
  - `uint32_t cell_form_id`, `uint32_t world_form_id`
  - `float pos[3]` (converted to metric PSP Y-up `(x, z, -y)` OR raw Gamebryo converted on load — store **metric PSP Y-up** `(x, y, z)` in `plgt` so runtime sorting/distance scoring needs zero unit conversion!)
  - `float radius_m` (Gamebryo `LIGH.DATA.radius * FNV_GB_UNIT_SCALE`, clamped `[1.5f, 36.0f]`)
  - `uint32_t color_abgr` (from `LIGH.DATA` RGBA converted to PSP ABGR8888)
  - `uint16_t flags` (`bit 0 = flicker`, `bit 1 = pulse`, `bit 2 = fire/warm`, `bit 3 = negative/shadow`), `uint16_t fade_q8` (fixed-point `fade * 256`, default `256` = `1.0`).
- Extracted in `esm_tool.c`: parse `LIGH` base definitions (`DATA` 24+ bytes: time, radius, RGB color, flags, fade) and match `REFR` records whose `NAME` resolves to a `LIGH` FormID (skipping deleted/disabled/negative/zero-radius editor lights).

### 5.2 Data-Driven Container & Leveled Loot (`data/world_loot.plut`)
- Magic: `FNVPSP_MAGIC_PLUT` (`"PLUT"`).
- Layout: `FnvPspPlutHeader` → `FnvPspLootItemDef[item_count]` (sorted by `form_id`) → `FnvPspLootContainer[cont_count]` (sorted by `form_id`, covers both `CONT` and `LVLI` records) → `FnvPspLootEntry[entry_count]`.
- `FnvPspLootItemDef` (68 bytes, 4-byte aligned — *Builder-check resolution #2*):
  - `uint32_t form_id`
  - `uint8_t item_kind` (`FnvItemKind`), `uint8_t chem_id` (`0xFF` if non-chem, else `0..8`), `uint8_t mine_id` (`0xFF` if non-mine, else `0..2`), `uint8_t weapon_class` (`FnvWeaponClass` for `WEAP`, or mapped armor catalog index `0..FNV_ARMOR_COUNT-1` for `ARMO`!)
  - `uint8_t ammo_kind` (`0=9mm, 1=5.56mm, 2=20ga, 3=MFC, 4=.308, 5=.45, 6=Explosive, 7=Melee`), `uint8_t crit_bonus`, `uint16_t clip_size`
  - `uint16_t ap_cost`, `uint16_t fire_ms` (fire interval in milliseconds, default `320`)
  - `char name[28]`
  - `int32_t value`, `int32_t stat_power` (base damage for `WEAP`, DT for `ARMO`, heal/effect for `ALCH`)
  - `uint16_t weight_q8` (`weight * 256`), `uint16_t flags`
- **Equip / Unlock Contract for Looted Retail `WEAP` & `ARMO` (*My Call*):**
  - Looted `WEAP` records export real ESM damage/clip/AP/class/ammo fields in `FnvPspLootItemDef` and dynamically unlock via `engine_unlock_weapon_ex()` (up to `MAX_WEAPONS = 48`) so any retail weapon found in a container is immediately equippable and playable!
  - Looted `ARMO` records store real DT in `stat_power` AND map to the closest matching visual archetype index (`0..FNV_ARMOR_COUNT-1`) in `weapon_class` (by canonical FormID/keyword/DT tier), storing that archetype index in `FnvInventoryItem.effect_power` so `engine_rpg.c` equips it directly without breaking existing armor rendering!
- `FnvPspLootContainer` (16 bytes): `form_id`, `first_entry`, `entry_count`, `flags` (`bit 0 = is_lvli`, `bit 1 = calc_from_all_levels`, `bit 2 = calc_each_item`, `chance_none` in high byte `[8..15]`).
- `FnvPspLootEntry` (12 bytes): `item_form_id` (may reference another `LVLI` up to recursion depth 4 or an item in `FnvPspLootItemDef`), `min_level` (uint16), `count` (uint16), `flags` (uint32).

### 5.3 Retail Distant Landscape LOD Index (`data/lod_index.plod`)
- Magic: `FNVPSP_MAGIC_PLOD` (`"PLOD"`).
- Layout: `FnvPspPlodHeader` → `FnvPspLodEntry[entry_count]` (sorted by `world_form_id`).
- `FnvPspLodEntry` (124 bytes, 4-byte aligned — *Builder-check resolution #3*): `uint32_t world_form_id`, `float center_x_m`, `float center_y_m`, `float center_z_m`, `float radius_m`, `float min_dist_m` (default `160.0f`), `float max_dist_m` (default `3600.0f`), `char model_path[96]` (matches `LoadedModel.rel_path[96]` so full Bethesda paths like `meshes/landscape/lod/wastelandnv/blocks/wastelandnv.level4.x-16.y-16.pmdl` and longer DLC worldspace paths never truncate!).
- Populated by `pipeline_main.c` during NIF conversion whenever a converted `.pmdl` resides under `meshes/landscape/lod/` (parsing Bethesda's `<worldname>.level<N>.x<gx>.y<gy>.nif` naming convention to map exact `world_form_id`, chunk center `(gx + 0.5*N) * 58.514m`, and bounds radius — plus fallback world-origin bounds when a filename uses custom LOD naming).

### 5.4 Dialogue & Quest `CTDA` Conditions (`data/dialogue.pdlg` v3)
- Extend `FnvPspPdlgHeader` with `uint32_t cond_count;` (header remains 4-byte aligned, 28 bytes).
- Extend `FnvPspDlgLine` with `uint32_t first_cond;` and `uint16_t cond_count; uint16_t cond_pad;` (trailing `FnvPspCtdaCond[cond_count]` table appended after `qlogs[]`).
- `FnvPspCtdaCond` (16 bytes):
  - `uint8_t comp_op` (`0=EQ, 1=NE, 2=GT, 3=GE, 4=LT, 5=LE`, `bit 4 = OR_NEXT`)
  - `uint8_t pad[1]`
  - `uint16_t func_id` (raw Bethesda CTDA function ID)
  - `float comp_val`
  - `int32_t param1`
  - `int32_t param2`
- Extracted directly from `INFO` `CTDA` subrecords in `esm_tool.c` (keeping the existing legacy `skill_id`/`skill_req` fast path populated too so all existing dialogue skill checks stay 100% compatible!).

---

## 6. Sony PSP-2000/3000 Hardware-Ceiling Engine Design (`v0.23.0`)

### 6.1 GE Hardware 8-Bone Vertex Skinning (`engine_assets.c`, `engine_gfx.c`, `engine_anim.c`)
- **Hardware Vertex Layout (`FnvPspHwSkinVertex`, 36 bytes):**
  ```c
  typedef struct FnvPspHwSkinVertex {
      uint8_t  weights[8]; /* PSP GE GU_WEIGHT_8BIT: 128 == 1.0f! */
      float    u, v;
      uint32_t color;
      int8_t   nx, ny, nz, pad;
      float    x, y, z;
  } FnvPspHwSkinVertex;
  ```
- **Exact `128 == 1.0f` Weight Normalization Helper (`anim_pack_ge_skin_verts()`):**
  - Portable C function compiled on BOTH host and PSP so unit tests verify exact byte layout and weight sum!
  - For each vertex `i` with `FnvPspSkinWeight { b0, b1, w0, w1 }` (`b0, b1 < 8`):
    - Zero `weights[0..7]`.
    - If `b0 == b1` or `w1 == 0`: `weights[b0] = 128u`.
    - Else: `uint8_t hw0 = (uint8_t)((w0 * 128u + 127u) / 255u);` `uint8_t hw1 = (uint8_t)(128u - hw0);` `weights[b0] = hw0; weights[b1] = hw1;`.
    - Guarantee `sum(weights[0..7]) == 128u` for every single vertex (zero 2× mesh explosion on PSP/PPSSPP!).
- **Runtime Load & Render Path:**
  - In `assets_load_pmdl_cached()` (when `m->skin_weights != NULL` and `m->hdr.vertex_count <= 4096u`), allocate `m->hw_skin_verts` (16-byte aligned), populate once via `anim_pack_ge_skin_verts()`, and on `TARGET_PSP` call `sceKernelDcacheWritebackRange(m->hw_skin_verts, vc * sizeof(FnvPspHwSkinVertex))`. Free in `engine_free_assets()` and LRU eviction!
  - In `draw_pmdl_character()`: when `m->hw_skin_verts != NULL`, call `anim_build_humanoid_bones()` once per character, upload all 8 matrices via `sceGuBoneMatrix(b, (const ScePspFMatrix4 *)bms[b])`, and submit `sceGumDrawArray(GU_TRIANGLES, GU_WEIGHT_8BIT | GU_WEIGHTS(8) | GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT | GU_VERTEX_32BITF | GU_INDEX_16BIT | GU_TRANSFORM_3D, ...)` directly against `m->hw_skin_verts` — **ZERO per-vertex CPU skinning loop and ZERO `sceGuGetMemory` skinned vertex copies per frame!**
  - Telemetry: track `s->perf_hw_skinned_draws` on the 3-Pipeline Perf Monitor (`HW-SKIN`).

### 6.2 All 4 GE Hardware Lights (`GU_LIGHT0..3`) + Retail `LIGH` + Specular & Muzzle Flashes
- **Per-Cell Light Streaming (`engine_assets.c`, `engine_world.c`):**
  - Load active cell lights from `cell_lights.plgt` into `s->cell_lights[MAX_CELL_LIGHTS]` (`MAX_CELL_LIGHTS = 32`) whenever entering an interior (`load_retail_interior_contents`) or streaming an exterior 3×3 ring (`world_stream_exterior_ring`).
- **Deterministic 4-Light Slot Selector (`gfx_select_active_lights()`):**
  - Portable C function (unit-tested on host!) that selects up to 3 dynamic point lights for `GU_LIGHT1..3` alongside `GU_LIGHT0` (sun/moon directional exterior or warm overhead interior directional):
    - **Priority 1 (`GU_LIGHT1`):** Pip-Boy wrist flashlight when `s->flashlight_on` is active; otherwise nearest active retail `LIGH` within `radius_m + 18.0f` of player.
    - **Priority 2 (`GU_LIGHT3`):** Dynamic gunfire muzzle flash (`s->muzzle_flash_timer > 0`) or active grenade/mine explosion flash (`s->blast_flash_timer > 0`) in warm orange-amber (`0xFF40B8FFu`); otherwise next nearest retail `LIGH`.
    - **Priority 3 (`GU_LIGHT2`):** Nearest remaining retail `LIGH` (with sinusoidal flicker/pulse modulation for fire/neon lights based on `s->time_sec` and `LIGH.flags`).
  - Attenuation formula: linear + quadratic `sceGuLightAtt(slot, 0.35f, 0.9f / radius_m, 1.8f / (radius_m * radius_m))` so point lights fall off smoothly within their exact ESM radius.
- **Hardware Lighting Surface Coverage & Specular Highlights (*Builder-check resolution #1 — My Call*):**
  - `GU_LIGHT0..3` covers **all retail `.pmdl` meshes** (characters, creatures, architecture, props, interiors), **1-pass baked `LAND` terrain tiles** (upgraded from 24-byte `TexVert` to 28-byte `TexNormVert` with upward/slope `int8_t nx, ny, nz, pad` normals — only `+6 KB` in the 512 KB display list for 3–4 visible cells!), and **water planes** (`draw_water_plane()` upgraded to `TexNormVert` so moonlight/sunlight specular gleams on Lake Mead & Virgin River!). Legacy fallback procedural boxes/room shells remain fast unlit `ColorVert` so fallback mode stays untouched and ultra-fast.
  - Enable `GU_DIFFUSE_AND_SPECULAR` on `GU_LIGHT0` + `sceGuSpecular(12.0f)` for metallic power armor/robots (`is_robo` or metal armors DT >= 14) and water planes (`style == 31` / Lake Mead / Virgin River), resetting specular color to `0x00000000u` for matte terrain/plaster/cloth so adobe walls never look plastic.

### 6.3 Safe-Bank Allegrex VFPU Acceleration (Banks 4–7 Only)
- Upgrade `psp_engine/src/psp_vfpu_math.h` so `TARGET_PSP` builds execute real Allegrex VFPU instructions strictly in **banks 4–7 (`S400..S733`, `C400..C730`)**:
  - `fnv_vfpu_sinf(float rad)` — `mtv -> vmul.s (2/pi) -> vsin.s S400, S400 -> mfv`
  - `fnv_vfpu_cosf(float rad)` — `mtv -> vmul.s (2/pi) -> vcos.s S400, S400 -> mfv`
  - `fnv_vfpu_sincosf(float rad, float *s, float *c)` — single `vrot.p C410, S400, [s, c]` (banks 4 only!)
  - `fnv_vfpu_sqrtf(float x)` / `fnv_vfpu_rsqrtf(float x)` — `vsqrt.s S400, S400` / `vrsq.s S400, S400`
  - `fnv_vfpu_dot3(const float a[3], const float b[3])` — `vdot.t S400, C410, C420` (strictly bank 4!)
  - Host builds keep identical bit-compatible `<math.h>` C implementations.
- **Mandatory Static ELF Audits (both enforced in Task 9 & CI):**
  1. `ELF AUDIT 1`: `0` user-mode `pspSdkLoadStartModule`, `0` `sceGuSendList`, `0` double-FPU ops.
  2. `ELF AUDIT 2`: `0` VFPU instructions touching banks 0–3 (`[CESM][0-3][0-3][0-3]`) in `engine_anim.o` and `engine_gfx.o`.
  3. `ELF AUDIT 3`: `>= 1` VFPU bank 4–7 instruction (`vsin.s|vcos.s|vsqrt.s|vrsq.s|vdot.t`) emitted in `engine_gfx.o` / `engine_world.o` confirming real hardware VFPU codegen is active!

### 6.4 Retail Distant Landscape LOD Streaming (`lod_index.plod`)
- `engine_world.c` loads up to `MAX_LOD_CHUNKS = 32` nearest entries for `s->active_world_form_id` from `lod_index.plod` whenever the player crosses a cell boundary (`world_stream_exterior_ring`).
- `engine_gfx.c` renders visible distant LOD `.pmdl` meshes in the `160 m..3,600 m` horizon band (before fog/near-ring geometry, with extended far plane `3800.0f` during the horizon pass and crisp Mojave atmospheric haze blending them seamlessly into the 3×3 active ring!).
- When no `lod_index.plod` chunks exist for the active worldspace (e.g. minimal fixture or legacy hub mode), falls back cleanly to the existing Rust skyline LOD silhouettes.

---

## 7. Deep Retail ESM RPG, Combat & Simulation Design (`v0.23.0`)

### 7.1 Expanded Retail Caps & 48 Canonical Perks (`fnv_decomp_bridge.h`, `engine_logic_bridge.c`)
- Raise caps cleanly:
  - `FNV_MAX_INVENTORY = 96` (up from 28)
  - `MAX_WEAPONS = 48` (up from 16)
  - `FNV_PERK_COUNT = 48` (up from 16; switch `FnvActorStats.perk_mask` from `uint32_t` to `uint64_t`!)
  - `FNV_ARMOR_COUNT = 28` (up from 12 — adding 16 iconic Mojave & DLC outfits: *Vault 34 Security*, *T-51b Power Armor*, *NCR Ranger Patrol Armor*, *Legion Centurion Armor*, *Great Khan Simple Armor*, *Van Graff Combat Armor*, *Brotherhood T-45d*, *Sierra Madre Security Armor*, *White Legs Outfit*, *Marked Men Tribal Armor*, *Riot Gear*, *Elite Riot Gear*, *Merc Grunt*, *Wasteland Doctor Fatigues*, *Benny's Suit*, *Vera's Outfit*)
  - `FNV_FACTION_COUNT = 12` (up from 7 — adding *Brotherhood of Steel*, *Followers of the Apocalypse*, *Freeside*, *Novac*, *White Glove Society*)
  - `MAX_LOADED_QUESTS = 64` (up from 32)
  - `MAX_DLG_CHOICES = 8` (up from 5)
- **32 New Canonical FNV Perks (Perks `16..47`, total 48 live mechanical perks):**
  - *Sniper*, *Finesse*, *Gunslinger*, *Shotgun Surgeon*, *Cowboy*, *Grunt*, *Laser Commander*, *Plasma Spaz*, *Demolition Expert*, *Hit the Deck*, *Super Slam*, *Piercing Strike*, *Unstoppable Force*, *Slayer*, *Strong Back*, *Pack Rat*, *Long Haul*, *Scrounger*, *Fortune Finder*, *Nerd Rage*, *Life Giver*, *Toughness Rank 2*, *Action Boy Rank 2*, *Math Wrath*, *Concentrated Fire*, *Center of Mass*, *Meltdown*, *Living Anatomy*, *Animal Friend*, *Robotics Expert*, *Light Touch*, *Terrifying Presence* — each wired directly into `fnv_calc_*` formulas (carry weight, DT, AP, V.A.T.S. accuracy/cost, weapon class damage bonuses, crit chance, explosive damage, HP max, vendor/loot rolls, melee knockdown/stagger, and `CTDA HasPerk` checks!).

### 7.2 Data-Driven Retail `CONT` & `LVLI` Container Loot (`world_loot.plut`)
- `esm_tool.c` parses `CONT` (`CNTO` item FormID + count), `LVLI` (`LVLO` level/item/count + `LVLD` chance_none + `LVLF` flags), and `ALCH`/`AMMO`/`WEAP`/`ARMO`/`MISC`/`KEYM` item definitions into `world_loot.plut`.
- On container interact (`engine_try_interact()` -> `loot_resolve_container_disk()`), resolves the container's `base_form_id` via O(log N) binary search in `world_loot.plut`, recursively expands any `LVLI` sublists (max depth 4, deterministic FNV-1a RNG seeded by `persist_key ^ player_level`, scaled by *Scrounger* / *Fortune Finder* perks!), adds up to 6 real retail items + caps to `s->inventory`, and announces the looted items in a crisp HUD banner!
- Falls back cleanly to legacy Mojave crate loot when `world_loot.plut` has no entry for a procedural crate.

### 7.3 Chems, Addiction, `Stealth Boy` & Deployable Landmines (`engine_chems.c`)
- **8 Iconic Chems (`FnvChemId` 0..7) + `Fixer` (8):**
  - `CHEM_JET` (+30 AP, 0.55× combat slow-mo for 20s, 15% addiction chance)
  - `CHEM_TURBO` (0.35× extreme slow-mo for 8s, 20% addiction chance)
  - `CHEM_PSYCHO` (+25% all weapon damage for 45s, 15% addiction chance)
  - `CHEM_BUFFOUT` (+2 STR, +3 END, +60 temp HP for 60s, 15% addiction chance)
  - `CHEM_MEDX` (+25% DR for 45s, 15% addiction chance)
  - `CHEM_MENTATS` (+2 PER, +2 INT, +2 CHA for 60s, 10% addiction chance)
  - `CHEM_STEALTH_BOY` (+75 stealth score + translucent 3D cloak tint on Courier 6 for 45s, 0% addiction)
  - `CHEM_HYDRA` (restores all crippled limbs over 30s, 15% addiction chance)
  - `CHEM_FIXER` (suppresses active withdrawal penalties for 120s; visiting any Doctor clears all addictions permanently!)
  - *Chemist* perk doubles active chem durations (`2.0×`)! `s->sim_time_scale` smoothly slows enemy movement/projectiles during `Jet`/`Turbo`!
- **Deployable Proximity Landmines (`MAX_MINES = 16`):**
  - `MINE_FRAG` (90 DMG, 4.5 m blast, heavy leg limb damage), `MINE_PULSE` (140 DMG vs robots/Securitrons, 5.0 m), `MINE_BOTTLECAP` (160 DMG, 5.5 m).
  - Placed from Pip-Boy `ITEMS` or quick-throw when mine weapon is equipped; arms after `1.2s`, triggers on hostile proximity (`< 2.2m`) with audible detonation + `GU_LIGHT3` blast flash + AoE limb & HP damage + `Demolition Expert` bonus; crouched player near a friendly/unexploded mine gets a `DISARM MINE` prompt!

### 7.4 Enemy 6-Limb Crippling & True Light/Noise Stealth Evaluator
- **Enemy Limb Crippling (`engine_vats.c`, `engine_world.c`):**
  - Initialize `fnv_limbs_init(&e->stats)` on every spawned `ActorEntity` (both procedural and retail `ACHR`/`ACRE`).
  - V.A.T.S. body-part hits and hipfire shots damage `e->stats.limb_cnd[part]` (scaled by weapon damage & *Center of Mass* / *Shotgun Surgeon*); when a limb hits `0`, emit a crisp banner (`ENEMY RIGHT LEG CRIPPLED!`):
    - **Leg crippled (`L_LEG` or `R_LEG` == 0):** Enemy movement/chase speed halved (`0.50×`).
    - **Arm crippled (`L_ARM` or `R_ARM` == 0):** Enemy weapon accuracy halved & stagger triggered.
    - **Head crippled (`HEAD` == 0):** Immediate heavy stagger + `1.35×` incoming damage vulnerability.
- **True Light/Noise Stealth Evaluator (`world_eval_stealth_state()`):**
  - Portable helper combining:
    1. Ambient daylight brightness (`game_hour`) + active nearby retail `LIGH` illumination at `player_pos` + `+40` penalty if `flashlight_on`.
    2. Player movement speed (`0` if still, scaled down by crouch & zeroed by *Silent Running* perk).
    3. `sneak_skill`, `-75` stealth bonus when `Stealth Boy` active, and silent firing when weapon has `FNV_WMOD_BARREL` (silencer).
    4. Hostile distance + facing cone (`dot(enemy_fwd, dir_to_player)`).
  - Drives `[HIDDEN]` (0), `[CAUTION]` (1), `[DANGER]` (2), enemy detection range, and `2.0×` Sneak Attack Criticals!

### 7.5 Companion Inventory & Equipment Sharing (`engine_companions.c`, `engine_ui.c`)
- Each `CompanionMember` gains `FnvInventoryItem gear[MAX_COMP_ITEMS]` (`MAX_COMP_ITEMS = 12`), `int gear_count`, `int equipped_armor_dt`, `int equipped_weap_dmg`, `char equipped_weap_name[28]`.
- **Companion Wheel Trade Entry (*Builder-check resolution #4 — My Call*):** Keep all 8 existing Companion Wheel slices (`0..7`) and `[TRI]` (Switch Partner) / `[RLD]` (Exit) untouched, and bind **`[L]` (`in->vats_pressed`, currently unbound in `companion_wheel_update()`)** to toggle directly into the **Trade Gear (`[L] TRADE GEAR`)** sub-panel! Inside Trade Gear, `D-Pad/Nub` selects items, `[X]/[R]` transfers between Courier and companion (automatically equipping the highest-DT armor and highest-damage weapon placed in the companion's pack and honoring companion carry weight `150 + STR*10`), and `[L]`/`[RLD]` returns to the Wheel. Persisted cleanly in Save v12.

### 7.6 Runtime Retail ESM `CTDA` Condition Evaluator (`engine_ctda.c`, `engine_dialogue.c`)
- Dedicated portable module `psp_engine/src/engine_ctda.c` implementing `ctda_eval_conditions(const EngineState *s, const ActorEntity *speaker, const FnvPspCtdaCond *conds, int count)`:
  - Supports all 6 Bethesda comparison operators (`==, !=, >, >=, <, <=`) and Bethesda's `OR` chaining flag (`comp_op & 0x10`) with exact AND/OR precedence!
  - Implements **10 core retail FNV opcodes**:
    - `14` (`GetActorValue`) & `449` (`GetPermActorValue`): maps all 7 S.P.E.C.I.A.L., all 13 skills, HP, AP, Karma, Rads!
    - `47` (`GetItemCount`): counts matching `form_id` in `s->inventory` & `s->weapons[]`!
    - `58` (`GetStage`): returns current stage of quest `param1` in `s->quests[]`!
    - `46` (`GetDead`): returns `1` if `world_mem_is_dead(s, param1)`!
    - `72` (`GetIsID`): matches `speaker->ref_form_id` / `base_form_id`!
    - `448` (`HasPerk`): checks `fnv_has_perk` via canonical perk FormID mapping table!
    - `74` (`GetGlobalValue`): reads tracked Mojave global variables (game hour, game day, hardcore mode, star caps, platinum chip)!
    - `365` (`GetReputation`): reads Fame/Infamy for faction `param1`!
    - `64` (`GetFactionRank`): checks faction disguise / standing!
    - Unknown opcodes fail open (`1`) for non-blocking flavor lines so partial retail ESM mods never lock out conversations!
- Wired directly into `dialogue_load_pdlg()` (loading the v3 `FnvPspCtdaCond[]` table) and `dialogue_open_for_actor()` (filtering retail `INFO` responses through `ctda_eval_conditions()` before injecting into the speaker's choice list!).

---

## 8. Pipeline, Builders, Controls Guide & Release Packaging (`v0.23.0`)

- **Version Bump to `0.23.0` Everywhere:** `common/fnvpsp_formats.h`, `psp_engine/Makefile`, `psp_rust_core/Cargo.toml` & `lib.rs`, `macos_app/Sources/{ContentView,PipelineRunner}.swift`, `desktop_builder/fnv_psp_builder.py`, `scripts/{build_app.sh,build_linux.sh,build_windows.ps1,export_release.sh,make_controls_guide_pdf.py}`, `docs/ROADMAP.md`, `README.md`.
- **Pipeline (`pipeline_main.c`, `esm_tool.c`):**
  - Emit `cell_lights.plgt`, `world_loot.plut`, `lod_index.plod`, and `dialogue.pdlg` v3 during normal builds AND `--self-test` (expanding the synthetic self-test fixture with sample `LIGH`, `CONT`+`LVLI`, `ALCH`, `CTDA`, and `meshes/landscape/lod/` NIFs!).
  - Preserve deterministic BSA load order, BGRA8888 DDS, non-POT top-left UI sprite padding, 16-submesh NIF v34, `-bf 0` `.mps`+`.mp3` cutscenes, Hybrid `<1.8 GB` (`1792 MiB`) loose-file splitter, and `edram_4mb_prx` default OFF.
- **Controls Guide PDF (`docs/FNV_PSP_Controls_Guide.pdf`):** Regenerated for `v0.23.0` adding Chems/Stealth Boy usage, Landmines & Disarm, Companion Gear Trade, Enemy Limb Crippling, and the updated 3-Pipeline Hardware Perf Monitor (`HW-SKIN`, `LIGH`, `LOD`, `VFPU`).

---

## 9. Verification & Static Hardware Audit Contract

Every task follows strict TDD (RED → GREEN → full suite):
1. **Format v3 & Save v12 Contract Tests (`tests/test_v23_formats.c`):** Struct sizes, 4-byte alignment, v3 magic constants, `128 == 1.0f` hardware skin weight packing (`sum == 128`), stale v2 data & Save v11 rejection.
2. **Pipeline v3 Extraction Tests (`tests/test_v23_pipeline_esm.c`):** Synthetic ESM parsing `LIGH` -> `cell_lights.plgt`, `CONT`+`LVLI`+`ALCH` -> `world_loot.plut`, `INFO` `CTDA` -> `dialogue.pdlg` v3, `meshes/landscape/lod/` -> `lod_index.plod`, plus `--self-test` E2E verification.
3. **PSP Hardware Subsystem Tests (`tests/test_v23_hw_gfx.c`):** `anim_pack_ge_skin_verts()` exact weight/stride verification, `gfx_select_active_lights()` 4-light priority & flicker/muzzle-flash selection, `lod_index.plod` distance band filtering, and safe-bank VFPU math accuracy on host.
4. **Deep RPG, Combat & `CTDA` Tests (`tests/test_v23_rpg_ctda.c`):** All 48 perks (`uint64_t` bitmask), 28 armors, 12 factions, 96 inventory items, recursive `CONT`/`LVLI` loot expansion, all 8 chems + addiction + `Fixer` + `Jet`/`Turbo` time-scale, landmine arm/trigger/disarm, enemy 6-limb crippling (speed/accuracy/stagger), light/noise stealth calculation, companion inventory transfer/auto-equip, all 10 `CTDA` opcodes + AND/OR precedence, and Save v12 round-trip!
5. **Builder & Roadmap Parity Tests (`tests/test_v22_exporter_and_builders.py` updated for `v0.23.0`):** Confirms `0.23.0` across all 3 builders, PDF guide, Hybrid `<1.8 GB` split, and synced `v0.23.0 → v1.0.0` roadmap rows.
6. **All Legacy & `v0.22.0` Regression Suites** (updated cleanly for `FNVPSP_FMT_VERSION = 3u` & `FNV_SAVE_VERSION = 12u`) + Rust `cargo test --lib` MUST stay 100% green on both macOS and Linux CI.
7. **Target PSP MIPS32 Build & 3 Mandatory Static ELF Audits:**
   - `make -C psp_engine clean all` -> `0` `psp-gcc` warnings.
   - `ELF AUDIT 1 (PRX / sceGuSendList / double-FPU)` == **`0`**.
   - `ELF AUDIT 2 (VFPU bank 0–3 in anim/gfx)` == **`0`**.
   - `ELF AUDIT 3 (VFPU bank 4–7 active in engine_gfx.o / engine_world.o)` **`> 0`**.
8. **Release & CI Gate:** `8/8` assets live on GitHub Release `v0.23.0`, green `build-linux` and `build-windows` CI runs.

---

## 10. What Is Left to the Builder

- Exact perk FormID ↔ `FnvPerkId` lookup table mappings in `engine_ctda.c` (using canonical `FalloutNV.esm` Perk FormIDs).
- Exact UI layout coordinates on the 480×272 screen for the Companion Trade sub-panel, Chem active timers HUD strip, and expanded 48-perk scrolling list in Level-Up / Pip-Boy.
- Exact LOD chunk filename regex/parser tolerance for Bethesda DLC worldspace LOD filenames (`nvdlc01..04`).
- Exact Pip-Boy `ITEMS` scrolling window pagination for 96 inventory slots and 48 weapons.
