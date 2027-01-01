# Fallout: New Vegas PSP (`v0.22.0`) — Legacy Rollback + Full Retail Asset Parity Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Roll `main` cleanly back to `legacy-v0` (`14cfef1`), eliminate the `v0.21` PSP black screen, and upgrade the legacy asset pipeline, PSP engine, Rust streaming core, and cross-platform builders so every interior, exterior cell, terrain tile, character, creature, weapon, animation, UI screen, and cutscene uses real retail *Fallout: New Vegas* (Base + 5 DLCs) assets at 30 FPS on PSP-2000/3000 & PPSSPP.

**Architecture:** Preserve `v2.0.0-alpha.1` on `archive-v2-alpha`, restore `legacy-v0` forward on `main` as `v0.22.0`, keep `legacy-v0`'s proven playable RPG/quest/radio/voice/V.A.T.S./companion/casino/loose-file foundation, and replace its procedural visuals and synthetic map with true FormID-driven retail ESM/BSA/NIF/DDS/KF/BIK extraction, true Gamebryo metric coordinates (`1/70` m/unit, `58.514286m` cell stride) + Save v11, recursive `cell_stack[8]` multi-level interactive `XTEL` interiors, `MODS`->`TXST` swaps, 1-pass `LAND` `ATXT`/`VTXT` tiles, dual-root `disc0:/`+`ms0:/` VFS for Hybrid `<1.8 GB` UMD exports, and `GU_SPRITES` retail UI rendering.

**Tech Stack:** C11 (`pipeline_core/`, `psp_engine/`), PSPSDK (`psp-gcc`, `libpspgu`, `libpspgum`, `libpspmp3`, `libpspmpeg`), `no_std` Rust (`psp_rust_core/`, `mipsel-sony-psp` O32 trampoline), Swift/SwiftUI (`macos_app/`), Python 3 / Tkinter (`desktop_builder/`, `scripts/psp_image_export.py`), GitHub Actions (`ubuntu-latest`, `windows-latest`).

**Spec:** `docs/superpowers/specs/2027-01-01-legacy-v0-full-retail-assets-design.md`

## Global Constraints

- **Target Hardware:** Sony PSP-2000/3000 (333 MHz Allegrex + 333 MHz ME, 64 MB user RAM `PSP_LARGE_MEMORY=1`, 2 MiB default eDRAM / optional 4 MiB via CFW `ms0:/seplugins/PLUGINS.TXT`, 480×272 display, 30 FPS target) & PPSSPP.
- **Zero-Black-Screen Boot Contract:** Zero user-mode `pspSdkLoadStartModule` calls; zero VFPU bank 0–3 (`C0xx..C3xx` / `S0xx..S3xx`) clobbers in engine code; zero double-precision FPU instructions (`-Wdouble-promotion -fsingle-precision-constant`); immediate Frame-0 display after `engine_gfx_init()` before heavy asset loading; `GU_DIRECT` alternating 64-byte-aligned display lists only.
- **Controls Invariant:** Strictly third-person only (no first-person view, no Aim-Down-Sights); R-Trigger fires, L-Trigger opens V.A.T.S.
- **Legal & Licensing:** MIT open-source; **zero** copyrighted Bethesda/Obsidian files committed to repo or bundled in releases; prominent WIP + MIT/zero-assets + AI-powered disclaimers on releases and README; user's personal `README.md` note (`"Thanks to everyone who's been taking a look at this project..."`) preserved verbatim.
- **Cross-Platform Strict Compilation:** `pipeline_core/` compiles cleanly with `-std=c11 -O2 -Wall -Wextra -Werror` on macOS Clang (arm64), Ubuntu Linux GCC, and Windows MSYS2 UCRT64 MinGW GCC (including `-Werror=format-truncation` and `-Werror=misleading-indentation`); zero shell injection (`posix_spawn`/`_spawnvp` for external tools).
- **Hybrid `<1.8 GB` UMD Limit:** ISO/CSO/ZSO exports enforce a `1792 MiB` core UMD limit, splitting `voices/`, `music/`, `movies/` (and excess DLC folders if needed) into `ms0:/PSP/GAME/FNVPSP/data/`, failing loudly if un-splittable core exceeds `1792 MiB`.
- **No-Data Fallback:** Booting `EBOOT.PBP` without retail extracted files (or running `--self-test`) must never crash or black-screen and must cleanly fall back to legacy demo geometry & vector HUD.

## Review Focus

