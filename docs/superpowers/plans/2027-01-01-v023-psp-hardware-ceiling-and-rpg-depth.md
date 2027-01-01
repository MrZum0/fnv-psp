# Fallout: New Vegas PSP `v0.23.0` Hardware Ceiling & Deep Retail RPG Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Implement `v0.23.0` on `MrZum0/fnv-psp` (Format v3 + Save v12) combining Sony PSP-2000/3000 hardware-ceiling upgrades (GE 8-bone hardware skinning, 4-light retail ESM `LIGH` + `GU_SPECULAR` + muzzle flash, safe-bank VFPU banks 4–7, retail distant landscape LODs) with deep retail ESM RPG/simulation systems (data-driven `CONT`/`LVLI` loot, 48 perks, 28 armors, 48 weapons, 96 inventory slots, 12 factions, 64 quests, 8 chems + addiction + Stealth Boy, landmines, enemy 6-limb crippling, real light/noise stealth, companion inventory trade, and runtime ESM `CTDA` evaluator), synchronize the full `v0.23.0 → v1.0.0` hardware-maxed roadmap across docs and builders, and publish `v0.23.0` (`8/8` assets, green Linux & Windows CI).

**Architecture:** Clean Format v3 (`FNVPSP_FMT_VERSION = 3u`) + Save v12 (`FNV_SAVE_VERSION = 12u`) extending our verified `legacy-v0` / `v0.22.0` C + Rust (`psp_rust_core`) hybrid engine with three new cell/FormID-indexed binary files (`cell_lights.plgt`, `world_loot.plut`, `lod_index.plod`), `dialogue.pdlg` v3 `CTDA` conditions, and two focused new engine modules (`engine_chems.c` and `engine_ctda.c`) while preserving the exact 13-symbol Rust O32 trampoline and zero-black-screen boot architecture.

**Tech Stack:** C11 (`clang` arm64 / `gcc` Linux / MSYS2 UCRT64 Windows / `psp-gcc` MIPS32 Allegrex), `no_std` Rust (`mipsel-sony-psp`), SwiftUI (`macos_app`), Python 3.9+ / Tkinter (`desktop_builder`, `scripts/psp_image_export.py`, `scripts/make_controls_guide_pdf.py`), GitHub Actions CI.

**Spec:** `docs/superpowers/specs/2027-01-01-v023-psp-hardware-ceiling-and-rpg-depth-design.md`

## Global Constraints

- Version: `FNVPSP_VERSION_MAJOR = 0`, `FNVPSP_VERSION_MINOR = 23`, `FNVPSP_VERSION_PATCH = 0`, `FNVPSP_FMT_VERSION = 3u`, `FNV_SAVE_VERSION = 12u`.
- Zero Black Screen: `0` user-mode `pspSdkLoadStartModule` calls, `0` `sceGuSendList` calls, `0` double-precision FPU instructions (`ELF AUDIT 1 == 0`), `0` VFPU bank 0–3 touches in `engine_anim.o`/`engine_gfx.o` (`ELF AUDIT 2 == 0`), `>= 1` safe-bank VFPU bank 4–7 instruction active (`ELF AUDIT 3 > 0`), Frame 0 drawn before asset I/O, `edram_4mb_prx` default OFF in all 3 builders.
- Hardware Skinning Invariant: `GU_WEIGHT_8BIT | GU_WEIGHTS(8)` normalizes each vertex's 8 weights so `sum(weights[0..7]) == 128u` (`128 == 1.0f` on PSP GE hardware) and calls `sceKernelDcacheWritebackRange()` once at `.pmdl` load time.
- Binary Hygiene: All new Format v3 structs are 4-byte aligned; `FnvPspLodEntry.model_path` is `96` bytes (`124` B struct); `FnvPspLootItemDef` is `68` bytes with real ESM weapon/armor fields; stale v2 data and Save v11 are rejected cleanly with banners.
- Legal & Personal Copy: Zero copyrighted Bethesda/Obsidian assets committed or distributed; WIP + MIT + AI-powered disclaimers retained; preserve the user's personal `README.md` note verbatim (`"Thanks to everyone who's been taking a look at this project..."`).
- Compatibility: Python scripts must run on macOS Python 3.9 (`from __future__ import annotations`), host C tests must compile warning-free under `-Wall -Wextra -Werror` on both macOS `clang` and Linux `gcc` (checking all `fread`/`fwrite`/`system` returns), and `psp-gcc` must compile with `0` warnings.
- RAM Budget: Total `EngineState` + static buffers growth for `v0.23.0` stays `< 256 KB` inside the 62 MB PSP user heap.

## Review Focus

1. **GE Hardware Skinning Weight Overflow or Out-of-Range Bone Indices (`b0/b1 >= 8`, `w0+w1 != 255`):** Bad NIF weights must clamp bone indices to `[0..7]` and normalize `sum(weights[0..7]) == 128u` so characters never explode to 2× scale or corrupt adjacent vertex fields on PSP/PPSSPP — pinned in Task 3 (`tests/test_v23_hw_gfx.c`).
2. **Cyclic or Deeply Nested `LVLI` Leveled Lists in `world_loot.plut`:** A Bethesda or mod `LVLI` cycle (`A -> B -> A`) must terminate cleanly at recursion depth 4 without stack overflow or infinite loop — pinned in Task 4 (`tests/test_v23_loot_chems_mines.c`).
3. **`Jet`/`Turbo` Slow-Mo `sim_time_scale` Expiry & Non-Combat Isolation:** Slow-mo must slow combat/enemy simulation (`enemy_dt = dt * sim_time_scale`) while chem timers tick in real time and `sim_time_scale` cleanly resets to `1.0f` when `Jet`/`Turbo` expires — pinned in Task 4 (`tests/test_v23_loot_chems_mines.c`).
4. **Mixed `AND`/`OR` `CTDA` Chains & Unknown Retail Opcodes:** Bethesda `OR`-chained condition groups must evaluate with exact precedence and unknown opcodes must fail open (`1`) so modded or DLC dialogue never locks out — pinned in Task 5 (`tests/test_v23_combat_comp_ctda.c`).
5. **VFPU Bank 0–3 Isolation Under `psp-gcc -O2` & Coherent Cache Flush:** Hardware VFPU helpers in `psp_vfpu_math.h` must emit strictly bank 4–7 registers (`S400..S733` / `C400..C730`) verified by `psp-objdump` (`ELF AUDIT 2 == 0`, `ELF AUDIT 3 > 0`), and `hw_skin_verts` must flush dcache on load — pinned in Task 3 & Task 7.

---

## File Map

- **Shared Binary Formats & RPG Core:**
  - Modify: `common/fnvpsp_formats.h` (Format v3, `PLGT`, `PLUT`, `PLOD`, `PDLG` v3 `FnvPspCtdaCond`, `FnvPspHwSkinVertex`)
  - Modify: `fnv_decomp_bridge/fnv_decomp_bridge.h` (raised caps, `uint64_t perk_mask`, 48 perks, 28 armors, 12 factions, `FnvChemId`, `FnvMineKind`)
  - Modify: `psp_engine/src/engine_logic_bridge.c` (48 perk effects/names/descs, 28 armors, 12 factions, carry/DT/AP/damage/VATS/loot hooks)
