# Fallout: New Vegas PSP (`fnv-psp` v2) Clean-Slate Rebuild Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Archive `v0.21.1` to `legacy-v0` and rebuild `fnv-psp` from scratch on `main` as `v2.0.0-alpha.1` — a boot-verified, retail-data-first, all-in-one *Fallout: New Vegas* + 5-DLC PSP-2000/3000 hybrid port with cross-platform builders, Hybrid `<1.8 GB` UMD + `ms0:/` pack export, and illustrated documentation.

**Architecture:** Five strict layers replace the legacy ~31k-line monoliths: (1) versioned 16-byte-aligned binary containers & indexed `.ppak`/`.pvpk` archives (`common/fnvpsp_v2.h`), (2) FormID + `MODS`→`TXST` + `LAND` + `bhk*` + `.kf` + parallel 3-pass audio/video compiler (`pipeline_core/`), (3) audited `no_std` Rust MIPS2 core with concave capsule-vs-triangle collision (`psp_rust_core/`), (4) modular `<750`-line/file PSP engine opening 480×272 `GU_DIRECT` on Frame 0 before storage/AV/eDRAM/assets (`psp_engine/`), and (5) rebuilt Apple Silicon macOS SwiftUI, Windows x64, and Linux x64 builders + Hybrid ISO/CSO/ZSO exporter + docs.

**Tech Stack:** C11 (`clang`/`gcc`/`psp-gcc` `-Werror -Wdouble-promotion -fsingle-precision-constant`), `no_std` Rust MIPS2 (`nightly-2026-05-28-aarch64-apple-darwin` + `EABI32↔O32` trampoline), Sony PSP GU/VFPU/Media Engine (`sceMp3`/`sceMpeg`), SwiftUI (`arm64-apple-macos13.0`), Python 3 (Tkinter + ISO/CSO/ZSO + PDF generator), GitHub Actions CI.

**Spec:** [docs/superpowers/specs/2027-01-01-fnv-psp-v2-clean-slate-design.md](../specs/2027-01-01-fnv-psp-v2-clean-slate-design.md)

## Global Constraints

- Archive `14cfef1` (`v0.21.1`) to branch `legacy-v0` locally and on `MrZum0/fnv-psp` before replacing `main`; release clean rebuild as `v2.0.0-alpha.1` Pre-Release with all 8 cross-platform assets.
- Zero copyrighted Bethesda/Obsidian files ever committed or bundled; MIT license; WIP & AI-powered disclaimers; preserve user's personal `README.md` note verbatim.
- Boot-first contract: `gfx_init()` opens 480×272 `GU_DIRECT` (2×1 MiB lists) and renders Frame 0 before storage, AV modules, eDRAM checks, or asset loading.
- Zero user-mode `pspSdkLoadStartModule(..., PSP_MEMORY_PARTITION_KERNEL)` calls in `EBOOT.PBP`; auto-detect 4 MiB via `sceGeEdramGetSize()`, optional `kubridge` when `edram_4mb_prx=1`, restart on Pause Menu toggle.
- Zero VFPU writes into VRAM `0x04000000+`, zero `sceKernelDcacheWritebackRange()` on VRAM or unaligned `malloc()`, zero inline ASM touching `libpspgum` VFPU matrices `M000–M300` (use `M400–M700` only).
- Zero filename-substring texture/model heuristics (`strstr` guessing) and zero hardcoded proxy rooms; drive all assets from FormID → `MODL`/`MODS`→`TXST`/`RACE`/`NIFZ`/`LTEX`/`BSShaderTextureSet`.
- Strictly Third-Person Only (no first-person, no ADS), R-Trigger = Fire, L-Trigger = V.A.T.S., Analog Nub = Move, locked 30 FPS on PSP-2000/3000 (`MEMSIZE=1`) and macOS PPSSPP.
- Every `.c` file in `pipeline_core/` and `psp_engine/` MUST stay `<= 750` lines and compile cleanly under `-Wall -Wextra -Werror` (and `-Wdouble-promotion -fsingle-precision-constant` on PSP).
- Folder export stays 100% self-contained; `.ISO`/`.CSO`/`.ZSO` builds `>1.75 GiB` emit a bootable `<1.8 GB` core disc image + auto-mounted `ms0:/PSP/GAME/FNVPSP/packs/` sidecars.

## Review Focus

1. **Missing/corrupt `.ppak`/`.pvpk` or absent `ms0:/` sidecar pack on UMD boot** — `pak_vfs` must validate magic/bounds and degrade gracefully (missing voice = silent, missing pack = diagnostic notice) without crashing (pinned in Task 5).
2. **`ARMO` `MODS`→`TXST` referencing a Windows-cased/backslashed or missing DDS path in BSA** — `bsa_reader`/`esm_parser`/`nif_compiler` must normalize paths case-insensitively and fall back to the mesh's base `BSShaderTextureSet` rather than binding invalid slot `-1` (pinned in Task 3).
3. **Skinned NIF vertices with >2 bone influences or zero weight sum (`0.0`)** — `nif_compiler` must select top-2 weights, renormalize to `w0 + w1 == 255` (or root bone `0` with weight `255` when sum is `0`), and never divide by zero or emit `NaN` (pinned in Task 3).
4. **Concave interior corner/doorway hitting two wall triangles simultaneously** — `collide.rs` must run up to 4 iterative capsule slide/depenetration passes so the player walks smoothly through Doc Mitchell's doorways without trapping or tunneling (pinned in Task 2 & Task 7).
5. **Launching `EBOOT.PBP` with zero `data/` directory present on Memory Stick** — `boot.c` must still display Frame 0 with an explicit Mojave Amber `NO DATA PACKS FOUND` diagnostic screen and clean `[HOME]` exit or built-in diagnostic room instead of crashing or black-screening (pinned in Task 5).