1. **Booting `EBOOT.PBP` with missing, corrupt, or stale `v1` (`v0.21`) `data/` files:** Engine must still render Frame 0 immediately, reject stale/corrupt headers cleanly without OOB reads or hangs, and fall back to legacy demo mode with a clear diagnostic banner. *(Pinned in Task 2)*
2. **Retail `MODS`/`TXST` alternate texture swap + BGRA8888 DDS decoding:** Vault 21 Jumpsuit (`0x0010D8DF`) must bind its Fallout: New Vegas `TXST` Vault 21 diffuse instead of Fallout 3's Vault 101 base texture, and uncompressed BGRA8888 DDS files (`rmask == 0x00FF0000`) must preserve true R/B channels without cyan/orange inversion. *(Pinned in Task 3 & Task 6)*
3. **Walking inside concave retail interior kits (e.g., Doc Mitchell's House) and chaining recursive `XTEL` doors:** Concave room-shell AABBs (`FNVPSP_PMDL_FLAG_INTERIOR_SHELL`) must NEVER eject or trap the player at spawn, while solid rotated furniture collides tightly and multi-level `interior -> interior -> exterior` door transitions restore exact coordinates. *(Pinned in Task 5)*
4. **Incompatible `v0.20`/`v0.21` Save v10 files & out-of-bounds Save v11 counts:** Loading an old Save v10 file must fail cleanly with an incompatibility message (never spawning the player at mismatched synthetic coordinates), and corrupted Save v11 `world_mem` / inventory / `cell_stack` counts must be clamped safely. *(Pinned in Task 5)*
5. **Non-power-of-two retail `textures/interface/` UI sprites & missing sprite files:** `GU_SPRITES` must sample exact `src_width`/`src_height` UV sub-rectangles without stretching, tint cleanly to Amber/Green/White HUD themes, and fall back to `legacy-v0`'s vector HUD when any sprite file is absent. *(Pinned in Task 7)*

---

## File Structure Map

- **Version & Shared Binary Contracts (`FNVPSP_FMT_VERSION = 2u`):**
  - `common/fnvpsp_formats.h` — v2 `FnvPspModelHeader` (raw bounds, Havok bounds, 16 submeshes, double-sided & alpha masks, interior-shell flag), indexed `FnvPspPrefHeader` + `FnvPspCellSpan` + `FnvPspCellRef` (`lock_level`, `owned`, expanded `kind`), `FnvPspAssetMapEntry` (`TXST`/submesh slot, `RACE`/`NPC_` head/hair/hat/armor/weapon/voice), `FnvPspLandCell` (`world_form_id` + `has_splat_tile`).
- **Pipeline Core (`pipeline_core/`):**
  - `pipeline_core/pipeline.h` — updated signatures (`tex_bake_land_tile_ptex`, deterministic BSA helpers).
  - `pipeline_core/bsa_tool.c` — deterministic Bethesda BSA load order comparator.
  - `pipeline_core/esm_tool.c` — full `TXST`, `MODS`/`MO2S`/`MO3S`/`MO4S`, `RACE`, `NPC_` gear, `CREA`/`NIFZ`, `ARMO`/`ARMA` biped selection, `LTEX` + `LAND` `VHGT`/`BTXT`/`ATXT`/`VTXT` per `world_form_id`, indexed `cell_refs.pref` (`FnvPspCellSpan` directory + all cell refs), expanded `world_assets.pmap`.
  - `pipeline_core/tex_tool.c` — verified BGRA8888/BGR888 channel swap + `tex_bake_land_tile_ptex()` 1-pass 4-quadrant `LAND` baker + non-POT `src_w`/`src_h` UI `.ptex` preservation.
  - `pipeline_core/nif_tool.c` — Gamebryo v34 (`user_ver2=34`), 16 submeshes, `NiTriStripsData` + `NiTriShapeData`, `NiStencilProperty`, `NiAlphaProperty`, `NiSkinData` overall transform, Havok `bhkBoxShape`/`bhkConvexVerticesShape` bounds, interior-shell flagging, expanded `.kf` -> `.panm` baking.
  - `pipeline_core/pipeline_main.c` — remove `is_bad_arch`/`is_bad_part`/`is_bad_crea` exclusions, invoke `LAND` tile baking, extract `textures/interface/*.dds`, transcode `.bik` -> PSP `.mps` + paired `.mp3` via `posix_spawn`/`_spawnvp`, update `--self-test` to v2 fixture.
  - `pipeline_core/profile_tool.c` — write `edram_4mb_prx=0` default and v0.22.0 budget profile.
- **Rust Core (`psp_rust_core/`):**
  - `psp_rust_core/include/fnv_psp_rs.h`, `src/world_stream.rs`, `src/terrain.rs`, `src/lib.rs` — true Gamebryo `58.514286m` cell streaming (`3×3` cell grid), lift `FNV_RS_WORLD_HALF` to `3600.0f`, `retail_land_active` switch to disable synthetic hub pad flattening & synthetic road overlays.
- **PSP Engine (`psp_engine/src/`):**
  - `psp_engine/src/main.c` — Frame-0 boot draw before asset load, safe boot sequence.
  - `psp_engine/src/engine_me.c` — remove user-mode `pspSdkLoadStartModule`, pure `sceGeEdramGetSize()` auto-detection.
  - `psp_engine/src/psp_vfpu_math.h` & `engine_anim.c` — eliminate ALL VFPU bank 0–3 clobbers (`C0xx..C3xx`/`S0xx..S3xx`), load expanded humanoid & creature `.panm` clips.
  - `psp_engine/src/engine_types.h` — raise caps (`MAX_PROPS=512`, `MAX_LOADED_MODELS=192`, `MAX_TEX_SLOTS=512`), `CellStackFrame cell_stack[8]`, `world_form_id`, `WorldProp` raw-scale/3-axis rot/TXST/Havok fields, `ActorEntity` head/hair/hat/weap/TXST fields, `UiSpriteBank`.
  - `psp_engine/src/engine_assets.c` — dual-root `assets_resolve_file_path()`, v2 `cell_refs.pref` `FnvPspCellSpan` O(log N) reader, v2 `world_assets.pmap` reader, LRU model eviction, `land_<world_hex>_<gx>_<gy>.ptex` loader, `RACE`/head/hair/hat/weapon/species-creature/DLC-character binding, UI sprite loader.
  - `psp_engine/src/engine_world.c` — true Gamebryo exterior coordinates (`1/70`, `58.514286m`), 3×3 cell streaming across `WastelandNV` + 5 DLCs, recursive `cell_stack[8]` multi-level `XTEL` interior loader, live retail `CONT`/`ACHR`/`ACRE`/`DOOR`/`ACTI`/`TERM` spawning, flagship fallback anchor protection.
  - `psp_engine/src/engine_physics.c` — concave-safe interior-shell handling + 2D circle-vs-rotated-OBB sliding + LOS filtering.
  - `psp_engine/src/engine_save.c` — Save v11 with `world_form_id`, `current_cell_id`, `cell_stack[8]`, FormID-keyed `world_mem` + count clamping + clean v10 rejection.
  - `psp_engine/src/engine_gfx.c` — `use_raw_scale=1` true Gamebryo `draw_pmdl_prop` (16 submeshes, `TXST`, `NiAlphaProperty`, `NiStencilProperty`, zero `rock_tex_slot` overwrite), multi-submesh `draw_pmdl_character` (zero flat `npc_tex_slots` overwrite, Vault 21 `TXST`, retail heads/hair/hats/weapons/creatures/DLC characters), 1-pass `LAND` tile renderer, 3-tier LOD, suppress `draw_interior_room_shell` when retail kit loaded, Frame-0 boot draw.
  - `psp_engine/src/engine_ui.c` — `ui_draw_sprite` (`GU_SPRITES` 2D quads with exact `src_w`/`src_h` UVs + theme tinting) for Title, Loading screens, HUD brackets, Pip-Boy bezel, Vault Boy limbs, Lockpick/Terminal + clean vector fallback.
  - `psp_engine/src/engine_media.c` & `engine_audio.c` — dual-root path resolution, paired `.mps` + `.mp3` cutscene playback + 3D slideshow fallback.
- **Builders, Exporter, Docs & CI:**
  - `scripts/psp_image_export.py` — Hybrid `<1.8 GB` (`1792 MiB`) loose-file partitioning (`voices/`, `music/`, `movies/`, excess DLCs -> `ms0:/PSP/GAME/FNVPSP/data/`) + oversize guard.
  - `macos_app/Sources/{Models,ContentView,PipelineRunner,Components}.swift`, `desktop_builder/fnv_psp_builder.py`, `scripts/{build_app.sh,build_linux.sh,build_windows.ps1,export_release.sh,make_controls_guide_pdf.py}`, `docs/ROADMAP.md`, `README.md`, `.github/workflows/build-cross-platform.yml`.

---

### Task 1: Safe Rollback to `legacy-v0` (`v0.22.0`) & Binary Format v2 Contracts

**Files:**
- Modify: `common/fnvpsp_formats.h`
- Create: `tests/test_v22_formats.c`

**Interfaces:**
- Consumes: `legacy-v0` (`14cfef1`) repository tree; approved spec & plan under `docs/superpowers/`.
- Produces: `FNVPSP_VERSION_MAJOR=0`, `FNVPSP_VERSION_MINOR=22`, `FNVPSP_VERSION_PATCH=0`, `FNVPSP_FMT_VERSION=2u`, `FNVPSP_MAX_SUBMESHES=16u`, `FnvPspModelHeader` (with `bounds_min[3]`, `bounds_max[3]`, `havok_min[3]`, `havok_max[3]`, `submesh_alpha_mask`, `submesh_double_sided_mask`, `FNVPSP_PMDL_FLAG_INTERIOR_SHELL`, `FNVPSP_PMDL_FLAG_HAS_HAVOK`), `FnvPspPrefHeader` + `FnvPspCellSpan` + `FnvPspCellRef` (`lock_level`, `owned`, `FNVPSP_REF_KIND_*`), `FnvPspAssetMapEntry` (with `txst_diffuse_str_id`, `txst_submesh_slot`, `head_str_id`, `hair_str_id`, `hat_str_id`, `armor_form_id`, `weapon_form_id`, `race_form_id`, `voice_type_id`, `flags`), `FnvPspLandCell` (with `world_form_id`, `has_splat_tile`).

- [ ] **Step 1: Archive `v2.0.0-alpha.1` (`7be931c`) to `archive-v2-alpha` and restore `legacy-v0` (`14cfef1`) forward onto `main`**

Keep `docs/superpowers/specs/2027-01-01-legacy-v0-full-retail-assets-design.md` and `docs/superpowers/plans/2027-01-01-legacy-v0-full-retail-assets.md` intact on `main`. Use `git branch archive-v2-alpha HEAD`, replace working tree/index from `legacy-v0` (`git read-tree --reset -u legacy-v0` + restore `docs/superpowers/`), and commit cleanly as a forward commit on `main`.

- [ ] **Step 2: Write failing format contract test `tests/test_v22_formats.c`**

Assert `FNVPSP_VERSION_MINOR == 22`, `FNVPSP_FMT_VERSION == 2u`, `FNVPSP_MAX_SUBMESHES == 16u`, `sizeof(FnvPspVertex) == 28`, presence and offsets of `FnvPspModelHeader.{bounds_min,bounds_max,havok_min,havok_max,submesh_alpha_mask,submesh_double_sided_mask}`, `FnvPspCellSpan`, `FnvPspPrefHeader.{span_count,span_offset,refs_offset}`, `FnvPspCellRef.{lock_level,owned}`, `FnvPspAssetMapEntry.{txst_diffuse_str_id,txst_submesh_slot,head_str_id,hair_str_id,hat_str_id,armor_form_id,weapon_form_id,race_form_id,voice_type_id}`, and `FnvPspLandCell.{world_form_id,has_splat_tile}`.

- [ ] **Step 3: Run test to verify it fails**

Run: `cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon tests/test_v22_formats.c -o /tmp/t_fmt && /tmp/t_fmt`
Expected: FAIL (compile error on missing v2 fields/macros).

- [ ] **Step 4: Update `common/fnvpsp_formats.h` with all `v0.22.0` / `FNVPSP_FMT_VERSION = 2u` format extensions**

Bump version macros, expand `FNVPSP_MAX_SUBMESHES` to `16u`, add `FNVPSP_PMDL_FLAG_INTERIOR_SHELL (1u << 9)` and `FNVPSP_PMDL_FLAG_HAS_HAVOK (1u << 10)`, add expanded `FNVPSP_REF_KIND_*` constants (`ARCH_KIT=5, FURN=6, CLUTTER=7, FLORA=8, ACTI=9, TERM=10`), and add the exact structs/fields asserted in Step 2 with clean 4-byte alignment.

- [ ] **Step 5: Run test to verify it passes**

Run: `cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon tests/test_v22_formats.c -o /tmp/t_fmt && /tmp/t_fmt`
Expected: PASS (`ALL V22 FORMAT CONTRACT TESTS PASSED`).

- [ ] **Step 6: Commit**

```bash
git add common/fnvpsp_formats.h tests/test_v22_formats.c
git commit -m "feat(formats): bump to v0.22.0 FMT_VERSION 2 for full retail cell/TXST/LAND/Havok metadata"
```

---

### Task 2: Boot-First Safety, Zero-Black-Screen Engine Core & Dual-Root VFS

**Files:**
- Modify: `psp_engine/src/engine_me.c`, `psp_engine/src/engine_me.h`
- Modify: `psp_engine/src/psp_vfpu_math.h`, `psp_engine/src/engine_anim.c`
- Modify: `psp_engine/src/main.c`, `psp_engine/src/engine_gfx.c`, `psp_engine/src/engine_types.h`
- Modify: `psp_engine/src/engine_assets.c`, `psp_engine/src/engine_audio.c`, `psp_engine/src/engine_media.c`
- Create: `tests/test_v22_boot_vfs.c`

**Interfaces:**
- Consumes: `common/fnvpsp_formats.h` (`FNVPSP_FMT_VERSION == 2u`).
- Produces:
  - `uint32_t me_unlock_4mb_edram(const char *eboot_path)` (pure `sceGeEdramGetSize()`, **zero** `pspSdkLoadStartModule` calls)
  - `void engine_gfx_draw_boot_frame(const char *stage_msg, int pct)` (immediate Frame-0 GU_DIRECT render + swap)
  - `int assets_resolve_file_path(const EngineState *s, const char *rel_path, char *out_path, size_t out_sz)` (checks `s->data_dir/rel_path` then `s->sidecar_dir/rel_path`; returns `0` if found, `-1` if missing)
  - `void engine_set_boot_hook(void (*fn)(int stage))` (`BOOT_STAGE_GFX_INIT=1, BOOT_STAGE_FRAME0=2, BOOT_STAGE_ASSETS=3`)

- [ ] **Step 1: Write failing test `tests/test_v22_boot_vfs.c` (covers Review Focus #1)**

Test:
1. `me_unlock_4mb_edram(NULL)` returns `>= 2 MiB` and source scan asserts zero `pspSdkLoadStartModule` in `psp_engine/src/engine_me.c` and zero `C000..C330`/`S000..S333` VFPU writes in `psp_vfpu_math.h` and `engine_anim.c`.
2. Boot sequence hook asserts `BOOT_STAGE_GFX_INIT` -> `BOOT_STAGE_FRAME0` fires strictly BEFORE `BOOT_STAGE_ASSETS` even when `data/` is missing or contains stale `version == 1` / truncated `world_index.pidx`.
3. `assets_resolve_file_path(&s, "voices/line1.mp3", out, sizeof(out))` resolves primary `data_dir` first, falls back to `sidecar_dir` (`ms0:/...` simulated in `/tmp`) when absent from primary, and returns `-1` if absent from both.

- [ ] **Step 2: Run test to verify it fails**

Run: `cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ifnv_decomp_bridge -Ipsp_engine/src -Ipsp_rust_core/include tests/test_v22_boot_vfs.c ...`
Expected: FAIL (missing `assets_resolve_file_path` / `engine_set_boot_hook` / still contains `pspSdkLoadStartModule` & `C000`).

- [ ] **Step 3: Implement zero-black-screen boot & dual-root VFS fixes**

- In `psp_engine/src/engine_me.c`: remove all `pspSdkLoadStartModule` calls; query `sceGeEdramGetSize()` only (`>= 4 MiB` uses 4 MiB, otherwise 2 MiB).
- In `psp_engine/src/psp_vfpu_math.h`: replace `S000`/`C000..C030` inline asm with single-precision FPU (`sinf`, `cosf`, `sqrtf`, `1.0f/sqrtf`, `memcpy`) or VFPU bank 4 (`S400`, `C400..C430`) so `libpspgum_vfpu` banks 0–3 are untouched.
- In `psp_engine/src/engine_anim.c`: move `anim_vfpu_skin_mesh()` VFPU registers from `C000..C220`/`E000..E100` to VFPU banks 4–6 (`C400..C620`/`E400..E500`) or clean single-precision C skinning (bit-exact with host!).
- In `psp_engine/src/main.c` & `engine_gfx.c`: call `engine_gfx_init()` -> `engine_gfx_draw_boot_frame("Initializing Mojave...", 5)` BEFORE `engine_resolve_and_load_assets()`; use uncached alias `(void *)((uintptr_t)g_gu_list[g_gu_buf_idx] | 0x40000000u)` on `TARGET_PSP` with `GU_DIRECT`.
- In `psp_engine/src/engine_types.h` & `engine_assets.c`: add `char sidecar_dir[256];` on `EngineState`, auto-populate `ms0:/PSP/GAME/FNVPSP/data` (or `ef0:/...`) when running from `disc0:/`, implement `assets_resolve_file_path()`, reject `version != FNVPSP_FMT_VERSION` headers cleanly with a status banner, and wire `assets_resolve_file_path()` into `engine_assets.c`, `engine_audio.c`, `engine_media.c`, and `engine_anim.c`.

- [ ] **Step 4: Run test to verify it passes**

Run: `cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ifnv_decomp_bridge -Ipsp_engine/src -Ipsp_rust_core/include tests/test_v22_boot_vfs.c ... -lm -o /tmp/t_boot && /tmp/t_boot`
Expected: PASS (`ALL V22 BOOT & DUAL-ROOT VFS TESTS PASSED`).

- [ ] **Step 5: Commit**

```bash
git add psp_engine/src/ tests/test_v22_boot_vfs.c
git commit -m "fix(boot): remove user-mode kernel PRX load & VFPU bank 0-3 clobbers, add Frame-0 & dual-root VFS"
```

---

### Task 3: Full Retail BSA Load Order, ESM `TXST`/`MODS`/`RACE`/`NPC_`/`CREA`/Indexed `PREF` & 1-Pass `LAND` Baker

**Files:**
- Modify: `pipeline_core/pipeline.h`, `pipeline_core/bsa_tool.c`, `pipeline_core/esm_tool.c`, `pipeline_core/tex_tool.c`
- Create: `tests/test_v22_esm_tex.c`

**Interfaces:**
- Consumes: `common/fnvpsp_formats.h` v2 structs.
- Produces:
  - `int bsa_compare_load_order(const char *a, const char *b)` (deterministic base-first, then DeadMoney -> HonestHearts -> OldWorldBlues -> LonesomeRoad -> GRA -> pre-order packs)
  - `int esm_build_index_ex(const char *const *esm_paths, size_t esm_count, const char *asset_root_dir, const char *out_dir, PipelineStats *stats)` (emits v2 `world_index.pidx`, `strings.ptxt`, indexed `cell_refs.pref` with `FnvPspCellSpan` directory, expanded `world_assets.pmap`, `mojave_land.plnd` keyed by `world_form_id`, and calls `tex_bake_land_tile_ptex()` for `data/land_tiles/land_<world_hex>_<gx>_<gy>.ptex`)
  - `int tex_bake_land_tile_ptex(const char *btxt_dds[4], const char *atxt_dds[4], const uint8_t *vtxt_alpha[4], const char *out_ptex_path)` (bakes 128×128 CLUT8 swizzled + mipmapped 1-pass blended exterior cell tile)

- [ ] **Step 1: Write failing test `tests/test_v22_esm_tex.c` (covers Review Focus #2)**

Build synthetic retail-layout fixtures in `/tmp/fnv22_esm_test/`:
1. Test `bsa_compare_load_order()` puts `Fallout - Textures.bsa` before `Fallout - Textures2.bsa` before `DeadMoney - Main.bsa` before `LonesomeRoad - Main.bsa`.
2. Synthetic uncompressed BGRA8888 DDS (`rmask=0x00FF0000`, pure red pixel `(B=0,G=0,R=255,A=255)`) -> `tex_convert_dds_to_ptex_ex()` -> verify output CLUT/pixel has `R > 220, B < 25` (no red/blue swap).
3. Synthetic `FalloutNV.esm` containing:
   - `TXST` (`0x0010D8DE`, `TX00="armor/vault21/vault21suit.dds"`), `ARMO` Vault 21 Jumpsuit (`0x0010D8DF`, `MOD2="armor/vault01/outfitm.nif"`, `MODS` slot `0 -> 0x0010D8DE`).
   - `RACE` (`0x00000019` Caucasian head/body), `NPC_` Doc Mitchell (`0x00104C22`, `RNAM=0x19`, `CNTO` armor + weapon), `CREA` Gecko (`0x00108001`, `MODL="creatures/gecko/skeleton.nif"`, `NIFZ="nvgecko.nif\0"`).
   - Two `WRLD` worldspaces (`WastelandNV` `0x000DA726` and `NVDLC02Zion` `0x02001000`), each with an exterior `CELL` + `LAND` (`VHGT` + `BTXT` + `ATXT` + `VTXT`) + `LTEX` -> `TXST`.
   - Two interior `CELL`s (`DocMitchellsHouse` `0x00104C1C` and `TestBasement` `0x00104C1D`) linked by an interior→interior `XTEL` door, plus `CONT` with `XLOC` lock level & `XOWN`, plus 60 `REFR`s (proving >48 refs are preserved!).
4. Run `esm_build_index_ex()`, assert:
   - `world_assets.pmap` maps `0x0010D8DF` to `armor/vault01/outfitm.pmdl` WITH `txst_diffuse_str_id` resolving to `textures/armor/vault21/vault21suit.ptex` and `txst_submesh_slot == 0`.
   - `CREA` `0x00108001` resolves `model_path` to `meshes/creatures/gecko/nvgecko.pmdl`.
   - `NPC_` `0x00104C22` resolves `race_form_id`, `armor_form_id`, `weapon_form_id`, `head_str_id`.
   - `cell_refs.pref` `FnvPspCellSpan` directory finds `DocMitchellsHouse` with `ref_count >= 60`, `CONT` `lock_level > 0`, and `XTEL` door pointing to `TestBasement` `0x00104C1D`.
   - `mojave_land.plnd` preserves distinct `world_form_id` entries for both worldspaces AND `data/land_tiles/land_000da726_...ptex` exists and has valid `FNVPSP_MAGIC_PTEX` header + blended pixels.

- [ ] **Step 2: Run test to verify it fails**

Run: `cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ipipeline_core tests/test_v22_esm_tex.c pipeline_core/{bsa_tool,esm_tool,tex_tool,pipeline_main}.c ...`
Expected: FAIL (missing `esm_build_index_ex`, `tex_bake_land_tile_ptex`, `bsa_compare_load_order`).

- [ ] **Step 3: Implement deterministic BSA ordering, full v2 ESM parser, BGRA verification & 1-pass `LAND` tile baker**

- `bsa_tool.c`: implement `bsa_compare_load_order()` ranking base archives (0..5) before DLCs (DeadMoney=10, HonestHearts=20, OWB=30, LonesomeRoad=40, GRA=50, Preorder=60).
- `tex_tool.c`: verify `decode_dds_to_rgba()` inspects `ddpf.r_mask`/`b_mask` for uncompressed 24/32-bit DDS so BGRA8888 swaps B<->R cleanly; implement `tex_bake_land_tile_ptex()` blending 4 quadrants (`BTXT` base + `ATXT`/`VTXT` 17×17 bilinear alpha overlay) into 128×128 CLUT8 swizzled + mipmapped `.ptex`.
- `esm_tool.c`: parse `TXST`, `MODS`/`MO2S`/`MO3S`/`MO4S`, `RACE`, `NPC_` (`RNAM`, `HNAM`, `CNTO`, `TPLT`, `VTCK`), `CREA` (`NIFZ` joined to `MODL` directory), `ARMO`/`ARMA` (prefer `MOD2`/`MOD3` biped), `LTEX`, `LAND` (`VHGT` + `BTXT` + `ATXT`/`VTXT` per `world_form_id`), `REFR` (`XLOC`, `XOWN`, `XTEL`, `XESP`, `XSCL`, `DATA`), write sorted `FnvPspCellSpan` directory + full refs in `cell_refs.pref`, expanded `world_assets.pmap`, `mojave_land.plnd` with `world_form_id`, and invoke `tex_bake_land_tile_ptex()`. Guard all `snprintf` sizes for Linux/Windows GCC `-Werror=format-truncation`.

- [ ] **Step 4: Run test to verify it passes**

Run: `cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ipipeline_core tests/test_v22_esm_tex.c pipeline_core/{bsa_tool,esm_tool,tex_tool}.c -lz -lm -o /tmp/t_esm && /tmp/t_esm`
Expected: PASS (`ALL V22 ESM, TXST, BGRA & LAND SPLAT TESTS PASSED`).

- [ ] **Step 5: Commit**

```bash
git add pipeline_core/ tests/test_v22_esm_tex.c
git commit -m "feat(pipeline): add TXST/MODS, RACE/NPC/CREA NIFZ, indexed cell_refs.pref & 1-pass LAND baking"
```

---

### Task 4: Gamebryo v34 NIF + Havok Bounds + `.kf` + Unfiltered Asset Extraction + UI/Cutscene Staging

**Files:**
- Modify: `pipeline_core/nif_tool.c`, `pipeline_core/pipeline_main.c`, `pipeline_core/profile_tool.c`
- Create: `tests/test_v22_nif_pipeline.c`

**Interfaces:**
- Consumes: Task 1 v2 formats (`FNVPSP_MAX_SUBMESHES=16`, `FnvPspModelHeader`), Task 3 `esm_build_index_ex` & `bsa_compare_load_order`.
- Produces:
  - `nif_convert_to_pmdl()` emitting v2 `.pmdl` with 16 submeshes, `submesh_alpha_mask`, `submesh_double_sided_mask`, `bounds_min[3]`/`bounds_max[3]`, `havok_min[3]`/`havok_max[3]`, `FNVPSP_PMDL_FLAG_INTERIOR_SHELL`, `FNVPSP_PMDL_FLAG_HAS_HAVOK`.
  - Unfiltered retail conversion in `pipeline_run_build()` (architecture kits, walls/floors/ceilings/doors/windows/signs, hats/helmets/hair/heads, female & male armor, all creatures, `textures/interface/*.ptex` with exact `src_w`/`src_h`, `.kf` -> `data/anims/*.panm`, `.bik` -> `data/video/*.mps` + `*.mp3` via `posix_spawn`/`_spawnvp`).
  - Updated `--self-test` emitting a complete v2 retail-structured test fixture (including Doc Mitchell's House interior shell + furniture, Vault 21 `TXST` swap, `land_tiles/`, `textures/interface/`).

- [ ] **Step 1: Write failing test `tests/test_v22_nif_pipeline.c`**

Test:
1. Synthetic Gamebryo v20.2.0.7 (`user_ver2=34`) NIF with 10 submeshes (`NiTriShapeData` + `NiTriStripsData`), `NiStencilProperty` (double-sided bits 10..11), `NiAlphaProperty` (alpha-test bit 9), `BSShaderPPLightingProperty` (`num_extra_data=1`), `bhkBoxShape` half-extents, and `NiSkinData` overall transform -> `nif_convert_to_pmdl()` -> assert `submesh_count == 10`, `submesh_double_sided_mask != 0`, `submesh_alpha_mask != 0`, `FNVPSP_PMDL_FLAG_HAS_HAVOK` set, valid `bounds_min`/`bounds_max` and `havok_min`/`havok_max`.
2. Verify interior architecture path (e.g. `gs_house_int_room01.nif`) receives `FNVPSP_PMDL_FLAG_INTERIOR_SHELL`.
3. Run built `./pipeline_core/fnv-pipeline --self-test --output /tmp/fnv22_st` and verify exit code `0`, v2 `cell_refs.pref` `FnvPspCellSpan` directory, `world_assets.pmap` Vault 21 `TXST` entry, `land_tiles/`, `textures/interface/`, `fnv_psp.cfg` (`edram_4mb_prx=0`), and non-zero exit on unwritable output `/dev/null/impossible`.

- [ ] **Step 2: Run test to verify it fails**

Run: `make -C pipeline_core clean all && cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ipipeline_core tests/test_v22_nif_pipeline.c pipeline_core/nif_tool.c -lm -o /tmp/t_nif && /tmp/t_nif`
Expected: FAIL (compile error / missing v2 header fields or self-test v2 outputs).

- [ ] **Step 3: Upgrade `nif_tool.c`, `pipeline_main.c`, and `profile_tool.c`**

- `nif_tool.c`: parse `NiStencilProperty` (flags bits 10..11 -> `submesh_double_sided_mask`), `NiAlphaProperty` (`submesh_alpha_mask`), dynamic `num_extra_data`, `has_tangents` `0x1000`, `NiTriStripsData` strip unpacking, `NiSkinData` overall transform, `bhkBoxShape` / `bhkConvexVerticesShape` Havok bounds, raw `bounds_min`/`bounds_max`, and interior-shell path/geometry classification (`FNVPSP_PMDL_FLAG_INTERIOR_SHELL`). Expand `nif_bake_panm()` for humanoid + creature `.kf` clips.
- `pipeline_main.c`: sort BSAs via `bsa_compare_load_order()`; remove `is_bad_arch`/`is_bad_part`/`is_bad_crea` exclusions for retail conversion (keep `model_catalog.txt` expanded for fallback lookup, while ALL converted `.pmdl` and `.ptex` stay on disk by exact Bethesda relative path for FormID-driven `world_assets.pmap` loading!); extract and convert `textures/interface/*.dds` -> `data/textures/interface/*.ptex` (`FNVPSP_PTEX_FLAG_UI_SPRITE`); transcode `.bik` -> 480×272 H.264/MPEG-PS `.mps` + paired 44.1 kHz stereo `.mp3` via `posix_spawn`/`_spawnvp` (no `system()` shell strings!); update `--self-test` fixture to emit full v2 files.
- `profile_tool.c`: write `edram_4mb_prx=0` default in `fnv_psp.cfg` and v0.22.0 metrics.

- [ ] **Step 4: Run test to verify it passes**

Run: `make -C pipeline_core clean all && cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ipipeline_core tests/test_v22_nif_pipeline.c pipeline_core/nif_tool.c -lm -o /tmp/t_nif && /tmp/t_nif`
Expected: PASS (`ALL V22 NIF V34 & PIPELINE E2E TESTS PASSED`).

- [ ] **Step 5: Commit**

```bash
git add pipeline_core/ tests/test_v22_nif_pipeline.c
git commit -m "feat(pipeline): Gamebryo v34 NIF/Havok/16-submesh, unfiltered retail extraction & UI/MPS staging"
```

---

### Task 5: True Gamebryo Exterior Worldspace, Rust Streaming Core, Recursive `XTEL` Interiors, Concave-Safe Collision & Save v11

**Files:**
- Modify: `psp_rust_core/include/fnv_psp_rs.h`, `psp_rust_core/src/world_stream.rs`, `psp_rust_core/src/terrain.rs`, `psp_rust_core/src/lib.rs`
- Modify: `psp_engine/src/engine_types.h`, `psp_engine/src/engine_world.c`, `psp_engine/src/engine_assets.c`, `psp_engine/src/engine_physics.c`, `psp_engine/src/engine_save.c`, `psp_engine/src/engine_logic_bridge.c`
- Create: `tests/test_v22_world_save.c`

**Interfaces:**
- Consumes: Task 1–4 v2 formats (`FnvPspCellSpan`, `FnvPspAssetMapEntry`, `FnvPspLandCell.world_form_id`, `FNVPSP_PMDL_FLAG_INTERIOR_SHELL`), Task 2 `assets_resolve_file_path()`.
- Produces:
  - `FNV_GB_UNIT_SCALE (1.0f / 70.0f)`, `FNV_GB_CELL_M (4096.0f / 70.0f)` (`58.514286f`)
  - `void world_enter_cell_xtel(EngineState *s, uint32_t dst_cell_id, uint32_t dst_world_id, Vec3 dst_pos, float dst_yaw, int dst_is_interior, const char *label)` (pushes `cell_stack[8]`, loads all retail refs via `FnvPspCellSpan`, spawns live `CONT`/`ACHR`/`ACRE`/`DOOR`/`ACTI`/`TERM` + flagship fallback protection)
  - `int world_pop_cell_stack(EngineState *s)` (cleanly returns up recursive interior chains)
  - `void world_stream_exterior_ring(EngineState *s, int force)` (3×3 Gamebryo cell streaming across `WastelandNV` and all 5 DLC worldspaces using `world_form_id`)
  - `void physics_resolve_actor_props_obb(Vec3 *pos, float radius, const WorldProp *props, int prop_count)` (skips `is_interior_shell` / non-solid decor, resolves tight 2D circle-vs-rotated-OBB sliding)
  - Save v11 (`FNV_SAVE_VERSION = 11u`) `save_game_slot()` / `load_game_slot()` (persists `world_form_id`, `current_cell_id`, `cell_stack[8]`, clamped `world_mem` & inventory; cleanly rejects Save v10)

- [ ] **Step 1: Write failing tests — Rust unit tests + `tests/test_v22_world_save.c` (covers Review Focus #3 & #4)**

Test:
1. Rust `cargo test --lib`: verify `fnv_rs_plan_stream` computes exact `58.514286m` Gamebryo cell grid `(gx, gy)` up to `±3600m` and `fnv_rs_terrain_height` respects `retail_land_active` (no synthetic hub pad flattening).
2. `tests/test_v22_world_save.c`:
   - Boot against `--self-test` v2 fixture, enter Doc Mitchell's House (`0x00104C1C`): assert `s.retail_interior_loaded == 1`, retail room shell (`is_interior_shell == 1`) + furniture spawned with `use_raw_scale == 1`, player walks cleanly across the room without being ejected by the concave room shell while solid rotated furniture blocks movement tightly.
   - Chain `Goodsprings (ext) -> Doc Mitchell's House (int) -> Basement (int)` via `world_enter_cell_xtel()`, verify `cell_stack_depth == 2`, pop back to Doc Mitchell's House and back to Goodsprings with exact restored coordinates.
   - Loot a retail `CONT` container and kill a hostile retail `ACHR`/`ACRE` inside a non-flagship `XTEL` interior, save via Save v11, reload into fresh `EngineState`, assert dead/looted persistence + `world_form_id` + `cell_stack` restored.
   - Write a Save v10 header (`version == 10`) -> assert `load_game_slot()` returns error and sets incompatibility message; write a Save v11 with out-of-range `world_mem.dead_count = 9999` & `cell_stack_depth = 99` -> assert safe clamping on load.
   - Stream exterior cells in `WastelandNV` (`0x000DA726`) and `Zion` (`0x02001000`) -> assert distinct `world_form_id` height lookups and `land_<world_hex>_<gx>_<gy>.ptex` resolution.

- [ ] **Step 2: Run tests to verify they fail**

Run: `(cd psp_rust_core && cargo test --lib)` and compile `tests/test_v22_world_save.c`
Expected: FAIL (missing `world_enter_cell_xtel`, Save v11, `cell_stack`, OBB collision).

- [ ] **Step 3: Implement Rust core updates, Gamebryo worldspace, recursive `XTEL` interiors, OBB collision & Save v11**

- `psp_rust_core/`: update `FNV_RS_WORLD_HALF = 3600.0f`, `58.514286f` cell coordinates, add `retail_land_active` flag in `RsPointQuery` / `RsTerrainGridReq` (keeping exact 13-symbol O32 ABI untouched!).
- `engine_types.h`: bump `MAX_PROPS = 512`, `MAX_LOADED_MODELS = 192`, `MAX_TEX_SLOTS = 512`; add `CellStackFrame cell_stack[8]`, `cell_stack_depth`, `active_world_form_id`, `active_cell_form_id`, `retail_interior_loaded`; add `WorldProp.{use_raw_scale, rot_x, rot_z, raw_scale, txst_tex_slot, txst_submesh_slot, is_interior_shell, ref_form_id, lock_level, is_owned}` and `ActorEntity.{ref_form_id, head_model_idx, hair_model_idx, hat_model_idx, weap_model_idx, txst_tex_slot, txst_submesh_slot, face_tex_slot}`.
- `engine_assets.c`: implement v2 `FnvPspCellSpan` O(log N) lookup + LRU model eviction (`last_used_frame` on `LoadedModel`) + v2 `world_assets.pmap` lookup (fixing the inverted `assets_lookup_form_disk(...) == 0` bug!) + `world_form_id`-keyed `mojave_land.plnd` + `land_<world_hex>_<gx>_<gy>.ptex` loader.
- `engine_world.c`: implement true Gamebryo exterior coordinates (`x/70, -y/70, z/70`), re-anchor quests/vendors/companions/markers/DLC entry points, implement `world_stream_exterior_ring()` (3×3 cell grid, prioritizing large architecture -> doors/containers -> props -> clutter up to `MAX_PROPS`), implement `world_enter_cell_xtel()` + `world_pop_cell_stack()` spawning live `CONT`/`ACHR`/`ACRE`/`DOOR`/`ACTI`/`TERM` across all retail interiors + flagship hook fallback protection.
- `engine_physics.c`: implement `physics_resolve_actor_props_obb()` skipping `is_interior_shell` & decor, projecting actor circle into each prop's `-yaw` local space for tight rotated-OBB sliding.
- `engine_save.c`: bump `FNV_SAVE_VERSION = 11u`, persist `active_world_form_id`, `active_cell_form_id`, `cell_stack[8]`, `cell_stack_depth`, clamp all counts on load, cleanly reject `version != 11u`.

- [ ] **Step 4: Run tests to verify they pass**

Run: `(cd psp_rust_core && cargo test --lib && cargo build --release)` and run `/tmp/t_world_save`
Expected: PASS (all Rust tests green + `ALL V22 WORLD, XTEL, OBB COLLISION & SAVE V11 TESTS PASSED`).

- [ ] **Step 5: Commit**

```bash
git add psp_rust_core/ psp_engine/src/ tests/test_v22_world_save.c
git commit -m "feat(world): true Gamebryo coordinates, 3x3 cell streaming, recursive XTEL interiors, OBB collision & Save v11"
```

---

### Task 6: Retail-First 3D Renderer, Character/Armor/TXST/Creature/DLC Binding & Paired Cutscenes

**Files:**
- Modify: `psp_engine/src/engine_gfx.c`, `psp_engine/src/engine_assets.c`, `psp_engine/src/engine_media.c`, `psp_engine/src/engine_audio.c`
- Create: `tests/test_v22_gfx_retail.c`

**Interfaces:**
- Consumes: Task 4 v2 `.pmdl` (`submesh_alpha_mask`, `submesh_double_sided_mask`, raw `bounds_min`/`bounds_max`), Task 5 `WorldProp`/`ActorEntity` retail fields & `land_<world_hex>_<gx>_<gy>.ptex`.
- Produces:
  - `int gfx_resolve_prop_submesh_tex(const EngineState *s, const WorldProp *p, const LoadedModel *m, int submesh_idx)` (honors `TXST` override and `m->submesh_tex[si]` with ZERO `p->kind == 2` rock overwrite)
  - `int gfx_resolve_char_submesh_tex(const EngineState *s, const ActorEntity *a, int is_courier, const LoadedModel *m, int submesh_idx)` (honors `TXST` override and `m->submesh_tex[si]` with ZERO flat `s->npc_tex_slots` overwrite when retail texture is loaded)
  - `int media_open_cutscene(const EngineState *s, const char *stem)` (resolves `.mps` + paired `.mp3` via `assets_resolve_file_path()` and starts synced audio)

- [ ] **Step 1: Write failing test `tests/test_v22_gfx_retail.c`**

Test:
1. Courier 6 wearing Vault 21 Jumpsuit (`0x0010D8DF`) with `txst_tex_slot = 42, txst_submesh_slot = 0` -> `gfx_resolve_char_submesh_tex()` returns `42` on submesh `0` (NOT base Vault 101 slot, NOT flat `npc_tex_slots`).
2. Doc Mitchell & Powder Ganger with real retail `.pmdl` (`m->submesh_tex[0] = 17`) -> `gfx_resolve_char_submesh_tex()` returns `17` (proving fake `s->npc_tex_slots[1..5]` overwrite is gone!).
3. Retail static prop (`p->kind == 2`, `p->use_raw_scale == 1`, `m->submesh_count == 3`, `m->submesh_tex = {10, 11, 12}`) -> `gfx_resolve_prop_submesh_tex()` returns `10, 11, 12` (proving `s->rock_tex_slot` overwrite is gone!).
4. Creature species & DLC characters (Gecko, Deathclaw, Securitron, Joshua Graham, Ulysses, Ghost Person) bind distinct retail `.pmdl` slots when present in `world_assets.pmap` / `data/meshes/` rather than being forced to `model_idx = -1`.
5. `s.retail_interior_loaded == 1` suppresses `draw_interior_room_shell()`; `media_open_cutscene(&s, "FNVIntro")` resolves paired `.mps` and `.mp3` across dual-root VFS cleanly.

- [ ] **Step 2: Run test to verify it fails**

Run: `cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ifnv_decomp_bridge -Ipsp_engine/src -Ipsp_rust_core/include tests/test_v22_gfx_retail.c ...`
Expected: FAIL (missing resolvers / legacy overwrites still present).

- [ ] **Step 3: Implement retail-first 3D rendering, full character/creature/DLC binding & paired `.mps`/`.mp3` playback**

- `engine_gfx.c`:
  - Update `draw_pmdl_prop()`: when `p->use_raw_scale == 1`, apply exact Gamebryo `FNV_GB_UNIT_SCALE * p->raw_scale` and full 3-axis Euler rotation (`rot_x`, `yaw`, `rot_z`) without bounding-box squashing; iterate all `m->submesh_count` (`<= 16`), resolve texture via `gfx_resolve_prop_submesh_tex()`, honor `m->submesh_alpha_mask` (`GU_ALPHA_TEST`) and `m->submesh_double_sided_mask` (`sceGuDisable(GU_CULL_FACE)` vs `sceGuEnable(GU_CULL_FACE)`).
  - Update `draw_pmdl_character()`: iterate all `m->submesh_count`, resolve texture via `gfx_resolve_char_submesh_tex()`, attach retail `head_model_idx` + `face_tex_slot` + `hair_model_idx` + `hat_model_idx` at neck bone and `weap_model_idx` at right wrist bone.
  - Update `draw_desert_ground()`: bind each visible cell's baked 1-pass `land_<world_hex>_<gx>_<gy>.ptex` tile (1 draw call per cell!) when present, falling back to `s->ground_tex_slot` only if absent; suppress `draw_interior_room_shell()` whenever `s->retail_interior_loaded == 1`; apply 3-tier distance LOD (`Tier 0/1/2`) in frustum culler.
- `engine_assets.c`: stop rejecting `tex_is_non_western_surface()` for retail-mapped textures; remove the `model_idx = -1` hardcoding for DLC characters and bind per-species retail `CREA`/`NIFZ` meshes + `RACE` heads/hair/hats/weapons from `world_assets.pmap`.
- `engine_media.c` & `engine_audio.c`: implement `media_open_cutscene()` locating `.mps`/`.pmf` and paired `.mp3` via `assets_resolve_file_path()`, playing paired `.mp3` via `engine_audio` during `sceMpeg` playback (or 3D intro/ending slideshow fallback if `sceMpeg` fails).

- [ ] **Step 4: Run test to verify it passes**

Run: `cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ifnv_decomp_bridge -Ipsp_engine/src -Ipsp_rust_core/include tests/test_v22_gfx_retail.c ... -lm -o /tmp/t_gfx && /tmp/t_gfx`
Expected: PASS (`ALL V22 RETAIL GFX, TXST, CREATURE & MEDIA TESTS PASSED`).

- [ ] **Step 5: Commit**

```bash
git add psp_engine/src/ tests/test_v22_gfx_retail.c
git commit -m "feat(gfx): true Gamebryo multi-submesh/TXST rendering, retail characters/creatures/LAND & paired cutscenes"
```

---

### Task 7: Retail `textures/interface/` UI, Pip-Boy, Vault Boy & Loading Screen Rendering

**Files:**
- Modify: `psp_engine/src/engine_types.h`, `psp_engine/src/engine_assets.c`, `psp_engine/src/engine_ui.c`, `psp_engine/src/engine_gfx.c`
- Create: `tests/test_v22_ui_sprites.c`

**Interfaces:**
- Consumes: Task 4 `data/textures/interface/*.ptex` (`FNVPSP_PTEX_FLAG_UI_SPRITE`, `src_width`, `src_height`), Task 2 `assets_resolve_file_path()`.
- Produces:
  - `void assets_load_ui_sprites(EngineState *s)` (loads and pins title logo/backdrop, loading screen pool, Pip-Boy bezel, Vault Boy condition diagram, HUD brackets, crosshair, lockpick/terminal overlays into `s->ui_sprites`)
  - `void ui_calc_sprite_uv(uint16_t src_w, uint16_t src_h, uint16_t tex_w, uint16_t tex_h, int *out_u1, int *out_v1)` (exact non-POT texel sub-rect for `GU_SPRITES`)
  - `void ui_draw_sprite(int tex_slot, int x, int y, int w, int h, int u1, int v1, uint32_t tint_abgr)`

- [ ] **Step 1: Write failing test `tests/test_v22_ui_sprites.c` (covers Review Focus #5)**

Test:
1. `ui_calc_sprite_uv(480, 272, 512, 512, &u1, &v1)` returns `(480, 272)` (clamped to `<= tex_w, tex_h`, never stretching padded black texels onto the 480×272 screen!).
2. `assets_load_ui_sprites(&s)` against `--self-test` fixture loads and pins at least the title/loading/Pip-Boy/Vault-Boy sprite slots; against an empty directory leaves all slots `-1` and `engine_ui_draw_hud(&s)` succeeds with zero crash (clean vector fallback).
3. HUD theme color helper maps Amber / Green / White themes cleanly to sprite tint `ABGR`.

- [ ] **Step 2: Run test to verify it fails**

Run: `cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ifnv_decomp_bridge -Ipsp_engine/src -Ipsp_rust_core/include tests/test_v22_ui_sprites.c ...`
Expected: FAIL (missing `assets_load_ui_sprites`, `ui_calc_sprite_uv`).

- [ ] **Step 3: Implement retail `GU_SPRITES` UI bank & fallback drawing**

- Add `UiSpriteBank` struct to `engine_types.h` (storing `tex_slot`, `src_w`, `src_h`, `tex_w`, `tex_h` for title logo, title backdrop, up to 8 loading screens, Pip-Boy frame, Vault Boy limbs, HUD frame, crosshair, lockpick dial, terminal frame).
- Implement `assets_load_ui_sprites()` in `engine_assets.c` probing standard Fallout: New Vegas `textures/interface/...` `.ptex` paths via `assets_resolve_file_path()` and pinning loaded slots in VRAM.
- Implement `ui_calc_sprite_uv()` and `ui_draw_sprite()` (`GU_SPRITES | GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D`) in `engine_ui.c` / `engine_gfx.c`; draw retail sprites in `draw_title_screen()`, `engine_gfx_draw_boot_frame()` / loading transitions, `draw_fnv_bottom_left_hud()`, `draw_fnv_bottom_right_hud()`, Pip-Boy overlay, `draw_vault_boy_limbs()`, `draw_lockpick_overlay()`, and `draw_hack_overlay()`, with clean automatic fallback to `legacy-v0`'s vector primitives whenever a slot is `< 0`.

- [ ] **Step 4: Run test to verify it passes**

Run: `cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ifnv_decomp_bridge -Ipsp_engine/src -Ipsp_rust_core/include tests/test_v22_ui_sprites.c ... -lm -o /tmp/t_ui && /tmp/t_ui`
Expected: PASS (`ALL V22 RETAIL UI SPRITE TESTS PASSED`).

- [ ] **Step 5: Commit**

```bash
git add psp_engine/src/ tests/test_v22_ui_sprites.c
git commit -m "feat(ui): render retail textures/interface GU_SPRITES for HUD, Pip-Boy, Vault Boy & loading screens"
```

---

### Task 8: Cross-Platform Builders, Hybrid `<1.8 GB` Loose-File Exporter, Docs & CI Workflow

**Files:**
- Modify: `scripts/psp_image_export.py`
- Modify: `macos_app/Sources/{Models,ContentView,PipelineRunner,Components}.swift`
- Modify: `desktop_builder/fnv_psp_builder.py`
- Modify: `scripts/{build_app.sh,build_linux.sh,build_windows.ps1,export_release.sh,make_controls_guide_pdf.py}`
- Modify: `docs/ROADMAP.md`, `README.md`, `.github/workflows/build-cross-platform.yml`
- Create: `tests/test_v22_exporter_and_builders.py`

**Interfaces:**
- Consumes: Task 1–7 `fnv-pipeline`, `EBOOT.PBP`, `fnv_edram.prx`, loose-file `data/` layout.
- Produces:
  - `scripts/psp_image_export.py --hybrid-umd-limit-mb 1792 --sidecar-dir <dir>` partitioning loose `voices/`, `music/`, `movies/` (then excess DLC dirs) into `<sidecar>/PSP/GAME/FNVPSP/data/` whenever UMD core exceeds limit, failing loudly if un-splittable core exceeds limit.
  - Updated `v0.22.0` macOS arm64 SwiftUI app, Windows x64 `.zip`, Linux x64 `.tar.gz` (all with safe default-OFF `edram_4mb_prx` toggle + `PLUGINS.TXT` instructions and `1792 MiB` Hybrid UMD option).
  - Updated 4-page `docs/FNV_PSP_Controls_Guide.pdf`, `docs/ROADMAP.md`, and `README.md` (user's personal note preserved verbatim).

- [ ] **Step 1: Write failing test `tests/test_v22_exporter_and_builders.py`**

Test:
1. Run `scripts/psp_image_export.py` on a staged `v0.22.0` loose-file `FNVPSP/` folder (`EBOOT.PBP` or synthetic 260 KB PBP + `data/world_index.pidx` + `data/meshes/` + `data/voices/` 900 KB + `data/music/` 700 KB) with `--hybrid-umd-limit-mb 1 --sidecar-dir <sd> --verify`: assert core `.iso`/`.cso`/`.zso` created `< 1.2 MB`, `voices/` & `music/` moved to `<sd>/PSP/GAME/FNVPSP/data/`, and un-splittable oversized core exits non-zero.
2. Contract assertions on `macos_app/Sources/*.swift`, `desktop_builder/fnv_psp_builder.py`, `README.md` (user personal note verbatim + `v0.22.0`), and `.github/workflows/build-cross-platform.yml` (`edram_4mb_prx` default OFF + `PLUGINS.TXT` hint + all `test_v22_*` suites wired in CI).

- [ ] **Step 2: Run test to verify it fails**

Run: `python3 tests/test_v22_exporter_and_builders.py`
Expected: FAIL (`psp_image_export.py` lacks `--hybrid-umd-limit-mb` loose-file split; GUIs still reference `v0.21.1`).

- [ ] **Step 3: Implement loose-file Hybrid `<1.8 GB` exporter, update all 3 builders, docs & CI workflow**

- Port Hybrid `--hybrid-umd-limit-mb` / `--sidecar-dir` + oversize guard into `scripts/psp_image_export.py`, partitioning loose `data/voices`, `data/music`, `data/video` (then DLC folders) into `<sidecar>/PSP/GAME/FNVPSP/data/`.
- Update version strings to `0.22.0` across `macos_app/`, `desktop_builder/fnv_psp_builder.py`, `scripts/build_app.sh`, `scripts/build_linux.sh`, `scripts/build_windows.ps1`, `scripts/export_release.sh`, `scripts/make_controls_guide_pdf.py`.
- Add opt-in `edram_4mb_prx` toggle (default OFF + `ms0:/seplugins/PLUGINS.TXT` note) and Hybrid `<1.8 GB` UMD toggle in both SwiftUI and Tkinter builders.
- Update `docs/ROADMAP.md` and `README.md` (preserving `"Thanks to everyone who's been taking a look at this project..."` verbatim) and regenerate `docs/FNV_PSP_Controls_Guide.pdf`.
- Update `.github/workflows/build-cross-platform.yml` to compile and run ALL `v0.22.0` C, Rust, and Python tests on `ubuntu-latest` and build/self-test Windows x64 on `windows-latest`.

- [ ] **Step 4: Run test to verify it passes**

Run: `python3 tests/test_v22_exporter_and_builders.py && python3 -m py_compile desktop_builder/fnv_psp_builder.py scripts/psp_image_export.py scripts/make_controls_guide_pdf.py`
Expected: PASS (`ALL V22 EXPORTER & BUILDER CONTRACT TESTS PASSED`).

- [ ] **Step 5: Commit**

```bash
git add scripts/ macos_app/ desktop_builder/ docs/ README.md .github/ tests/test_v22_exporter_and_builders.py
git commit -m "feat(builders): v0.22.0 cross-platform builders, Hybrid <1.8GB loose-file exporter, docs & CI"
```

---

### Task 9: PSP Hardware Build, Static ELF Audit, Whole-Branch Review, Local Export & GitHub `v0.22.0` Release

**Files:**
- Build outputs in `dist/` (untracked)
- GitHub branches & release on `MrZum0/fnv-psp`

**Interfaces:**
- Consumes: Completed Tasks 1–8 on `main`.
- Produces: Verified `EBOOT.PBP`, `fnv_edram.prx`, signed `FNV PSP Builder.app`, `FNV-PSP-Builder-0.22.0-arm64.dmg`, `FNV-PSP-Builder-0.22.0-arm64.zip`, `FNV_PSP_Controls_Guide.pdf`, `SHA256SUMS.txt`, GitHub branch `archive-v2-alpha`, updated `main`, GitHub Release `v0.22.0` with all **8/8 cross-platform assets** & green CI.

- [ ] **Step 1: Build Rust MIPS2 core + PSP `EBOOT.PBP` + `fnv_edram.prx` and run strict ELF/hygiene audit**

Run:
```bash
python3 scripts/prepare_rust_psp_obj.py
make -C psp_engine clean all
psp-objdump -d psp_engine/fnv_psp.elf | grep -E "pspSdkLoadStartModule|sceGuSendList|add\.d|sub\.d|mul\.d|div\.d|cvt\.d" | wc -l  # MUST BE 0
psp-objdump -d psp_engine/src/engine_anim.o psp_engine/src/engine_gfx.o | grep -E "\b(lv\.q|sv\.q|vtfm4\.q|vscl\.q|vadd\.q|vsin\.s|vcos\.s|vrot\.p|vsqrt\.s|vrsq\.s).*\b[SCME][0-3][0-3][0-3]\b" | wc -l  # MUST BE 0
```
Expected: `EBOOT.PBP` & `fnv_edram.prx` built with `0` warnings; both audit counts `== 0`.

- [ ] **Step 2: Run full fresh verification across ALL C, Rust, and Python test suites**

Run all 7 suites (`psp_rust_core`, `test_v22_formats`, `test_v22_boot_vfs`, `test_v22_esm_tex`, `test_v22_nif_pipeline`, `test_v22_world_save`, `test_v22_gfx_retail`, `test_v22_ui_sprites`, `test_v22_exporter_and_builders.py`, plus legacy `test_engine_and_pipeline.c`).
Expected: 100% PASS, 0 failures.

- [ ] **Step 3: Fresh whole-branch code review & single fix pass (per executing-plans / subagent-driven workflow)**

Address all Critical/Important findings with TDD tests and re-verify Step 1 & Step 2 green.

- [ ] **Step 4: Build & code-sign local macOS release bundle (`dist/`)**

Run `./scripts/build_app.sh` + `hdiutil create` + `codesign --verify --deep --strict` + `shasum -a 256` -> `dist/SHA256SUMS.txt`.

- [ ] **Step 5: Push `archive-v2-alpha` and `main` (`v0.22.0`), publish GitHub Release `v0.22.0` & verify green Windows/Linux CI (8/8 assets)**

- Create `refs/heads/archive-v2-alpha` -> `f520756` on `MrZum0/fnv-psp` via `gh api`.
- Push exact `v0.22.0` commit tree to `refs/heads/main` on `MrZum0/fnv-psp` via `gh api` Git Data API (verifying bit-for-bit tree hash parity).
- Create draft release `v0.22.0` with WIP + MIT/zero-assets + AI disclaimers, upload all 6 local assets, publish `v0.22.0`, watch `Build Windows & Linux Builders` CI until BOTH `build-linux` and `build-windows` report `success`, and confirm `gh release view v0.22.0` shows all **8/8 assets** live.