- **Pipeline v3 Extractors:**
  - Modify: `pipeline_core/pipeline.h`, `pipeline_core/esm_tool.c`, `pipeline_core/pipeline_main.c` (`LIGH` -> `cell_lights.plgt`, `CONT`/`LVLI`/`ALCH`/`AMMO`/`WEAP`/`ARMO` -> `world_loot.plut`, `INFO` `CTDA` -> `dialogue.pdlg` v3, `meshes/landscape/lod/` -> `lod_index.plod`, expanded `--self-test`)
- **PSP Hardware Engine:**
  - Modify: `psp_engine/src/psp_vfpu_math.h` (safe-bank VFPU banks 4–7 only)
  - Modify: `psp_engine/src/engine_types.h`, `psp_engine/src/engine_anim.c`, `psp_engine/src/engine_assets.c`, `psp_engine/src/engine_gfx.c`, `psp_engine/src/engine_world.c`, `psp_engine/src/engine_save.c`, `psp_engine/src/engine_vats.c`, `psp_engine/src/engine_companions.c`, `psp_engine/src/engine_dialogue.c`, `psp_engine/src/engine_rpg.c`, `psp_engine/src/engine_ui.c`, `psp_engine/Makefile`
  - Create: `psp_engine/src/engine_chems.c`, `psp_engine/src/engine_ctda.c`
  - Modify: `psp_rust_core/Cargo.toml`, `psp_rust_core/src/lib.rs` (bump banner/version to `0.23.0`, preserving exact 13-symbol O32 ABI)
- **Roadmap, Builders, PDF & CI:**
  - Modify: `docs/ROADMAP.md`, `README.md`, `macos_app/Sources/{ContentView,PipelineRunner}.swift`, `desktop_builder/fnv_psp_builder.py`, `scripts/{build_app.sh,build_linux.sh,build_windows.ps1,export_release.sh,make_controls_guide_pdf.py}`, `docs/FNV_PSP_Controls_Guide.pdf`, `.github/workflows/build-cross-platform.yml`
- **Tests:**
  - Create: `tests/test_v23_formats.c`, `tests/test_v23_pipeline_esm.c`, `tests/test_v23_hw_gfx.c`, `tests/test_v23_loot_chems_mines.c`, `tests/test_v23_combat_comp_ctda.c`
  - Update for v3/v12/0.23.0: `tests/test_v22_formats.c`, `tests/test_v22_world_save.c`, `tests/test_v22_exporter_and_builders.py`, `tests/test_engine_and_pipeline.c`

---

### Task 1: Format v3 Binary Contracts, Expanded RPG Core (48 Perks / 28 Armors / 12 Factions) & Save v12

**Files:**
- Modify: `common/fnvpsp_formats.h`
- Modify: `fnv_decomp_bridge/fnv_decomp_bridge.h`
- Modify: `psp_engine/src/engine_logic_bridge.c`
- Modify: `psp_engine/src/engine_types.h`
- Modify: `psp_engine/src/engine_save.c`
- Modify: `psp_engine/src/engine_world.c` (update stale-version banner string to `v0.23.0` + init new fields)
- Modify: `tests/test_v22_formats.c`, `tests/test_v22_world_save.c` (update version assertions to `FNVPSP_FMT_VERSION` / `v12`)
- Test: `tests/test_v23_formats.c`

**Interfaces:**
- Consumes: Existing `v0.22.0` binary contracts & `fnv_decomp_bridge.h` API.
- Produces:
  - `FNVPSP_FMT_VERSION = 3u`, `FNVPSP_MAGIC_PLGT`, `FNVPSP_MAGIC_PLUT`, `FNVPSP_MAGIC_PLOD`
  - `FnvPspPlgtHeader`, `FnvPspLightSpan`, `FnvPspPointLight` (36 B)
  - `FnvPspPlutHeader`, `FnvPspLootItemDef` (68 B), `FnvPspLootContainer` (16 B), `FnvPspLootEntry` (12 B)
  - `FnvPspPlodHeader`, `FnvPspLodEntry` (124 B, `model_path[96]`)
  - `FnvPspCtdaCond` (16 B) + `FnvPspPdlgHeader.cond_count` + `FnvPspDlgLine.{first_cond, cond_count}`
  - `FnvPspHwSkinVertex` (36 B)
  - `FNV_MAX_INVENTORY = 96`, `MAX_WEAPONS = 48`, `FNV_PERK_COUNT = 48` (`uint64_t perk_mask`), `FNV_ARMOR_COUNT = 28`, `FNV_FACTION_COUNT = 12`, `MAX_LOADED_QUESTS = 64`, `MAX_DLG_CHOICES = 8`
  - `FnvChemId` (0..8), `FnvMineKind` (0..2), `ActiveChemEffect`, `PlacedMine`, `MAX_CELL_LIGHTS = 32`, `MAX_LOD_CHUNKS = 32`, `MAX_MINES = 16`, `MAX_COMP_ITEMS = 12`
  - `FNV_SAVE_VERSION = 12u` (`save_write_slot` / `save_read_slot` cleanly rejecting Save v11).

- [ ] **Step 1: Write failing test `tests/test_v23_formats.c`**