---

### Task 1: Archive `legacy-v0` & Establish Clean-Slate v2 Binary/Bridge Contracts

**Files:**
- Preserve: `LICENSE`, `docs/superpowers/`, `scripts/prepare_rust_psp_obj.py`, `psp_engine/src/rust_o32_trampoline.S`, `psp_engine/edram_prx/{Makefile,exports.exp,ge_stub.S,main.c}`
- Create: `common/fnvpsp_v2.h`, `fnv_decomp_bridge/fnv_decomp_bridge.h`, `fnv_decomp_bridge/README.md`, `tests/test_v2_formats.c`
- Remove from `main` (preserved on `legacy-v0`): legacy monoliths under `common/fnvpsp_formats.h`, `pipeline_core/*.c`, `psp_engine/src/engine_*.c`

**Interfaces:**
- Produces (`common/fnvpsp_v2.h`): magic constants (`FNV2_MAGIC_PIDX`, `PPAK`, `PCEL`, `PLND`, `PMDL`, `PANM`, `PTEX`, `PMRK`, `PITM`, `PSTO`, `PVOX`, `PVPK`, `SAV2`), version `FNV2_FORMAT_VERSION = 2`, packed/aligned structs (`Fnv2PackHeader`, `Fnv2PackEntry`, `Fnv2WorldIndexHeader`, `Fnv2CellHeader`, `Fnv2CellRef`, `Fnv2LandHeader`, `Fnv2ModelHeader`, `Fnv2Submesh`, `Fnv2Vertex`, `Fnv2SkinWeight`, `Fnv2ColTri`, `Fnv2AnimHeader`, `Fnv2BoneKey`, `Fnv2TexHeader`, `Fnv2MarkerRec`, `Fnv2ItemRec`, `Fnv2RaceRec`, `Fnv2NpcRec`, `Fnv2QuestRec`, `Fnv2DialRec`, `Fnv2NoteRec`, `Fnv2VoiceIndexHeader`, `Fnv2VoiceEntry`, `Fnv2SaveFile`).
- Produces (`fnv_decomp_bridge/fnv_decomp_bridge.h`): FormID-driven `Fnv2PlayerStats`, `Fnv2Inventory`, `Fnv2WeaponState`, `Fnv2QuestRuntime`, `Fnv2CompanionState`, `Fnv2WorldMem`, `fnv2_calc_damage(...)`, `fnv2_calc_vats_hit(...)`, `fnv2_apply_implant(...)`, `fnv2_has_perk(...)`.

- [ ] **Step 1: Archive `v0.21.1` (`14cfef1`) to `legacy-v0` locally and on GitHub**

Announce GitHub branch creation to user, then run:
```bash
git branch legacy-v0 14cfef1
/Users/reuben/.gemini/config/plugins/github/skills/github/scripts/gh api -X POST repos/MrZum0/fnv-psp/git/refs -f ref=refs/heads/legacy-v0 -f sha=14cfef1
```
Expected: `legacy-v0` ref points to `14cfef1` both locally and on `MrZum0/fnv-psp`.

- [ ] **Step 2: Write failing layout & contract test `tests/test_v2_formats.c`**

Assert all v2 struct sizes, 16-byte alignment constraints for DMA/GE headers, `sizeof(Fnv2VoiceIndexHeader) <= 448`, `FNV2_FORMAT_VERSION == 2`, magic fourCC values, and FormID-driven `Fnv2SaveFile` CRC32 header fields.

- [ ] **Step 3: Run test to verify it fails**

Run: `cc -std=c11 -Wall -Wextra -Werror -Icommon -Ifnv_decomp_bridge tests/test_v2_formats.c -o /tmp/test_v2_formats`
Expected: FAIL (`common/fnvpsp_v2.h` not found).

- [ ] **Step 4: Clean legacy monolith files from `main` and create `common/fnvpsp_v2.h` + `fnv_decomp_bridge/fnv_decomp_bridge.h`**

Keep `LICENSE`, `.gitignore`, `docs/superpowers/`, `scripts/prepare_rust_psp_obj.py`, `psp_engine/edram_prx/`, and `psp_engine/src/rust_o32_trampoline.S`; remove legacy `v0.21` C monoliths from working tree. Define all exact v2 binary structs and FormID bridge types in `common/fnvpsp_v2.h` and `fnv_decomp_bridge/fnv_decomp_bridge.h`.

- [ ] **Step 5: Run test to verify it passes and commit**

Run: `cc -std=c11 -Wall -Wextra -Werror -Icommon -Ifnv_decomp_bridge tests/test_v2_formats.c -o /tmp/test_v2_formats && /tmp/test_v2_formats`
Expected: PASS (`ALL V2 FORMAT CONTRACT TESTS PASSED`). Commit `"feat(v2): establish clean-slate binary container and FormID bridge contracts"`.

---

### Task 2: Audited `no_std` Rust MIPS2 Core (`psp_rust_core/`)