Assert:
- `FNVPSP_VERSION_MINOR == 23`, `FNVPSP_FMT_VERSION == 3u`
- `sizeof(FnvPspPointLight) == 36u`, `sizeof(FnvPspLootItemDef) == 68u`, `sizeof(FnvPspLootContainer) == 16u`, `sizeof(FnvPspLootEntry) == 12u`, `sizeof(FnvPspLodEntry) == 124u`, `sizeof(FnvPspCtdaCond) == 16u`, `sizeof(FnvPspHwSkinVertex) == 36u`, all `% 4u == 0u`
- `FNV_MAX_INVENTORY == 96`, `MAX_WEAPONS == 48`, `FNV_PERK_COUNT == 48`, `FNV_ARMOR_COUNT == 28`, `FNV_FACTION_COUNT == 12`, `MAX_LOADED_QUESTS == 64`, `MAX_DLG_CHOICES == 8`
- All 48 perks (`0..47`) have non-empty names/descriptions, `fnv_grant_perk` sets bits above 31 (`FNV_PERK_MELTDOWN`, `FNV_PERK_TERRIFYING_PRESENCE`) in `uint64_t perk_mask`, and perk bonuses affect `fnv_calc_carry_weight` (*Strong Back*), `fnv_calc_max_hp` (*Life Giver*), `fnv_calc_effective_dt` (*Toughness Rank 2*), `fnv_calc_max_ap` (*Action Boy Rank 2*), and `fnv_calc_weapon_eff_damage` (*Cowboy*/*Grunt*/*Laser Commander*/*Shotgun Surgeon*)
- All 28 armors (`0..27`) and 12 factions (`0..11`) return valid names/DTs
- Save v12 round-trips 64-bit `perk_mask` (bit 47 set), 40+ inventory items, companion gear, chem addiction mask, and rejects a crafted Save v11 header with `"INCOMPATIBLE SAVE V11"`.

- [ ] **Step 2: Run test to verify RED**

Run: `cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ifnv_decomp_bridge -Ipsp_engine/src -Ipsp_rust_core/include tests/test_v23_formats.c psp_engine/src/engine_*.c psp_rust_core/target/release/libfnv_psp_rs.a -lm -lpthread -o /tmp/t23_fmt && /tmp/t23_fmt`
Expected: FAIL (missing Format v3 structs / `FNVPSP_VERSION_MINOR != 23` / `FNV_PERK_COUNT != 48`).

- [ ] **Step 3: Implement Format v3 structs, expanded RPG core, `EngineState` v3 fields & Save v12**

1. `common/fnvpsp_formats.h`: bump `FNVPSP_VERSION_MINOR` to `23`, `FNVPSP_FMT_VERSION` to `3u`, add `PLGT`, `PLUT`, `PLOD` magics & structs, extend `FnvPspPdlgHeader`/`FnvPspDlgLine` with `FnvPspCtdaCond`, and add `FnvPspHwSkinVertex`.
2. `fnv_decomp_bridge/fnv_decomp_bridge.h` + `psp_engine/src/engine_logic_bridge.c`: raise caps (`96/48/48/28/12`), change `perk_mask` to `uint64_t` (using `1ULL << (unsigned)perk`), define all 48 perks (`FnvPerkId`), 28 armors, 12 factions, `FnvChemId`, `FnvMineKind`, and wire all 32 new perk formulas cleanly into `fnv_calc_*`.
3. `psp_engine/src/engine_types.h` + `psp_engine/src/engine_save.c` + `psp_engine/src/engine_world.c`: add `ActiveChemEffect`, `PlacedMine`, `CompanionMember.gear[MAX_COMP_ITEMS]`, `LoadedModel.hw_skin_verts`, `EngineState.{cell_lights, lod_chunks, active_chems, chem_addiction_mask, fixer_timer, sim_time_scale, mines, muzzle_flash_timer, blast_flash_timer, perf_hw_skinned_draws}`, bump `FNV_SAVE_VERSION = 12u` with strict count clamping & Save v11 rejection, and update stale data banner to `v0.23.0`.
4. Update `tests/test_v22_formats.c` & `tests/test_v22_world_save.c` version checks (`0.23.0` / `FNVPSP_FMT_VERSION` / Save v11->v12 rejection) so existing regression suites stay aligned.

- [ ] **Step 4: Run tests to verify GREEN**

Run: `cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ifnv_decomp_bridge -Ipsp_engine/src -Ipsp_rust_core/include tests/test_v23_formats.c psp_engine/src/engine_*.c psp_rust_core/target/release/libfnv_psp_rs.a -lm -lpthread -o /tmp/t23_fmt && /tmp/t23_fmt && cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon tests/test_v22_formats.c -o /tmp/t22_fmt && /tmp/t22_fmt`
Expected: `ALL V23 FORMAT, 48-PERK & SAVE V12 TESTS PASSED` and `ALL V22 FORMAT CONTRACT TESTS PASSED`.

- [ ] **Step 5: Commit**

```bash
git add common/fnvpsp_formats.h fnv_decomp_bridge/fnv_decomp_bridge.h psp_engine/src/engine_logic_bridge.c psp_engine/src/engine_types.h psp_engine/src/engine_save.c psp_engine/src/engine_world.c tests/test_v23_formats.c tests/test_v22_formats.c tests/test_v22_world_save.c
git commit -m "feat(v0.23.0): add Format v3 contracts, 48 perks, 28 armors, 12 factions & Save v12"
```

---

### Task 2: Pipeline v3 Extraction — Retail `LIGH`, `CONT`/`LVLI`/`ALCH`, `CTDA` & Landscape LODs

**Files:**
- Modify: `pipeline_core/pipeline.h` (add `lights_indexed`, `loot_containers`, `loot_items`, `ctda_conditions`, `lod_meshes` to `PipelineStats`)
- Modify: `pipeline_core/esm_tool.c` (`LIGH` -> `cell_lights.plgt`, `CONT`/`LVLI`/`ALCH`/`AMMO`/`WEAP`/`ARMO` -> `world_loot.plut`, `INFO` `CTDA` -> `dialogue.pdlg` v3)
- Modify: `pipeline_core/pipeline_main.c` (`meshes/landscape/lod/*.nif` -> `lod_index.plod` with `model_path[96]`, expand `--self-test` synthetic fixture)
- Test: `tests/test_v23_pipeline_esm.c`

**Interfaces:**
- Consumes: Task 1 Format v3 structs (`FnvPspPointLight`, `FnvPspLootItemDef`, `FnvPspLootContainer`, `FnvPspLootEntry`, `FnvPspLodEntry`, `FnvPspCtdaCond`).
- Produces: Binary files `data/cell_lights.plgt`, `data/world_loot.plut`, `data/lod_index.plod`, and `data/dialogue.pdlg` v3 emitted by `esm_build_index_ex()` and `fnv-pipeline`.

- [ ] **Step 1: Write failing test `tests/test_v23_pipeline_esm.c`**

Build a synthetic ESM containing:
- `LIGH` base (`radius=560` -> `8.0m`, orange RGB, flicker flag) placed via `REFR` in interior `0x00104C1C` and exterior `WastelandNV` `(0, 0)`, plus a deleted `LIGH` `REFR` (must be skipped!) and a DLC override `LIGH` (last plugin wins!)
- `WEAP` (`9mm Pistol`, damage 18, clip 13), `ARMO` (`NCR Ranger Armor`, DT 15), `ALCH` (`Jet` chem -> `chem_id == CHEM_JET`), `WEAP` (`Frag Mine` -> `mine_id == MINE_FRAG`), `LVLI` (`0x00700001` referencing `Jet` + `9mm Pistol`, `chance_none=0`), and `CONT` (`0x00700002` containing `LVLI 0x00700001` + `NCR Ranger Armor`)
- `DIAL` + `INFO` carrying two `CTDA` subrecords (`GetStage(0x00100001) >= 20` OR `GetActorValue(Speech) >= 50`)
- Run `esm_build_index_ex()` and verify `cell_lights.plgt`, `world_loot.plut`, and `dialogue.pdlg` v3 headers, counts, sorting, exact metric light pos/radius/color, `WEAP`/`ARMO`/`ALCH`/`MINE` fields, and `CTDA` opcodes/flags.
- Run `./pipeline_core/fnv-pipeline --self-test --out /tmp/fnv23_st` and verify `cell_lights.plgt`, `world_loot.plut`, `lod_index.plod` (with `model_path` > 64 chars intact!), and `dialogue.pdlg` v3 all exist with `version == 3u`.

- [ ] **Step 2: Run test to verify RED**

Run: `make -C pipeline_core clean all && cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ipipeline_core tests/test_v23_pipeline_esm.c pipeline_core/esm_tool.c pipeline_core/tex_tool.c -lz -lm -o /tmp/t23_esm && /tmp/t23_esm`
Expected: FAIL (`cell_lights.plgt` not emitted).

- [ ] **Step 3: Implement Format v3 extractors in `esm_tool.c` and `pipeline_main.c`**

1. `esm_tool.c`:
   - Parse `LIGH` base records (`DATA` 24+ bytes: time, radius, RGBA, flags, fade) with deterministic DLC override dedup; on `REFR`, if `NAME` hits a `LIGH` record (non-deleted/disabled, `radius > 0`), emit metric PSP Y-up `FnvPspPointLight`, sort by `(world_form_id, cell_form_id)`, build `FnvPspLightSpan[]`, and write `cell_lights.plgt`.
   - Parse `CONT` (`CNTO`), `LVLI` (`LVLO`, `LVLD`, `LVLF`), and item definitions (`WEAP` `DATA`/`DNAM`, `ARMO` `DATA`/`DNAM`, `ALCH`, `AMMO`, `MISC`, `KEYM`), classify canonical chems (`chem_id`) & landmines (`mine_id`) & armor archetype indices (`0..27`), deduplicate by `form_id` (DLC wins), sort, and write `world_loot.plut`.
   - Capture every `INFO` `CTDA` subrecord (operator byte + `OR` bit `0x01` mapped to `comp_op & 0x10`, `comp_val`, `func_id`, `param1`, `param2`) into `ib.ctdas[]`, link `FnvPspDlgLine.{first_cond, cond_count}`, and write `dialogue.pdlg` v3.
2. `pipeline_main.c`:
   - During NIF pass, detect `.pmdl` paths under `meshes/landscape/lod/` or `meshes/lod/`, parse `<world>.level<N>.x<gx>.y<gy>` into `FnvPspLodEntry` (`model_path[96]`), sort by `world_form_id`, and write `lod_index.plod`.
   - Expand `selftest-fixture` generator to include `LIGH`, `CONT`+`LVLI`+`ALCH`, `INFO` `CTDA`, and a 72+ char `meshes/landscape/lod/wastelandnv/blocks/wastelandnv.level4.x-16.y-16.nif` LOD mesh so `--self-test` verifies every v3 artifact end to end.

- [ ] **Step 4: Run tests to verify GREEN**

Run: `make -C pipeline_core clean all && cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ipipeline_core tests/test_v23_pipeline_esm.c pipeline_core/esm_tool.c pipeline_core/tex_tool.c -lz -lm -o /tmp/t23_esm && /tmp/t23_esm && cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ipipeline_core tests/test_v22_esm_tex.c pipeline_core/bsa_tool.c pipeline_core/esm_tool.c pipeline_core/tex_tool.c -lz -lm -o /tmp/t22_esm && /tmp/t22_esm && rm -f pipeline_core/fnv-pipeline`
Expected: `ALL V23 PIPELINE V3 EXTRACTION TESTS PASSED` and `ALL V22 ESM, TXST, BGRA & LAND SPLAT TESTS PASSED`.

- [ ] **Step 5: Commit**

```bash
git add pipeline_core/pipeline.h pipeline_core/esm_tool.c pipeline_core/pipeline_main.c tests/test_v23_pipeline_esm.c
git commit -m "feat(v0.23.0): extract LIGH, CONT/LVLI loot, CTDA conditions & landscape LODs into Format v3"
```

---

### Task 3: PSP Hardware Ceiling — GE 8-Bone Skinning, 4-Light `LIGH` + Specular, Safe VFPU Banks 4–7 & Distant LODs

**Files:**
- Modify: `psp_engine/src/psp_vfpu_math.h` (real PSP VFPU inline asm strictly in banks 4–7: `S400..S733` / `C400..C730`)
- Modify: `psp_engine/src/engine_anim.c` (`anim_pack_ge_skin_verts()`)
- Modify: `psp_engine/src/engine_assets.c` (build `m->hw_skin_verts` + `sceKernelDcacheWritebackRange`, `assets_load_cell_lights_disk()`, `assets_load_lod_entries_disk()`)
- Modify: `psp_engine/src/engine_gfx.c` (`sceGuBoneMatrix(0..7)` + `GU_WEIGHT_8BIT | GU_WEIGHTS(8)` in `draw_pmdl_character()`, `gfx_select_active_lights()` driving `GU_LIGHT0..3`, `TexNormVert` on baked `LAND` & water + `GU_SPECULAR`, distant LOD pass `draw_distant_retail_lods()`)
- Modify: `psp_engine/src/engine_world.c` (load cell lights & distant LODs on interior/exterior stream, decay `muzzle_flash_timer` & `blast_flash_timer`)
- Modify: `psp_engine/src/engine_ui.c` (add `HW-SKIN`, `LIGH`, `LOD`, `VFPU4-7` telemetry to Perf Monitor)
- Modify: `psp_rust_core/Cargo.toml`, `psp_rust_core/src/lib.rs` (version `0.23.0`, banner `"RUST-PSP V0.23.0 HW-SKIN+VFPU"`)
- Test: `tests/test_v23_hw_gfx.c`

**Interfaces:**
- Consumes: Task 1 (`FnvPspHwSkinVertex`, `FnvPspPointLight`, `FnvPspLodEntry`) & Task 2 (`cell_lights.plgt`, `lod_index.plod`).
- Produces:
  - `void anim_pack_ge_skin_verts(const FnvPspVertex *src, const FnvPspSkinWeight *weights, FnvPspHwSkinVertex *dst, uint32_t count);`
  - `int assets_load_cell_lights_disk(EngineState *s, uint32_t world_form_id, uint32_t cell_form_id);`
  - `int assets_load_lod_entries_disk(EngineState *s, uint32_t world_form_id);`
  - `int gfx_select_active_lights(const EngineState *s, GfxActiveLight out_lights[3]);`
  - `int gfx_should_draw_lod_chunk(const EngineState *s, const FnvPspLodEntry *e);`
  - `float fnv_vfpu_dot3(const float a[3], const float b[3]);`

- [ ] **Step 1: Write failing test `tests/test_v23_hw_gfx.c`**

Assert:
- **Review Focus #1:** `anim_pack_ge_skin_verts()` with normal weights (`w0=200, w1=55`), single-bone weights, AND corrupted weights (`b0=15, b1=99, w0=250, w1=250`): every vertex clamps bone indices `< 8` and satisfies exact `sum(dst[i].weights[0..7]) == 128u` (`128 == 1.0f` on PSP GE!), with `u, v, color, nx, ny, nz, x, y, z` preserved bit-exact.
- `assets_load_pmdl_cached()` on a skinned character `.pmdl` populates `m->hw_skin_verts != NULL` and frees it cleanly on `engine_free_assets()`.
- `gfx_select_active_lights()`:
  - When `flashlight_on == 1`, slot 0 (`GU_LIGHT1`) is the Pip-Boy wrist light; when `muzzle_flash_timer > 0`, slot 2 (`GU_LIGHT3`) is the warm gunfire flash; remaining slots select the nearest active retail `LIGH` entries from `s->cell_lights[]` with flicker/pulse brightness modulation!
- `assets_load_cell_lights_disk()` & `assets_load_lod_entries_disk()` load from real v3 `cell_lights.plgt` and `lod_index.plod` (including 72+ char `model_path[96]`), and `gfx_should_draw_lod_chunk()` accepts chunks in `[min_dist_m..max_dist_m]` while rejecting near chunks `< 160m`.
- `fnv_vfpu_sinf`, `fnv_vfpu_cosf`, `fnv_vfpu_sincosf`, `fnv_vfpu_sqrtf`, `fnv_vfpu_rsqrtf`, `fnv_vfpu_dot3` match reference `<math.h>` within `1e-4f`.

- [ ] **Step 2: Run test to verify RED**

Run: `cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ifnv_decomp_bridge -Ipsp_engine/src -Ipsp_rust_core/include tests/test_v23_hw_gfx.c psp_engine/src/engine_*.c psp_rust_core/target/release/libfnv_psp_rs.a -lm -lpthread -o /tmp/t23_hw && /tmp/t23_hw`
Expected: FAIL (missing `anim_pack_ge_skin_verts` / `gfx_select_active_lights` / `assets_load_cell_lights_disk`).

- [ ] **Step 3: Implement PSP GE hardware skinning, 4-light `LIGH` + `TexNormVert` + `GU_SPECULAR`, safe VFPU banks 4–7 & distant LOD pass**

1. `psp_engine/src/psp_vfpu_math.h`: add `#ifdef TARGET_PSP` inline assembly strictly using registers `S400`, `S401`, `C410`, `C420` (bank 4 ONLY — zero touches on banks 0–3!) for `fnv_vfpu_sinf`, `fnv_vfpu_cosf`, `fnv_vfpu_sincosf`, `fnv_vfpu_sqrtf`, `fnv_vfpu_rsqrtf`, and `fnv_vfpu_dot3`.
2. `psp_engine/src/engine_anim.c` & `engine_assets.c`: implement `anim_pack_ge_skin_verts()`, allocate/populate `m->hw_skin_verts` + `sceKernelDcacheWritebackRange()` on `.pmdl` load (freeing in eviction & `engine_free_assets()`), and implement `assets_load_cell_lights_disk()` & `assets_load_lod_entries_disk()`.
3. `psp_engine/src/engine_gfx.c`:
   - In `draw_pmdl_character()`: when `m->hw_skin_verts != NULL`, upload `sceGuBoneMatrix(b, (const ScePspFMatrix4 *)bms[b])` (`b = 0..7`) and draw with `GU_WEIGHT_8BIT | GU_WEIGHTS(8) | GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT | GU_VERTEX_32BITF | GU_INDEX_16BIT | GU_TRANSFORM_3D` directly (incrementing `perf_hw_skinned_draws`).
   - Implement portable `gfx_select_active_lights()` and bind `GU_LIGHT1..3` each frame alongside `GU_LIGHT0`; upgrade baked `LAND` tile pass and `draw_water_plane()` to 28-byte `TexNormVert` with `GU_LIGHTING` + `GU_SPECULAR` on metallic armors/robots/water.
   - Implement `gfx_should_draw_lod_chunk()` and `draw_distant_retail_lods()` rendering loaded `lod_index.plod` chunks in the `160 m..3,600 m` horizon band.
4. `psp_engine/src/engine_world.c` & `engine_ui.c` & `psp_rust_core`: wire cell-light & LOD loading into `load_retail_interior_contents()` & `world_stream_exterior_ring()`, trigger `muzzle_flash_timer = 0.08f` on gunfire and `blast_flash_timer = 0.22f` on grenade/mine blasts, update Perf Monitor line, and bump `psp_rust_core` version/banner to `0.23.0`.

- [ ] **Step 4: Run host tests AND verify PSP MIPS32 build + ALL 3 ELF/VFPU audits (Review Focus #5)**

Run: `cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ifnv_decomp_bridge -Ipsp_engine/src -Ipsp_rust_core/include tests/test_v23_hw_gfx.c psp_engine/src/engine_*.c psp_rust_core/target/release/libfnv_psp_rs.a -lm -lpthread -o /tmp/t23_hw && /tmp/t23_hw`
AND verify `make -C psp_engine clean all` compiles with `0` warnings and `ELF AUDIT 1 == 0`, `ELF AUDIT 2 (VFPU bank 0-3) == 0`, `ELF AUDIT 3 (VFPU bank 4-7) > 0`!
Expected: `ALL V23 PSP HARDWARE SKINNING, 4-LIGHT, VFPU & LOD TESTS PASSED` + all 3 ELF audits pass.

- [ ] **Step 5: Commit**

```bash
git add psp_engine/src/psp_vfpu_math.h psp_engine/src/engine_anim.c psp_engine/src/engine_assets.c psp_engine/src/engine_gfx.c psp_engine/src/engine_world.c psp_engine/src/engine_ui.c psp_rust_core/Cargo.toml psp_rust_core/src/lib.rs tests/test_v23_hw_gfx.c
git commit -m "feat(v0.23.0): add GE 8-bone hardware skinning, 4-light LIGH+specular, safe VFPU 4-7 & distant LODs"
```

---

### Task 4: Data-Driven `CONT`/`LVLI` Loot, Chems/Addiction/`Stealth Boy` & Proximity Landmines

**Files:**
- Create: `psp_engine/src/engine_chems.c`
- Modify: `psp_engine/src/engine_assets.c` (`loot_resolve_container_disk()`)
- Modify: `psp_engine/src/engine_world.c` (wire `loot_resolve_container_disk()` into container interact, `chem_step()`, `sim_time_scale` on combat AI/projectiles, `mine_update()` & crouch disarm prompt, doctor addiction cure)
- Modify: `psp_engine/src/engine_rpg.c` (equipping looted `ARMO`, using chems & placing mines from Pip-Boy `ITEMS`)
- Modify: `psp_engine/src/engine_ui.c` (active chem timer strip on HUD, 96-item scrolling Pip-Boy `ITEMS`, Stealth Boy translucent player tint, rendered landmines)
- Modify: `psp_engine/Makefile` (add `src/engine_chems.o`)
- Test: `tests/test_v23_loot_chems_mines.c`

**Interfaces:**
- Consumes: Task 1 (`FnvChemId`, `FnvMineKind`, `ActiveChemEffect`, `PlacedMine`, `FNV_MAX_INVENTORY = 96`, `MAX_WEAPONS = 48`) & Task 2 (`world_loot.plut`).
- Produces:
  - `int loot_resolve_container_disk(EngineState *s, uint32_t cont_form_id, uint32_t persist_key, char *out_summary, size_t out_sz);`
  - `int chem_use(EngineState *s, FnvChemId chem);`
  - `void chem_step(EngineState *s, float real_dt);`
  - `void chem_clear_addictions(EngineState *s);`
  - `int chem_is_active(const EngineState *s, FnvChemId chem);`
  - `float chem_damage_multiplier(const EngineState *s);`
  - `int mine_place(EngineState *s, FnvMineKind kind);`
  - `void mine_update(EngineState *s, float dt);`
  - `int mine_try_disarm(EngineState *s);`

- [ ] **Step 1: Write failing test `tests/test_v23_loot_chems_mines.c`**

Assert:
- **Review Focus #2:** `loot_resolve_container_disk()` resolves a real v3 `world_loot.plut` `CONT -> LVLI -> WEAP/ARMO/ALCH` chain (unlocking the looted `WEAP` into `s->weapons[]`, adding `ARMO` with mapped archetype index, and adding `Jet` chem), AND terminates cleanly without crashing on a cyclic `LVLI A -> LVLI B -> LVLI A` container!
- **Review Focus #3:** `chem_use(&s, CHEM_JET)` sets `s.sim_time_scale < 0.65f` and grants `+30 AP`; `chem_use(&s, CHEM_PSYCHO)` raises `chem_damage_multiplier(&s) >= 1.24f`; *Chemist* perk doubles chem duration (`2.0×`); ticking `chem_step(&s, real_dt)` in real seconds cleanly expires `Jet` and restores `s.sim_time_scale == 1.0f`; `CHEM_TURBO` sets `0.35f`; `CHEM_STEALTH_BOY` activates cloak; `CHEM_HYDRA` restores crippled limbs; repeated chem use triggers addiction bit, `CHEM_FIXER` suppresses withdrawal, and `chem_clear_addictions(&s)` clears all addictions.
- `mine_place(&s, MINE_FRAG)` spawns an unarmed mine; after `1.3s` of `mine_update()` it arms; moving a hostile within `2.0m` detonates it, damages the enemy's HP + legs, triggers `s.blast_flash_timer > 0`, and deactivates the mine; placing a second mine and calling `mine_try_disarm(&s)` while crouched disarms and returns a `FRAG MINE` to inventory!

- [ ] **Step 2: Run test to verify RED**

Run: `cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ifnv_decomp_bridge -Ipsp_engine/src -Ipsp_rust_core/include -Ipipeline_core tests/test_v23_loot_chems_mines.c psp_engine/src/engine_*.c pipeline_core/esm_tool.c pipeline_core/tex_tool.c psp_rust_core/target/release/libfnv_psp_rs.a -lz -lm -lpthread -o /tmp/t23_lcm && /tmp/t23_lcm`
Expected: FAIL (missing `engine_chems.c` / `loot_resolve_container_disk`).

- [ ] **Step 3: Implement `engine_chems.c`, `loot_resolve_container_disk()` & integrate into `engine_world.c`/`engine_rpg.c`/`engine_ui.c`/`Makefile`**

1. `psp_engine/src/engine_chems.c`: implement all 8 chems + `Fixer`, addiction probability (deterministic PRNG), withdrawal stat adjustments, `sim_time_scale` (`0.55f` Jet, `0.35f` Turbo, `1.0f` normal), *Chemist* 2× duration, and `mine_place()`/`mine_update()`/`mine_try_disarm()` (`Frag`/`Pulse` 2× vs robots/`Bottlecap`, `Demolition Expert` +20% bonus, `GU_LIGHT3` `blast_flash_timer`).
2. `psp_engine/src/engine_assets.c`: implement `loot_resolve_container_disk()` using O(log N) binary search over `world_loot.plut` with recursion depth cap `4` (cycle-safe!), deterministic FNV-1a RNG seeded by `persist_key ^ (uint32_t)player_level`, *Scrounger*/*Fortune Finder* bonuses, direct `engine_unlock_weapon_ex()` for looted `WEAP`s, and archetype mapping for looted `ARMO`s.
3. `psp_engine/src/engine_world.c`, `engine_rpg.c`, `engine_ui.c`, `engine_gfx.c`, `Makefile`: wire container looting (preserving fallback for procedural crates), tick `chem_step(s, dt)` at real `dt` while scaling combat enemy/projectile step by `s->sim_time_scale`, wire `mine_update()` + crouch `[ACT] DISARM MINE`, render Stealth Boy translucent cloak & placed mines, show active chem timers on HUD, paginate 96-item Pip-Boy `ITEMS`, and register `src/engine_chems.o` in `psp_engine/Makefile`.

- [ ] **Step 4: Run tests to verify GREEN**

Run: `cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ifnv_decomp_bridge -Ipsp_engine/src -Ipsp_rust_core/include -Ipipeline_core tests/test_v23_loot_chems_mines.c psp_engine/src/engine_*.c pipeline_core/esm_tool.c pipeline_core/tex_tool.c psp_rust_core/target/release/libfnv_psp_rs.a -lz -lm -lpthread -o /tmp/t23_lcm && /tmp/t23_lcm`
Expected: `ALL V23 LOOT, CHEMS, ADDICTION & LANDMINE TESTS PASSED`.

- [ ] **Step 5: Commit**

```bash
git add psp_engine/src/engine_chems.c psp_engine/src/engine_assets.c psp_engine/src/engine_world.c psp_engine/src/engine_rpg.c psp_engine/src/engine_ui.c psp_engine/src/engine_gfx.c psp_engine/Makefile tests/test_v23_loot_chems_mines.c
git commit -m "feat(v0.23.0): add data-driven CONT/LVLI loot, 8 chems+addiction+Stealth Boy & landmines"
```

---

### Task 5: Enemy 6-Limb Crippling, True Light/Noise Stealth, Companion Gear Trade & ESM `CTDA` Evaluator

**Files:**
- Create: `psp_engine/src/engine_ctda.c`
- Modify: `psp_engine/src/engine_vats.c` (apply body-part limb damage to enemy `limb_cnd[6]` + crippled-limb banners)
- Modify: `psp_engine/src/engine_world.c` (`world_eval_stealth_state()`, crippled-leg 0.5× speed, crippled-arm 0.5× accuracy, crippled-head 1.35× dmg + stagger, initialize `fnv_limbs_init(&e->stats)` on all spawns)
- Modify: `psp_engine/src/engine_companions.c` (`[L]` Trade Gear mode on Companion Wheel: `companion_trade_give()`, `companion_trade_take()`, `companion_recalc_gear()`)
- Modify: `psp_engine/src/engine_dialogue.c` (load `dialogue.pdlg` v3 `FnvPspCtdaCond[]`, filter retail lines via `ctda_eval_conditions()`, raise choice cap to `MAX_DLG_CHOICES = 8`)
- Modify: `psp_engine/src/engine_ui.c` (render `[L] TRADE GEAR` prompt & trade list inside Companion Wheel; render up to 8 dialogue options cleanly)
- Modify: `psp_engine/Makefile` (add `src/engine_ctda.o`)
- Test: `tests/test_v23_combat_comp_ctda.c`

**Interfaces:**
- Consumes: Task 1 (`FnvPspCtdaCond`, `CompanionMember.gear[]`, `MAX_DLG_CHOICES = 8`), Task 2 (`dialogue.pdlg` v3), Task 3 (`s->cell_lights[]`), Task 4 (`chem_is_active(CHEM_STEALTH_BOY)`).
- Produces:
  - `int ctda_eval_conditions(const EngineState *s, const ActorEntity *speaker, const FnvPspCtdaCond *conds, int count);`
  - `int world_eval_stealth_state(const EngineState *s, float move_mag);`
  - `int companion_trade_give(EngineState *s, int comp_id, int inv_idx);`
  - `int companion_trade_take(EngineState *s, int comp_id, int gear_idx);`
  - `void companion_recalc_gear(EngineState *s, int comp_id);`

- [ ] **Step 1: Write failing test `tests/test_v23_combat_comp_ctda.c`**

Assert:
- **Enemy Limb Crippling:** V.A.T.S. hits to `FNV_PART_R_LEG` drop enemy `limb_cnd[FNV_PART_R_LEG]` to `0` and cut enemy chase movement step in half compared to uncrippled; hits to `FNV_PART_HEAD` set `limb_cnd[FNV_PART_HEAD] == 0` and increase subsequent damage by `1.35×`.
- **True Light/Noise Stealth:** At midnight (`game_hour = 1.0f`) crouched with `flashlight_on = 0` and a hostile 12 m away, `world_eval_stealth_state()` returns `0` (`HIDDEN`); placing a bright retail `LIGH` at `player_pos` OR enabling `flashlight_on = 1` raises stealth state to `CAUTION`/`DANGER`; activating `CHEM_STEALTH_BOY` restores `HIDDEN`!
- **Companion Gear Trade:** Recruit Boone, press `[L]` (`vats_pressed`) inside Companion Wheel -> enters trade mode without altering slices `0..7`; `companion_trade_give()` transfers a high-DT armor (`T-51b`) and high-DMG weapon (`Anti-Materiel Rifle`) into Boone's pack -> `boone->dt` and `boone->base_dmg` increase automatically; `companion_trade_take()` returns them to Courier's inventory cleanly!
- **Review Focus #4 (`CTDA` Evaluator):** Test all 10 opcodes (`14 GetActorValue`, `449 GetPermActorValue`, `47 GetItemCount`, `58 GetStage`, `46 GetDead`, `72 GetIsID`, `448 HasPerk` incl. bit 40+, `74 GetGlobalValue`, `365 GetReputation`, `64 GetFactionRank`), test mixed `AND` + `OR` chains (`(A OR B) AND C`), verify unknown opcode `9999` fails open (`1`), and verify `dialogue_load_pdlg()` v3 filters a retail `INFO` line dynamically when its `CTDA` fails vs passes!

- [ ] **Step 2: Run test to verify RED**

Run: `cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ifnv_decomp_bridge -Ipsp_engine/src -Ipsp_rust_core/include -Ipipeline_core tests/test_v23_combat_comp_ctda.c psp_engine/src/engine_*.c pipeline_core/esm_tool.c pipeline_core/tex_tool.c psp_rust_core/target/release/libfnv_psp_rs.a -lz -lm -lpthread -o /tmp/t23_ccc && /tmp/t23_ccc`
Expected: FAIL (missing `engine_ctda.c`, `world_eval_stealth_state`, `companion_trade_give`).

- [ ] **Step 3: Implement `engine_ctda.c`, enemy limb crippling, light/noise stealth, companion trade & `dialogue.pdlg` v3 filtering**

1. `psp_engine/src/engine_ctda.c`: implement `ctda_eval_conditions()` with exact Bethesda `OR`-group evaluation (`bool group_ok = false` across consecutive `comp_op & 0x10` entries, `AND` between groups), all 10 opcodes, and fail-open (`1`) on unknown opcodes.
2. `psp_engine/src/engine_vats.c` & `engine_world.c`: initialize enemy limbs (`fnv_limbs_init(&e->stats)`), apply targeted limb damage on V.A.T.S. and hipfire impacts, enforce crippled leg/arm/head penalties in combat AI, and replace the hardcoded distance check with `world_eval_stealth_state(s, mag)`.
3. `psp_engine/src/engine_companions.c` & `engine_ui.c`: add `trade_mode` / `trade_cursor` / `trade_side` to `CompanionWheelState`, toggle with `[L]` (`in->vats_pressed`) inside `companion_wheel_update()`, implement `companion_trade_give()`/`companion_trade_take()`/`companion_recalc_gear()`, and render the compact Trade Gear panel cleanly.
4. `psp_engine/src/engine_dialogue.c` & `Makefile`: read `FnvPspCtdaCond[]` from `dialogue.pdlg` v3, filter retail `INFO` lines through `ctda_eval_conditions()`, allow up to `MAX_DLG_CHOICES = 8`, and add `src/engine_ctda.o` to `psp_engine/Makefile`.

- [ ] **Step 4: Run tests to verify GREEN**

Run: `cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ifnv_decomp_bridge -Ipsp_engine/src -Ipsp_rust_core/include -Ipipeline_core tests/test_v23_combat_comp_ctda.c psp_engine/src/engine_*.c pipeline_core/esm_tool.c pipeline_core/tex_tool.c psp_rust_core/target/release/libfnv_psp_rs.a -lz -lm -lpthread -o /tmp/t23_ccc && /tmp/t23_ccc`
Expected: `ALL V23 LIMB CRIPPLING, STEALTH, COMPANION TRADE & CTDA TESTS PASSED`.

- [ ] **Step 5: Commit**

```bash
git add psp_engine/src/engine_ctda.c psp_engine/src/engine_vats.c psp_engine/src/engine_world.c psp_engine/src/engine_companions.c psp_engine/src/engine_dialogue.c psp_engine/src/engine_ui.c psp_engine/Makefile tests/test_v23_combat_comp_ctda.c
git commit -m "feat(v0.23.0): add enemy 6-limb crippling, LIGH stealth, companion gear trade & CTDA evaluator"
```

---

### Task 6: Unified Hardware-Ceiling Roadmap (`v0.23.0 → v1.0.0`), Cross-Platform Builders, Controls Guide PDF & CI

**Files:**
- Modify: `docs/ROADMAP.md`
- Modify: `README.md` (preserve user's personal note verbatim!)
- Modify: `macos_app/Sources/ContentView.swift`, `macos_app/Sources/PipelineRunner.swift`
- Modify: `desktop_builder/fnv_psp_builder.py`
- Modify: `scripts/build_app.sh`, `scripts/build_linux.sh`, `scripts/build_windows.ps1`, `scripts/export_release.sh`, `scripts/make_controls_guide_pdf.py`
- Regenerate: `docs/FNV_PSP_Controls_Guide.pdf`
- Modify: `.github/workflows/build-cross-platform.yml` (wire all 5 new `test_v23_*.c` tests into Linux CI!)
- Modify: `tests/test_v22_exporter_and_builders.py` (update expectations to `v0.23.0` & assert synced roadmap `v0.23.0 → v1.0.0` + no stale `v0.22.0` "Next" labels)

**Interfaces:**
- Consumes: Finalized `v0.23.0` capabilities from Tasks 1–5 and Master Roadmap from Spec §4.
- Produces: Synchronized `v0.23.0` macOS/Windows/Linux builders, regenerated 4-page PDF guide, synced roadmap across all 4 surfaces, and updated CI workflow.

- [ ] **Step 1: Update `tests/test_v22_exporter_and_builders.py` to assert `v0.23.0` + synced roadmap (RED)**

Add assertions checking:
- `0.23.0` version strings across `ContentView.swift`, `fnv_psp_builder.py`, `build_app.sh`, `build_linux.sh`, `build_windows.ps1`, `export_release.sh`, `docs/ROADMAP.md`, `README.md`, and `docs/FNV_PSP_Controls_Guide.pdf`
- Zero stale `"Next (v0.22.0)"` or `"[v0.22.0] Retail FaceGen"` labels in `ContentView.swift` and `fnv_psp_builder.py`
- Presence of `v0.23.0`, `v0.24.0`, `v0.25.0`, and `v1.0.0` hardware-ceiling roadmap entries across `docs/ROADMAP.md`, `README.md`, `ContentView.swift`, and `fnv_psp_builder.py`
- User's verbatim personal note still intact in `README.md`
- `edram_4mb_prx` still defaults OFF and Hybrid `<1.8 GB` loose-file UMD export still passes.

- [ ] **Step 2: Run test to verify RED**

Run: `python3 tests/test_v22_exporter_and_builders.py`
Expected: FAIL (`0.23.0` and synced roadmap assertions fail on `0.22.0` files).

- [ ] **Step 3: Update roadmap docs, all 3 builders, scripts, PDF guide & CI workflow**

1. Update `docs/ROADMAP.md` and `README.md` with the complete `v0.23.0 → v1.0.0` hardware-ceiling parity scorecard & phased ladder (preserving the personal note in `README.md` verbatim!).
2. Update `macos_app/Sources/{ContentView,PipelineRunner}.swift`, `desktop_builder/fnv_psp_builder.py`, and `scripts/{build_app.sh,build_linux.sh,build_windows.ps1,export_release.sh,make_controls_guide_pdf.py}` to `v0.23.0`, fix the stale "Next" roadmap rows, document Chems/Mines/Companion `[L]` Trade/Limb Crippling/HW-Skin Perf Monitor in the PDF guide, and regenerate `docs/FNV_PSP_Controls_Guide.pdf`.
3. Add all 5 `test_v23_*.c` tests into `.github/workflows/build-cross-platform.yml` (`build-linux`).

- [ ] **Step 4: Run verification checks to confirm GREEN**

Run: `python3 scripts/make_controls_guide_pdf.py && python3 tests/test_v22_exporter_and_builders.py && python3 -m py_compile desktop_builder/fnv_psp_builder.py scripts/psp_image_export.py scripts/make_controls_guide_pdf.py && swiftc -typecheck -swift-version 5 -target arm64-apple-macosx14.0 -framework SwiftUI -framework AppKit -framework Foundation macos_app/Sources/Models.swift macos_app/Sources/PipelineRunner.swift macos_app/Sources/Components.swift macos_app/Sources/ContentView.swift macos_app/Sources/AppMain.swift`
Expected: `ALL V22 EXPORTER & BUILDER CONTRACT TESTS PASSED`, zero syntax/typecheck errors.

- [ ] **Step 5: Commit**

```bash
git add docs/ROADMAP.md README.md macos_app/Sources/ desktop_builder/fnv_psp_builder.py scripts/ docs/FNV_PSP_Controls_Guide.pdf .github/workflows/build-cross-platform.yml tests/test_v22_exporter_and_builders.py
git commit -m "docs(v0.23.0): sync hardware-ceiling roadmap (v0.23->v1.0), bump builders, PDF guide & CI"
```

---

### Task 7: PSP MIPS32 Build, 3 Static ELF/VFPU Audits, Whole-Branch Review, Local `dist/` & Live GitHub Release `v0.23.0`

**Files:**
- Modify: `psp_engine/Makefile` (`PSP_EBOOT_TITLE = Fallout: New Vegas PSP (v0.23.0)`)
- Modify (if needed for v3/v12): `tests/test_engine_and_pipeline.c`, `tests/test_v22_review_fixes.c`
- Output: `dist/FNV PSP Builder.app`, `dist/FNV-PSP-Builder-0.23.0-arm64.{dmg,zip}`, `dist/EBOOT.PBP`, `dist/fnv_edram.prx`, `dist/FNV_PSP_Controls_Guide.pdf`, `dist/SHA256SUMS.txt`

**Interfaces:**
- Consumes: All Tasks 1–6 committed on `main`.
- Produces: Zero-warning PSP `EBOOT.PBP` passing all 3 ELF audits, 100% green full test suite, fresh `Model: "pro"` whole-branch review + single TDD fix pass, signed macOS bundle/DMG, fast-forward push to `main`, and published GitHub Release `v0.23.0` with **8/8 live assets** & green Linux + Windows CI.

- [ ] **Step 1: Bump `psp_engine/Makefile` title to `v0.23.0`, build Rust MIPS2 + `EBOOT.PBP` & run all 3 static ELF/VFPU audits**

Run:
```bash
export PSPDEV="$HOME/pspdev" && export PATH="$PSPDEV/bin:$PATH"
NIGHTLY_BIN=/Users/reuben/.rustup/toolchains/nightly-2026-05-28-aarch64-apple-darwin/bin
(cd psp_rust_core && RUSTC="$NIGHTLY_BIN/rustc" "$NIGHTLY_BIN/cargo" build -Z build-std=core --target mipsel-sony-psp --release)
make -C psp_engine clean all
echo "ELF AUDIT 1 (PRX/GU_SEND/DOUBLE-FPU):"
psp-objdump -d psp_engine/fnv_psp.elf | grep -E "pspSdkLoadStartModule|sceGuSendList|\.[d]\b|cvt\.d\.|add\.d|mul\.d|div\.d" | wc -l
echo "ELF AUDIT 2 (VFPU BANK 0-3):"
psp-objdump -d psp_engine/src/engine_anim.o psp_engine/src/engine_gfx.o | grep -E "vmmul|vtfm|lv\.q|sv\.q|vmidt|vrot|vmov|vsin|vcos|vsqrt|vrsq|vdot" | grep -E "\b[SCEM][0-3][0-3][0-3]\b" | wc -l
echo "ELF AUDIT 3 (VFPU BANK 4-7 ACTIVE):"
psp-objdump -d psp_engine/src/engine_gfx.o psp_engine/src/engine_world.o | grep -E "vsin|vcos|vrot|vsqrt|vrsq|vdot" | grep -E "\b[SCEM][4-7][0-3][0-3]\b" | wc -l
```
Expected: `0` `psp-gcc` warnings, `13/13 Rust O32 symbols, 0 undefs, 0 double-FPU ops`, `ELF AUDIT 1 == 0`, `ELF AUDIT 2 == 0`, `ELF AUDIT 3 > 0`.

- [ ] **Step 2: Run the complete project test suite (all 16 suites: Rust + `--self-test` + all `test_v22_*` + all 5 `test_v23_*` + legacy `test_engine_and_pipeline` + Python + Swift)**

Expected: 100% PASS with zero warnings (`-Wall -Wextra -Werror`).

- [ ] **Step 3: Fresh whole-branch code review (`Model: "pro"`) + single TDD fix pass**

Generate review package across `0aa8d22..HEAD`, dispatch fresh `Model: "pro"` code reviewer with spec, plan, and Review Focus verbatim, re-grade every finding by user effect, fix all Critical & Important findings via strict TDD RED→GREEN in ONE pass, re-run Step 1 & Step 2 to confirm 100% green, and ledger every ruling & deferred minor.

- [ ] **Step 4: Package & verify local macOS `dist/` release artifacts**

Run `./scripts/build_app.sh` (sandboxed), `ditto` -> `dist/FNV-PSP-Builder-0.23.0-arm64.zip`, `hdiutil create` -> `dist/FNV-PSP-Builder-0.23.0-arm64.dmg` (split out by itself), verify `codesign --verify --deep --strict "dist/FNV PSP Builder.app"`, and compute `dist/SHA256SUMS.txt`.

- [ ] **Step 5: Push fast-forward commit to `MrZum0/fnv-psp` `main`, publish `v0.23.0` Release & monitor CI to `8/8` assets**

Push exact verified tree SHA onto `refs/heads/main`, create draft release `v0.23.0` with WIP/MIT/zero-assets/AI disclaimers, upload 6 local assets, publish release (`--draft=false`), monitor `Build Windows & Linux Builders` via `gh run watch` until BOTH `build-linux` and `build-windows` report `success`, and confirm `gh release view v0.23.0 --json assets` lists all **8/8 live assets**.