**Files:**
- Create/Replace: `psp_rust_core/Cargo.toml`, `psp_rust_core/include/fnv_psp_rs.h`, `psp_rust_core/src/{lib,cull,stream,terrain,collide,combat,skin}.rs`
- Modify: `psp_engine/src/rust_o32_trampoline.S` (add O32↔EABI32 thunks for `fnv_rs_collide_capsule_mesh` and `fnv_rs_skin_verts_lbs`)

**Interfaces:**
- Consumes: `common/fnvpsp_v2.h` layout conventions (`Fnv2ColTri`, `Fnv2SkinWeight`, `Fnv2Vertex`).
- Produces (`fnv_psp_rs.h` / `extern "C"`):
  - `uint32_t fnv_rs_cull_aabbs_frustum(const FnvRsFrustum *fr, const FnvRsAabb *boxes, uint8_t *vis_out, uint32_t count)`
  - `uint32_t fnv_rs_stream_plan(int32_t cell_x, int32_t cell_y, FnvRsCellCoord out_cells[9])`
  - `float fnv_rs_terrain_sample_height(const float *grid, uint32_t dim, float u, float v, float *out_ny)`
  - `uint32_t fnv_rs_collide_capsule_mesh(FnvRsCapsule *cap, const FnvRsColTri *tris, uint32_t tri_count, uint32_t max_iters)` (Review Focus #4: 4-iteration smooth doorway slide!)
  - `void fnv_rs_combat_damage(const FnvRsHitIn *in, FnvRsHitOut *out)` (DT/DR 20% floor, ammo `STD/HP/AP/OC/MC`, limb/crit)
  - `void fnv_rs_skin_verts_lbs(const FnvRsSkinVert *rest, const FnvRsSkinWeight *weights, const float (*bone_mats)[12], FnvRsSkinVert *out, uint32_t count)`

- [ ] **Step 1: Write Rust unit tests in `psp_rust_core/src/{cull,stream,terrain,collide,combat,skin}.rs`**

Include tests for: 6-plane AABB inside/outside/detail-distance culling, 3×3 O(1) cell ring generation, bilinear terrain height sampling, **Review Focus #4** (capsule entering a 90° concave doorway corner touching two wall triangles simultaneously slides smoothly without NaN or tunneling), FNV DT 20% minimum damage floor + AP/HP ammo multipliers, and 2-bone LBS identity + 90° bone rotation.

- [ ] **Step 2: Run `cargo test` to verify failing/red state before implementation**

Run: `cd psp_rust_core && cargo test --lib`
Expected: FAIL (unimplemented functions).

- [ ] **Step 3: Implement all 6 `no_std` Rust modules, `fnv_psp_rs.h`, and update `rust_o32_trampoline.S`**

Keep strictly `f32` (`0` `f64` operations), zero heap allocations, deterministic math.

- [ ] **Step 4: Verify host `cargo test` AND `mipsel-sony-psp` cross-compile + O32 ELF audit**

Run:
```bash
cd psp_rust_core && cargo test --lib
cargo +nightly-2026-05-28-aarch64-apple-darwin build -Z build-std=core --target mipsel-sony-psp --release
python3 ../scripts/prepare_rust_psp_obj.py target/mipsel-sony-psp/release/libfnv_psp_rs.a /tmp/fnv_psp_rs_mips.o
```
Expected: All Rust tests PASS; `prepare_rust_psp_obj.py` reports `0` double-precision FPU instructions, `0` undefined symbols, and all 6 exported symbols present. Commit `"feat(rust): rebuild audited no_std MIPS2 core with concave capsule-triangle collision"`.

---

### Task 3: Portable Asset Pipeline — BSA/ESM/`TXST`/`MODS`/`LTEX` & NIF/`.kf`/Texture Compilers (`pipeline_core/`)

**Files:**
- Create: `pipeline_core/pipeline_v2.h`, `pipeline_core/bsa_reader.c`, `pipeline_core/esm_parser.c`, `pipeline_core/nif_compiler.c`, `pipeline_core/kf_compiler.c`, `pipeline_core/tex_compiler.c`
- Test: `tests/test_pipeline_compilers.c`

**Interfaces:**
- Consumes: `common/fnvpsp_v2.h`.
- Produces (`pipeline_v2.h`):
  - `int bsa_pool_open(BsaPool *pool, const char *data_dir)` / `int bsa_pool_read(const BsaPool *pool, const char *rel_path, uint8_t **out_buf, uint32_t *out_sz)` (case-insensitive & slash-normalized)
  - `int esm_load_order(EsmDatabase *db, const char *data_dir)` (parses `FalloutNV.esm` + 5 DLC ESMs: `WRLD`, `CELL`, `LAND`, `LTEX`, `TXST`, `REFR`/`XTEL`/`XMRK`/`XLOC`/`XOWN`, `STAT`/`ACTI`/`DOOR`/`CONT`/`FURN`/`MSTT`, `RACE`, `NPC_`, `CREA`/`NIFZ`, `FACT`, `WEAP`, `ARMO`/`MODS`→`TXST`, `AMMO`, `ALCH`, `QUST`, `DIAL`, `INFO`/`ANAM`/`CTDA`/`TCLT`, `NOTE`, `TERM`)
  - `int nif_compile_to_pmdl(const uint8_t *nif_bytes, uint32_t nif_sz, const BsaPool *bsa, uint32_t max_verts, CompiledModel *out)`
  - `int kf_compile_to_panm(const uint8_t *kf_bytes, uint32_t kf_sz, uint8_t rig_kind, CompiledAnim *out)`
  - `int tex_compile_dds_to_ptex(const uint8_t *dds_bytes, uint32_t dds_sz, uint16_t max_dim, int alpha_tested, CompiledTex *out)`
  - `int tex_bake_land_cell_ptex(const EsmLandCell *land, const EsmDatabase *db, const BsaPool *bsa, CompiledTex *out)`

- [ ] **Step 1: Write failing unit test suite `tests/test_pipeline_compilers.c`**

Synthesize valid minimal BSA v104, ESM (`TES4`/`GRUP`/`WRLD`/`CELL`/`LAND`/`LTEX`/`TXST`/`ARMO` with `MODS` Vault 21 override/`NPC_`/`RACE`/`QUST`/`DIAL`/`INFO`/`NOTE`/`XMRK`/`XTEL`), Gamebryo `user_ver==11` NIF (with `NiNode` transform, `NiSkinInstance`+`NiSkinData`, `1stperson` & `MeatCap` branches, `NiAlphaProperty` threshold `128`, `NiStencilProperty` double-sided, and `bhkBoxShape`), `.kf`, and DDS (`DXT1`/`DXT5`). Assert:
- Vault 21 `ARMO` resolves its `MODS`→`TXST` Vault 21 diffuse texture (not Vault 101 default).
- **Review Focus #2:** Uppercase/backslash `MODS`→`TXST` path resolves in BSA; missing `TXST` falls back cleanly to base `BSShaderTextureSet`.
- **Review Focus #3:** Skinned vertex with 4 influences or `0.0` weight sum normalizes cleanly to `w0 + w1 == 255` with zero `NaN` positions and `1stperson`/`MeatCap` stripped.
- `NiAlphaProperty` preserves transparent CLUT index `0` and `double_sided == 1`.
- `tex_bake_land_cell_ptex` produces valid swizzled 128×128 CLUT8 `.ptex` with zero pure-black unblended pixels.
- Concave/static NIF outputs non-empty `Fnv2ColTri` collision triangles.

- [ ] **Step 2: Run test to verify it fails**

Run: `cc -std=c11 -Wall -Wextra -Werror -Icommon -Ipipeline_core tests/test_pipeline_compilers.c -o /tmp/test_pipeline_compilers`
Expected: FAIL (missing `pipeline_core/*.c`).

- [ ] **Step 3: Implement `pipeline_v2.h`, `bsa_reader.c`, `esm_parser.c`, `nif_compiler.c`, `kf_compiler.c`, `tex_compiler.c` (each `<= 650` lines)**

Use exact FormID / `MODS`→`TXST` / `BSShaderTextureSet` lookups (zero filename substring heuristics!).

- [ ] **Step 4: Run test and line-count check to verify PASS, then commit**

Run:
```bash
cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ipipeline_core tests/test_pipeline_compilers.c pipeline_core/{bsa_reader,esm_parser,nif_compiler,kf_compiler,tex_compiler}.c -lz -lm -o /tmp/test_pipeline_compilers && /tmp/test_pipeline_compilers
wc -l pipeline_core/*.c
```
Expected: All compiler unit tests PASS; every `.c` file `<= 750` lines. Commit `"feat(pipeline): implement FormID ESM/TXST/MODS, NIF/skin/bhk, KF, and CLUT8/LAND compilers"`.

---

### Task 4: Portable Asset Pipeline — Indexed `.ppak`/`.pvpk` Writer, Parallel 3-Pass Audio/Video Stage, Self-Test Fixture & CLI (`pipeline_core/`)

**Files:**
- Create: `pipeline_core/pack_writer.c`, `pipeline_core/audio_video_stage.c`, `pipeline_core/self_test_fixture.c`, `pipeline_core/pipeline_cli.c`, `pipeline_core/Makefile`, `pipeline_core/CMakeLists.txt`
- Test: `tests/test_pipeline_e2e.c`

**Interfaces:**
- Consumes: Task 3 (`pipeline_v2.h`).
- Produces: Native binary `pipeline_core/fnv-pipeline` supporting `--source <dir>`, `--output <dir>`, `--self-test`, `--tex-size <64|128|256>`, `--audio-workers <N>`, `--edram-prx <0|1>`, `--fog-preset <0|1|2>`, `--report-json <path>`, emitting `[PROGRESS] pct|stage` lines and outputting indexed `data/world_index.pidx`, `data/packs/*.ppak`, `data/packs/voices_*.pvpk`, `data/catalog.pitm`, `data/story.psto`, `data/world_markers.pmrk`, `data/voice_index.pvox`, `data/music/`, `data/movies/*.mps`+`.mp3`, and `fnv_psp.cfg`.

- [ ] **Step 1: Write failing E2E pipeline test `tests/test_pipeline_e2e.c`**

Run `fnv-pipeline --self-test --output /tmp/fnv2_selftest` AND a synthetic retail directory test; assert `world_index.pidx`, `packs/world_core.ppak`, `packs/voices_base.pvpk`, `catalog.pitm`, `story.psto`, `world_markers.pmrk`, `voice_index.pvox`, `fnv_psp.cfg` (`edram_4mb_prx=0` default) all exist, pass 16-byte alignment & sorted-key binary search verification, and produce zero loose `.pcel`/`.pmdl`/`.ptex` sprawl.

- [ ] **Step 2: Run test to verify it fails**

Expected: FAIL (`fnv-pipeline` not built yet).

- [ ] **Step 3: Implement `pack_writer.c`, `audio_video_stage.c`, `self_test_fixture.c`, `pipeline_cli.c`, `Makefile`, `CMakeLists.txt` (each `.c <= 650` lines)**

Include parallel `nproc` worker pool for 3-pass audio (100% Base+5 DLC stereo 44.1 kHz music/6 radio playlists/DJs, 100% mono 48 kbps voice lines packed into `.pvpk` + 408 B RAM `voice_index.pvox`, 22.05 kHz PCM SFX) and `ffmpeg` `.bik` → 480×272 30 fps `.mps` + sidecar `.mp3`.

- [ ] **Step 4: Build `fnv-pipeline` (`-Werror`), run `test_pipeline_e2e`, and commit**

Run:
```bash
make -C pipeline_core clean all
cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ipipeline_core tests/test_pipeline_e2e.c -o /tmp/test_pipeline_e2e && /tmp/test_pipeline_e2e
wc -l pipeline_core/*.c
```
Expected: `fnv-pipeline` compiles with 0 warnings; `test_pipeline_e2e` PASSES; all `.c <= 750` lines. Commit `"feat(pipeline): add PPAK/PVPK pack writer, parallel 3-pass audio/video stage, self-test fixture, and CLI"`.

---

### Task 5: PSP Engine Core & Boot-First Hardware Foundation (`psp_engine/src/core/`)

**Files:**
- Create: `psp_engine/src/engine_v2.h`, `psp_engine/src/core/{main,boot,pak_vfs,edram_me,config,input,save}.c`
- Keep & verify: `psp_engine/edram_prx/{Makefile,exports.exp,ge_stub.S,main.c}`
- Test: `tests/test_engine_core.c`

**Interfaces:**
- Consumes: `common/fnvpsp_v2.h`, `fnv_decomp_bridge/fnv_decomp_bridge.h`.
- Produces (`engine_v2.h`):
  - `int engine_boot_sequence(EngineV2 *e, const char *argv0)` (enforces Frame-0 `gfx_init()` BEFORE `pak_vfs_mount`, `config_load`, AV modules, `edram_me_init`, and `world_init`!)
  - `int pak_vfs_mount(PakVfs *vfs, const char *argv0)` / `int pak_vfs_read_record(const PakVfs *vfs, uint32_t kind, uint32_t key, void **out_buf, uint32_t *out_sz)` (auto-mounts `disc0:/` + optional `ms0:/PSP/GAME/FNVPSP/packs/` & `ef0:/` sidecars)
  - `uint32_t edram_me_init(const EngineCfg *cfg)` (NO user-mode `pspSdkLoadStartModule(..., KERNEL)`!)
  - `int save_v2_write(const EngineV2 *e, int slot)` / `int save_v2_read(EngineV2 *e, int slot)` (4 slots + AutoSave + CRC32 + RAM/Disk World Memory)
  - `void input_map_frame(EngineV2 *e, const PadSnapshot *pad)` (strictly Third-Person Only: R=Fire, L=V.A.T.S., Analog=Move, 3 presets)

- [ ] **Step 1: Write failing unit tests `tests/test_engine_core.c`**

Assert:
- Boot stage hook log proves `gfx_init()` + `boot_draw_frame(0)` run STRICTLY BEFORE `pak_vfs_mount()`, `av_load()`, `edram_me_init()`, and `world_load()`.
- **Review Focus #1:** Opening a truncated/corrupt `.ppak` or mounting UMD core with missing `ms0:/` voice sidecar returns clean error/fallback without crash.
- **Review Focus #5:** Booting with zero `data/` directory enters `MODE_NO_DATA_DIAG` after rendering Frame 0 (zero NULL deref, clean diagnostic message).
- Hybrid VFS resolves core records from dir A (`disc0:` sim) and voice/DLC records seamlessly from dir B (`ms0:` sidecar sim).
- Save v2 round-trips World Memory (dead enemies, looted containers, unlocked doors, quests, implants, perks) and rejects 1-bit corrupted CRC32.
- All 3 input presets keep R=Fire, L=V.A.T.S., and never enable first-person or ADS.

- [ ] **Step 2: Run test to verify it fails**

Expected: FAIL (missing `core/*.c`).

- [ ] **Step 3: Implement `engine_v2.h` and `psp_engine/src/core/{main,boot,pak_vfs,edram_me,config,input,save}.c` (each `<= 650` lines)**

- [ ] **Step 4: Run `test_engine_core` to verify PASS and commit**

Run: `cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ifnv_decomp_bridge -Ipsp_engine/src -Ipsp_rust_core/include tests/test_engine_core.c psp_engine/src/core/{boot,pak_vfs,edram_me,config,input,save}.c -lm -o /tmp/test_engine_core && /tmp/test_engine_core`
Expected: PASS. Commit `"feat(engine-core): implement boot-first display contract, hybrid PPAK/PVPK VFS, CFW-safe eDRAM/ME, and Save v2"`.

---

### Task 6: PSP Engine Safe GU Renderer, Terrain, Sky & Authentic 480×272 Mojave HUD / Pip-Boy 3000 (`psp_engine/src/gfx/`)

**Files:**
- Create: `psp_engine/src/gfx/{psp_vfpu.h,gfx_device.c,gfx_texpool.c,gfx_mesh.c,gfx_terrain.c,gfx_sky.c,gfx_hud.c,gfx_pipboy.c}`
- Test: `tests/test_engine_gfx.c`

**Interfaces:**
- Consumes: `engine_v2.h`, `pak_vfs_read_record`, `fnv_rs_skin_verts_lbs`.
- Produces: `gfx_init`, `gfx_shutdown`, `gfx_draw_boot_console`, `gfx_render_frame`, `gfx_texpool_acquire`, `gfx_mesh_acquire`, `gfx_hud_draw`, `gfx_pipboy_draw`.

- [ ] **Step 1: Write failing host renderer tests `tests/test_engine_gfx.c`**

Assert:
- `gfx_texpool` respects both 2 MiB (256-slot) and 4 MiB (384-slot) VRAM budgets, overflows cleanly to Main RAM, and evicts oldest unpinned slot on saturation.
- `gfx_mesh` applies per-FormID `TXST` override texture slot over base `BSShaderTextureSet` slot (Vault 21 override verified) and sets `alpha_test` (`NiAlphaProperty` threshold) + `double_sided` (`NiStencilProperty`) render flags.
- `psp_vfpu.h` static source audit verifies ZERO references to `M000..M300` / `C000..C330` / `S000..S333` (strictly `M400..M700`) and `gfx_texpool.c` has ZERO `lv.q`/`sv.q` or VRAM `DcacheWriteback`.
- `gfx_hud` & `gfx_pipboy` layout helpers clamp all text rects inside `480×272` with zero overlap and display `SELF-TEST FIXTURE` watermark when `e->is_self_test_fixture != 0`.

- [ ] **Step 2: Run test to verify it fails**

Expected: FAIL (missing `gfx/*.c`).

- [ ] **Step 3: Implement `psp_engine/src/gfx/*` (each `.c <= 650` lines)**

Use alternating double-buffered `GU_DIRECT` **1 MiB** lists (`2 × 262,144` words), safe `memcpy()` for EDRAM texture uploads, 64-byte-aligned `memalign(64, ...)` static vertex buffers, 1-pass pre-baked `.plnd`/`.ptex` terrain, 24h sky + subtle configurable Mojave fog, authentic 480×272 Mojave Amber HUD + RobCo Pip-Boy 3000 (`STATS`/`ITEMS`/`DATA` w/ Quests, 256-marker World Map, Notes Codex, 6 Radio Stations, `L+R+SELECT` perf monitor).

- [ ] **Step 4: Run `test_engine_gfx` to verify PASS and commit**

Run: `cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ifnv_decomp_bridge -Ipsp_engine/src -Ipsp_rust_core/include tests/test_engine_gfx.c psp_engine/src/gfx/{gfx_device,gfx_texpool,gfx_mesh,gfx_terrain,gfx_sky,gfx_hud,gfx_pipboy}.c psp_engine/src/core/pak_vfs.c -lm -o /tmp/test_engine_gfx && /tmp/test_engine_gfx`
Expected: PASS. Commit `"feat(engine-gfx): implement safe GU_DIRECT 1MB renderer, TXST composite meshes, 1-pass terrain, and Pip-Boy 3000 HUD"`.

---

### Task 7: PSP Engine Retail World Streaming, Concave Collision, Camera, Radiant AI & Media Engine Audio/Video (`psp_engine/src/world/` & `audio/`)

**Files:**
- Create: `psp_engine/src/world/{world_stream,world_cell,world_camera,world_physics,world_ai}.c`, `psp_engine/src/audio/{audio_me,audio_radio,audio_voice,media_video}.c`
- Test: `tests/test_engine_world_audio.c`

**Interfaces:**
- Consumes: `engine_v2.h`, `pak_vfs`, `psp_rust_core` (`fnv_rs_stream_plan`, `fnv_rs_cull_aabbs_frustum`, `fnv_rs_terrain_sample_height`, `fnv_rs_collide_capsule_mesh`).
- Produces: `world_init`, `world_enter_cell`, `world_step_frame`, `world_trigger_xtel_door`, `audio_init`, `audio_shutdown`, `audio_step`, `audio_set_radio_station`, `audio_play_voice_formid`, `audio_play_sfx`, `media_play_cutscene`.

- [ ] **Step 1: Write failing world & audio integration test `tests/test_engine_world_audio.c`**

Load the `--self-test` `.ppak`/`.pvpk` dataset and assert:
- **Review Focus #4:** Player spawns inside concave Doc Mitchell's House `.pcel`, moves freely inside the room, stops cleanly against walls, and walks cleanly through the doorway without outer-AABB trapping.
- Activating the `XTEL` front door streams Goodsprings exterior `.pcel` + `.plnd` terrain and returning re-enters Doc Mitchell's House cleanly.
- Swimming below water height activates `player_swimming`, drains `player_o2`, and recovers on surfacing.
- 24-hour clock & Wait advance Radiant AI NPC schedules between day patrol and night rest.
- 6 Radio Stations (Radio New Vegas + Mr. New Vegas DJ, Mojave Music, Black Mountain + Tabitha DJ, Mysterious Broadcast, Sierra Madre Broadcast, Radio Off = 9 Dynamic Scores) and `voice_index.pvox` O(log N) exact `INFO` FormID + 48 VoiceType lookup stream from `.pvpk` in `<= 448` bytes RAM with music ducking.

- [ ] **Step 2: Run test to verify it fails**

Expected: FAIL (missing `world/*.c` & `audio/*.c`).

- [ ] **Step 3: Implement `psp_engine/src/world/*` and `psp_engine/src/audio/*` (each `.c <= 650` lines)**

Zero hardcoded proxy rooms; `media_video.c` uses `sceMpegRingbuffer` `.mps` + synced `.mp3` on `TARGET_PSP` with skippable Mojave storyboard fallback.

- [ ] **Step 4: Run `test_engine_world_audio` (linked against host Rust staticlib) to verify PASS and commit**

Run:
```bash
cd psp_rust_core && cargo build --release && cd ..
cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ifnv_decomp_bridge -Ipsp_engine/src -Ipsp_rust_core/include tests/test_engine_world_audio.c psp_engine/src/world/*.c psp_engine/src/audio/*.c psp_engine/src/core/{pak_vfs,config,save}.c psp_rust_core/target/release/libfnv_psp_rs.a -lm -lpthread -ldl -o /tmp/test_engine_world_audio && /tmp/test_engine_world_audio
```
Expected: PASS. Commit `"feat(world-audio): implement retail cell streaming, concave collision, 3rd-person camera, Radiant AI, and ME audio/video"`.

---

### Task 8: PSP Engine Full All-in-One Gameplay Systems & PSP `EBOOT.PBP` + `fnv_edram.prx` Build/Audit (`psp_engine/src/gameplay/` & `psp_engine/Makefile`)

**Files:**
- Create: `psp_engine/src/gameplay/{fnv_logic,rpg_system,combat_vats,dialogue_quest,companions,minigames}.c`, `psp_engine/Makefile`
- Test: `tests/test_engine_gameplay.c`

**Interfaces:**
- Consumes: `engine_v2.h`, `fnv_decomp_bridge/fnv_decomp_bridge.h`, `psp_rust_core`, `world_*`, `audio_*`, `save_v2_*`.
- Produces: `gameplay_init`, `gameplay_step`, `gameplay_fire_weapon`, `gameplay_vats_toggle`, `gameplay_vats_execute`, `gameplay_interact`, `gameplay_dialogue_choose`, `gameplay_minigame_input`, plus PSP binaries `psp_engine/EBOOT.PBP` & `psp_engine/fnv_edram.prx`.

- [ ] **Step 1: Write failing full-gameplay verification test `tests/test_engine_gameplay.c`**

Assert:
- Doc Mitchell 3-page CharGen sets S.P.E.C.I.A.L., 13 skills, and traits.
- All 16+ Perks (incl. *Jury Rigging*, *Power Armor Training*, *Better Criticals*, *Grim Reaper's Sprint*) and Dr. Usanagi's 9 Endurance-capped Implants work (with Dr. Usanagi routed strictly to her own clinic tree, never Doc Mitchell's).
- R-Fire + L-V.A.T.S. limb targeting + ammo subtypes (`STD/HP/AP/OC/MC`) + weapon mods + Hardcore `H2O`/`FOD`/`SLP`/`HoT` + crime/Karma/faction disguises work deterministically.
- Multi-turn branching Act I–III + all 5 DLCs (`Dead Money`, `Honest Hearts`, `Old World Blues`, `Lonesome Road`, `GRA`) dialogue hydrated from `story.psto` advances quests and drives the choice-reactive 6-slide Ending Slideshow.
- All 8 companions (1 humanoid + 1 non-humanoid slot rule, Companion Wheel, loyalty quests) and Lockpick / RobCo Hacking / 3 Crafting stations / Blackjack / Roulette / Slots / 3-lane Caravan execute cleanly.

- [ ] **Step 2: Run test to verify it fails**

Expected: FAIL (missing `gameplay/*.c`).

- [ ] **Step 3: Implement `psp_engine/src/gameplay/*` (each `.c <= 650` lines) and `psp_engine/Makefile`**

- [ ] **Step 4: Run `test_engine_gameplay` AND compile + audit real PSP `EBOOT.PBP` & `fnv_edram.prx`**

Run:
```bash
cc -std=c11 -O2 -Wall -Wextra -Werror -Icommon -Ifnv_decomp_bridge -Ipsp_engine/src -Ipsp_rust_core/include tests/test_engine_gameplay.c psp_engine/src/gameplay/*.c psp_engine/src/world/*.c psp_engine/src/audio/*.c psp_engine/src/core/{pak_vfs,config,input,save}.c psp_rust_core/target/release/libfnv_psp_rs.a -lm -lpthread -ldl -o /tmp/test_engine_gameplay && /tmp/test_engine_gameplay
export PATH="$HOME/pspdev/bin:$PATH"
make -C psp_engine clean all
psp-nm psp_engine/fnv_psp.elf | grep -c pspSdkLoadStartModule || true
psp-objdump -d psp_engine/fnv_psp.elf | grep -E "lv\.q.*C0|sv\.q.*C0" | wc -l
psp-readelf -S psp_engine/fnv_edram.prx | grep "\.lib\.ent"
wc -l psp_engine/src/*/*.c
```
Expected: `test_engine_gameplay` PASSES; `EBOOT.PBP` + `fnv_edram.prx` build with `0` warnings under `-Werror -Wdouble-promotion -fsingle-precision-constant`; `0` `pspSdkLoadStartModule` calls in `EBOOT.PBP`; `0` `lv.q`/`sv.q` on `C0xx`; 16-byte `.lib.ent` in `fnv_edram.prx`; every `.c <= 750` lines. Commit `"feat(engine): complete all-in-one gameplay systems and boot-verified PSP EBOOT.PBP"`.

---

### Task 9: Hybrid `<1.8 GB` UMD ISO/CSO/ZSO Exporter & Cross-Platform Builders (`scripts/`, `macos_app/`, `desktop_builder/`, `.github/workflows/`)

**Files:**
- Modify/Rebuild: `scripts/psp_image_export.py`, `scripts/build_app.sh`, `scripts/export_release.sh`, `scripts/build_linux.sh`, `scripts/build_windows.ps1`, `.github/workflows/build-cross-platform.yml`
- Rebuild: `macos_app/Sources/{AppMain,Models,Components,ContentView,PipelineRunner}.swift`, `desktop_builder/fnv_psp_builder.py`
- Test: `tests/test_exporter_hybrid.py`

**Interfaces:**
- Consumes: `pipeline_core/fnv-pipeline`, `psp_engine/EBOOT.PBP`, `psp_engine/fnv_edram.prx`, `docs/FNV_PSP_Controls_Guide.pdf`.
- Produces: `FNV PSP Builder.app`, `FNV-PSP-Builder-2.0.0-alpha.1-arm64.{dmg,zip}`, Windows x64 & Linux x64 builder packages, and `psp_image_export.py` supporting `--hybrid-umd-limit-mb 1792`.

- [ ] **Step 1: Write failing exporter test `tests/test_exporter_hybrid.py`**

Test: (a) Folder → `.ISO` → `.CSO` → `.ZSO` round-trip with `--verify`, (b) Hybrid split mode when `data/packs/voices_*.pvpk` + `dlc_*.ppak` exceed threshold emits a `<threshold` bootable `.ISO`/`.CSO` containing core engine + `world_core.ppak` AND a sibling `ms0_sidecar/PSP/GAME/FNVPSP/packs/` directory containing the overflow packs.

- [ ] **Step 2: Run test to verify it fails**

Run: `python3 tests/test_exporter_hybrid.py`
Expected: FAIL (`--hybrid-umd-limit-mb` not implemented).

- [ ] **Step 3: Implement Hybrid UMD split in `scripts/psp_image_export.py`, rebuild `macos_app/`, `desktop_builder/fnv_psp_builder.py`, build scripts, and `.github/workflows/build-cross-platform.yml`**

Ensure macOS SwiftUI app and Windows/Linux Tkinter app both expose: SteamCMD interactive login (AppID `22380` + 5 DLCs), local auto-detect/scan, texture/mip/fog/audio-worker controls, CFW-safe `edram_4mb_prx` opt-in toggle (default OFF + `PLUGINS.TXT` hint), live 64 MB RAM / 2–4 MiB eDRAM gauges, Folder/ISO/CSO/ZSO + Hybrid UMD export + Standalone PSP Converter, Controls Guide PDF viewer, and live v2 Roadmap.

- [ ] **Step 4: Run exporter tests, syntax check desktop builder, compile macOS `.app`, and commit**

Run:
```bash
python3 tests/test_exporter_hybrid.py
python3 -m py_compile desktop_builder/fnv_psp_builder.py scripts/psp_image_export.py
./scripts/build_app.sh
```
Expected: All exporter tests PASS, zero Python syntax errors, `FNV PSP Builder.app` compiles cleanly for `arm64-apple-macos13.0`. Commit `"feat(builders): rebuild macOS/Windows/Linux builders and Hybrid <1.8GB UMD ISO/CSO/ZSO exporter"`.

---

### Task 10: Controls Guide PDF, Docs (`README.md`, `docs/ROADMAP.md`), Full Verification & GitHub `v2.0.0-alpha.1` Release

**Files:**
- Rebuild/Update: `scripts/make_controls_guide_pdf.py`, `docs/FNV_PSP_Controls_Guide.pdf`, `docs/ROADMAP.md`, `README.md`

- [ ] **Step 1: Update `scripts/make_controls_guide_pdf.py`, `docs/ROADMAP.md`, and `README.md`**

Regenerate 4-page illustrated `docs/FNV_PSP_Controls_Guide.pdf`; write comprehensive v2 `docs/ROADMAP.md` (covering `v2.0.0-alpha.1` → `v2.1` FaceGen/multi-cell DLC → `v2.2` multi-cell Vaults/MIST → `v1.0.0` GECK `SCPT` VM); update `README.md` preserving the user's personal note **verbatim** plus WIP/MIT/zero-copyrighted-assets/AI disclaimers and CFW `PLUGINS.TXT` 4 MiB eDRAM instructions.

- [ ] **Step 2: Run full end-to-end verification and export local release artifacts**

Run:
```bash
python3 scripts/make_controls_guide_pdf.py
./scripts/export_release.sh
/tmp/test_v2_formats && /tmp/test_pipeline_compilers && /tmp/test_pipeline_e2e && /tmp/test_engine_core && /tmp/test_engine_gfx && /tmp/test_engine_world_audio && /tmp/test_engine_gameplay && python3 tests/test_exporter_hybrid.py
```
Expected: Every test suite PASSES (0 failures), `dist/` contains fresh `EBOOT.PBP`, `fnv_edram.prx`, `FNV-PSP-Builder-2.0.0-alpha.1-arm64.{dmg,zip}`, `FNV_PSP_Controls_Guide.pdf`, and `SHA256SUMS.txt`.

- [ ] **Step 3: Commit, push `main` to `MrZum0/fnv-psp`, publish `v2.0.0-alpha.1` Pre-Release, and verify green Windows/Linux CI**

Announce GitHub writes first; push `main`, create tag & Pre-Release `v2.0.0-alpha.1` (WIP + MIT + AI disclaimers), upload local assets, monitor `Build Windows & Linux Builders` CI until 100% green, and confirm `8/8` assets live on `https://github.com/MrZum0/fnv-psp/releases/tag/v2.0.0-alpha.1`.
