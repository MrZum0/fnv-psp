# Fallout: New Vegas PSP (`fnv-psp` v2) — Clean-Slate Rebuild Design Spec

**Date:** 2027-01-01  
**Status:** Ready for User Approval (Builder Check Completed & Incorporated)  
**Target Release:** `v2.0.0-alpha.1` (All-in-One clean-slate rebuild on `main`, after archiving `v0.21.1` `14cfef1` to branch `legacy-v0` on `MrZum0/fnv-psp`)  
**License:** MIT (Open Source, **zero copyrighted Bethesda/Obsidian game assets bundled**)

---

## 1. Intent & Why

Across 21 iterations (`v0.1`–`v0.21.1`), the legacy `fnv-psp` codebase grew to ~31,000 lines of monoliths (`engine_gfx.c` 4,108 lines, `engine_world.c` 3,652 lines) where hardcoded proxy rooms, buildings, and filename-substring texture/model heuristics fought against partially loaded retail *Fallout: New Vegas* assets. That produced visible defects across screenshots (Vault metallic panels on Doc Mitchell's cabin walls, Fallout 3's leftover Vault `101` jumpsuit on the Courier, melted-cone NPCs and horizontal arm/hip wing shards from incomplete `NiSkinData` bone transforms, opaque green bush cards from missing `NiAlphaProperty`/`NiStencilProperty` flags, and jet-black terrain seams) and ended in a silent launch black screen in `v0.21.0`–`v0.21.1` caused by:

1. Calling `pspSdkLoadStartModule("fnv_edram.prx", PSP_MEMORY_PARTITION_KERNEL)` from a user-mode EBOOT **before** `engine_gfx_init()` opened the display (which fails with `0x80020149` `SCE_KERNEL_ERROR_ILLEGAL_PERM_CALL` on real 6.60/6.61 CFW and risks hanging/crashing PPSSPP).
2. Using inline VFPU `lv.q`/`sv.q` on Matrix 0 (`C000..C030`, clobbering `libpspgum`) directly into hardware EDRAM (`0x04000000+`), followed by `sceKernelDcacheWritebackRange()` on VRAM.
3. Calling `sceKernelDcacheWritebackRange()` on unaligned `malloc()` `flat_verts` buffers while halving each GE display list from 1 MiB to 512 KiB.
4. Drawing **zero frames** until all PRX loading, AV modules, and asset loading completed, leaving a silent black screen whenever startup stalled.

This clean-slate v2 rebuild replaces `main` from scratch (archiving `v0.21.1` untouched on branch `legacy-v0`) with a **retail-data-first, boot-verified, modular hybrid architecture** delivering **full all-in-one gameplay, world, 5-DLC, audio/voice, builder, exporter, and documentation parity** in `v2.0.0-alpha.1` while eliminating every black-screen, rigging, texture, collision, FAT32, and UMD-size hazard structurally.

---

## 2. Goals, Non-Goals & Anti-Goals

### Goals
- **Guaranteed Frame-0 Boot Screen:** Open 480×272 `GU_DIRECT` (1 MiB display lists) and render a live Mojave Amber boot/diagnostic console on **Frame 0** before touching storage, AV modules, eDRAM checks, or asset packs.
- **Retail-Data-First 1:1 Fidelity:** Drive rooms, exteriors, landmarks, NPCs, outfits, weapons, textures, dialogue, quests, notes, map markers, teleport doors, music, radio, voice lines, and cutscenes directly from the user's extracted retail `FalloutNV.esm` + 5 DLC ESMs & BSAs via **exact FormID → `MODL` / `MODS` → `TXST` / `BSShaderTextureSet` links**.
- **Correct Character Rigging, Vault 21 Suits, Foliage, Terrain & Concave Interiors:**
  - Parse `ARMO` `MODS` (3D Alternate Textures) → `TXST` (TextureSet), `RACE`, and `CREA` `NIFZ` so Vault 21 (and Vaults 3/11/19/22/34) render their real Vault 21 textures instead of Fallout 3's leftover Vault `101` default on `outfitm.nif`, and NPCs render as clean composite `RACE` + `ARMO` + `WEAP` assemblies.
  - Bake real `NiNode` + `NiSkinData` inverse-bind/rest transforms, filter `BSDismemberSkinInstance` partitions (`1stperson`/meatcaps/LOD stripped), retarget retail `.kf` animations into `.panm` via `kf_compiler.c`, and enforce per-submesh `NiAlphaProperty` thresholds + `NiStencilProperty` double-sided flags.
  - Parse `LTEX` + `TXST` + `LAND` (`ATXT`/`VTXT`) and bake 1-pass blended exterior-cell terrain `.ptex` tiles at build time (zero black road seams, 1 GE pass at full 30 FPS).
  - Extract simplified Havok `bhk*` collision triangles (falling back to decimated visual `.pmdl` triangles) into `.pmdl` and run **capsule-vs-triangle collision** via a per-cell 2D spatial grid in `psp_rust_core` so concave retail interiors (Doc Mitchell's House, saloons, casinos, vaults) are fully walkable with crisp wall/door/floor collision.
- **All-in-One Full RPG, Story, World, Audio & 5-DLC Scope (`v2.0.0-alpha.1` — User Choice: Option B):**
  - Strictly **Third-Person Only** (no first-person mode, no ADS zoom), smooth right-shoulder 3rd-person camera, **R-Trigger = Fire**, **L-Trigger = V.A.T.S.**, Analog Nub = Move, 3 customizable control presets, authentic 480×272 Mojave Amber HUD + RobCo Pip-Boy 3000.
  - Full Base (`22380`) + all 5 DLCs (`Dead Money` `72730`, `Honest Hearts` `72740`, `Old World Blues` `72750`, `Lonesome Road` `72760`, `Gun Runners' Arsenal` `72840`): Doc Mitchell CharGen, 13 skills, 16+ perks (+*Jury Rigging*, *Power Armor Training*, *Better Criticals*, *Grim Reaper's Sprint*), New Vegas Medical Clinic (Dr. Usanagi + all 9 Endurance-capped Implants), all 8 companions + 8-slice Companion Wheel + loyalty quests, Blackjack/Roulette/Slots + 3-lane Caravan, Lockpicking/RobCo Hacking/3 Crafting stations, weapon mods & ammo subtypes (`STD/HP/AP/OC/MC`), Swimming + `O2`, 24h day/night + Wait + 3D weather + Radiant AI, Hardcore `H2O`/`FOD`/`SLP`/`HoT`, crime/Karma/disguises, Act I–III (4 endings + reactive 6-slide Ending Slideshow) + 5 DLC story arcs, 100% Base+5 DLC music, 6 Radio stations + real Mr. New Vegas & Tabitha DJs, 9 dynamic scores, all ~65,000+ voice lines in 408 B RAM (`voice_index.pvox`), `.mps`+`.mp3` `sceMpeg` cutscenes, and FormID-based 4-slot Save v2 + AutoSave + RAM/Disk World Memory.
- **Indexed `.ppak`/`.pvpk` Storage & Hybrid `<1.8 GB` UMD + Auto-Mounted `ms0:/` Packs (User Choice: Option A):**
  - Pack cells, models, textures, animations, and voice lines into **indexed binary container archives** (`world_core.ppak`, `models_core.ppak`, `textures_core.ppak`, `dlc_<name>.ppak`, `voices_base.pvpk`, `voices_<dlc>.pvpk`) — eliminating 100,000 loose files, FAT32 directory-scan stalls, and gigabytes of cluster slack on Memory Sticks.
  - **Folder export (`ms0:/PSP/GAME/FNVPSP/`)** stays 100% self-contained with all packs inside `data/packs/`.
  - **UMD `.ISO`/`.CSO`/`.ZSO` export:** Whenever a full 5-DLC + 65k-voice build exceeds the 1.8 GB UMD / 2.0 GiB CSO v1 ceiling, `psp_image_export.py` automatically emits a **bootable `<1.8 GB` core `.ISO`/`.CSO`/`.ZSO`** (engine + world/cells/models/textures/music + core dialogue/scripts) paired with a sidecar `ms0:/PSP/GAME/FNVPSP/packs/` folder holding the overflow `.pvpk`/`.ppak` voice & DLC archives, which the PSP engine detects and mounts seamlessly at boot!
- **Complete Cross-Platform Builders & Docs:** Rebuilt Apple Silicon macOS SwiftUI `FNV PSP Builder.app`/`.dmg`/`.zip`, Windows x64 & Linux x64 builders via CI, standalone PSP Converter (`Folder ↔ ISO ↔ CSO ↔ ZSO`), illustrated 4-page `docs/FNV_PSP_Controls_Guide.pdf`, `docs/ROADMAP.md` (and GitHub Wiki), and `README.md`.

### Non-Goals
- **No PSP-1000 32 MB full-world guarantee:** Primary hardware target is PSP-2000/3000 (`MEMSIZE=1`, 64 MB RAM) and PPSSPP; PSP-1000 safely runs with 2 MiB VRAM fallback without crashing.
- **No first-person view or iron-sight ADS:** Explicitly removed per user directive.
- **No bundling of copyrighted game assets:** Zero retail ESMs, BSAs, DDS, NIF, audio, or `.bik` files are included.
- **No legacy `v0.21.1` Save v10 backwards compatibility:** Clean-slate v2 unifies `fnv_decomp_bridge.h` and Save v2 around retail FormIDs.

### Anti-Goals (Hard Failure Conditions)
- **Never** ship a build capable of a silent black screen before Frame 0 renders.
- **Never** call `pspSdkLoadStartModule(..., PSP_MEMORY_PARTITION_KERNEL)` from a user-mode EBOOT.
- **Never** use filename substring matching (`strstr(path, "wood")`, `strstr(path, "outfitm")`) for retail textures/outfits.
- **Never** render hardcoded proxy rooms, boxy proxy buildings, or colored-pole proxy landmarks in place of retail cell geometry.
- **Never** touch `libpspgum` VFPU matrices `M000–M300` in inline ASM, or write to VRAM `0x04000000+` with VFPU `sv.q` / `sceKernelDcacheWritebackRange()`.
- **Never** let any engine or pipeline `.c` source file exceed ~750 lines; compile strictly clean with `-Wall -Wextra -Werror`.

---

## 3. Constraints & Standing Commitments

- **Hardware & Emulators:** Sony PSP-2000/3000 (`PSP_LARGE_MEMORY = 1`, 64 MB RAM, 2 MiB baseline / 4 MiB hardware eDRAM, 333 MHz Allegrex + VFPU + 333 MHz Media Engine/VME, 480×272 LCD) **and** macOS PPSSPP (DualShock 4 / PSP pad), booting from both `ms0:/` Folder and `disc0:/` `.ISO`/`.CSO`/`.ZSO`.
- **Toolchains:**
  - PSP C/ASM: `$HOME/pspdev/bin/psp-gcc` (`-O2 -G0 -Wall -Wextra -Werror -Wdouble-promotion -fsingle-precision-constant -DTARGET_PSP`).
  - Rust PSP MIPS2: `nightly-2026-05-28-aarch64-apple-darwin` (`-Z build-std=core --target mipsel-sony-psp --release`) linked via audited `EABI32 ↔ O32` trampoline (`0` double-FPU ops, `0` undefs).
  - Proven low-level infrastructure carried cleanly (refactored, never copied blindly): `scripts/prepare_rust_psp_obj.py`, `rust_o32_trampoline.S`, `edram_prx` verified `.lib.ent` + `0xD8633888` stub, and the core ISO-9660/CISO/ZISO codec inside `scripts/psp_image_export.py`.
- **GitHub & Release Policy (`MrZum0/fnv-psp`):**
  - Archive `14cfef1` (`v0.21.1`) to branch `legacy-v0` locally and on GitHub before replacing `main`.
  - Push every iteration to `main` and publish a tagged GitHub Pre-Release (`v2.0.0-alpha.1`) with all cross-platform assets (macOS `.dmg`/`.zip`, Windows `.zip`, Linux `.tar.gz`, `EBOOT.PBP`, `fnv_edram.prx`, `FNV_PSP_Controls_Guide.pdf`, `SHA256SUMS.txt`), WIP + MIT + zero-copyrighted-assets + AI-powered disclaimers.
  - **Preserve the user's personal `README.md` note verbatim on every iteration:**
    > **Thanks to everyone who's been taking a look at this project, as you can tell, it is very early days but I do intend to stick with this project. That said, the completed port will definitely take significant time, between AI token limitations and my own time being taken up by university, I don't think this project will be completed before March/April, at the earliest. But rest assured, I will stick with the project and go as far as I can with the hardware, hopefully some full implementation of the game, its story, world, DLC, etc.**

---

## 4. Approaches Considered

1. **Approach 1 — Retail-Data-First Modular Hybrid Engine ("Boot-Verified Vertical Architecture") [CHOSEN]:**
   - Clean-slate 5-layer rebuild with Frame-0 boot console, indexed `.ppak`/`.pvpk` retail archives, FormID + `TXST`/`MODS`/`RACE`/`LTEX` extraction, concave triangle collision, CFW-safe 4 MiB eDRAM detection, hybrid `<1.8 GB` UMD + auto-mounted `ms0:/` packs, and all-in-one full RPG/5-DLC/audio/builder parity in `v2.0.0-alpha.1`.
2. **Approach 2 — Direct `momusdigital/fnv_decomp` C++ Cross-Compile + Win32/D3D9/Havok Shim [Rejected]:**
   - Incomplete x86 PC decompilation targeting 2–4 GB RAM and Havok/D3D9; cannot fit PSP's 64 MB RAM today.
3. **Approach 3 — Minimal Goodsprings-Only Vertical Slice, Builders Deferred [Rejected]:**
   - Drops cross-platform installers, ISO/CSO/ZSO exporter, 5-DLC audio/voice pipeline, and full RPG systems required by the user.

---

## 5. System Architecture (Clean-Slate v2)

### 5.1 Indexed Archive & Binary Contracts (`common/fnvpsp_v2.h`)

All containers are little-endian, 16-byte-aligned for DMA/GE payloads, carry a 4-byte magic + `uint16_t version = 2`, and live inside indexed `.ppak` / `.pvpk` archive files (eliminating 100,000 loose files on FAT32):

| Archive / Record | Magic | Contents & Streaming Contract |
|---|---|---|
| `data/world_index.pidx` | `PIDX` | Master manifest: Base + 5 DLC flags, pack file manifest (for both `disc0:/` and auto-mounted `ms0:/PSP/GAME/FNVPSP/packs/`), worldspace table, exterior cell grid bounds, interior cell FormID→pack/offset directory, RAM/eDRAM budget report. |
| `data/packs/world_core.ppak` (+ `dlc_*.ppak`) | `PPAK` | Sorted `uint32_t key → (offset, size, kind)` index + aligned payload blobs storing: **`PCEL`** (cell lighting/water + `REFR` placements with FormID, base FormID, `kind`, `model_id`, `txst_override_id`, `pos/rot/scale`, `XTEL` 28-byte teleport door target, `XLOC`, `XOWN`), **`PLND`** (per-worldspace height/normal/water grid + pre-baked 1-pass blended exterior cell terrain `.ptex` ID), **`PMDL`** (multi-material Gamebryo NIF mesh: up to 16 submeshes with exact `tex_id`, `NiAlphaProperty` mode+threshold, `NiStencilProperty` `double_sided`, vertices, 16-bit indices, normalized 2-bone `SkinWeight`, and compact simplified Havok/visual collision triangle soup!), **`PANM`** (retargeted `.kf` skeletal keyframes for 12-bone humanoid / 8-bone creature rigs), and **`PTEX`** (16×8 PSP-swizzled `GU_PSM_T8` CLUT8 + up to 3 Mitchell-Netravali sharpened mipmaps, reserving CLUT index `0` for alpha-tested transparency). |
| `data/world_markers.pmrk` | `PMRK` | All retail `XMRK` map markers (up to 256) with FormID, worldspace, coordinates, icon type, discovery state, and name. |
| `data/catalog.pitm` | `PITM` | FormID-indexed retail `WEAP`, `ARMO` (including `MODS` → `TXST` alternate texture overrides solving Vault 21 vs. 101!), `RACE` (male/female body/head/hair/hands mesh+tex refs), `CREA` (`NIFZ` component list), `NPC_` (race + equipped `ARMO`/`WEAP` + faction + voice type), `FACT`, `AMMO`, `ALCH`, `MISC`, `KEYM`. |
| `data/story.psto` | `PSTO` | FormID-indexed retail `QUST` (stages `INDX`/`CNAM`/`NNAM`), `DIAL`/`INFO` (with `ANAM`/`CTDA` speaker & 13-skill conditions + `TCLT` topic links + `INFO` FormID for voice lookup), and `NOTE`/`TERM` entries for Pip-Boy `DATA → NOTES`. |
| `data/voice_index.pvox` + `data/packs/voices_*.pvpk` | `PVOX` / `PVPK` | 408-byte RAM resident header + 48 VoiceType spans + sorted `INFO` FormID binary-search table indexing 100% of Base + 5 DLC ~65,000+ mono 48 kbps 44.1 kHz MP3 voice lines packed sequentially inside `.pvpk` blobs (zero FAT32 `sceIoOpen()` overhead; `sceIoLseek` + `sceMp3` directly on open pack handle!). |
| `data/music/*.mp3` & `data/movies/*.mps` + `*.mp3` | MP3 / MPS | 100% Base + 5 DLC stereo 44.1 kHz music & 6 radio playlists (+real Mr. New Vegas & Tabitha DJs) + 9 dynamic context scores; transcoded retail `.bik` movies as 480×272 30 fps MPEG-2 PS (`.mps`) for native `sceMpegRingbuffer` + synced sidecar `.mp3` for `sceMp3`. |
| `fnv_psp.cfg` | INI | Runtime config: `fog_near`, `fog_far`, `fov`, `preset`, `hud_theme`, `control_preset`, `cpu_222`, `edram_4mb_prx` (default `0`), `me_mist` (default `0`), audio channel volumes. |

### 5.2 Clean-Slate Portable Asset Compiler (`pipeline_core/`, C11 `-Werror`, each `.c` < 650 lines)

1. `bsa_reader.c`: Streaming BSA v104 archive reader (`zlib`, case-insensitive hash lookup) across Base + all 5 DLC BSAs.
2. `esm_parser.c`: Full load-order `TES4`/`GRUP` parser extracting `WRLD`, `CELL`, `LAND` (`VHGT`/`VNML`/`VCLR`/`ATXT`/`VTXT`), `LTEX`, `TXST`, `REFR` (`XTEL`/`XMRK`/`XLOC`/`XOWN`), `STAT`, `ACTI`, `DOOR`, `CONT`, `FURN`, `MSTT`, `RACE`, `NPC_`, `CREA` (`NIFZ`), `FACT`, `WEAP`, `ARMO` (including `MODS` 3D alternate textures → `TXST`!), `AMMO`, `ALCH`, `QUST`, `DIAL`, `INFO` (`ANAM`/`CTDA`/`TCLT`), `NOTE`, `TERM`.
3. `nif_compiler.c`: Gamebryo `user_ver == 11` NIF compiler:
   - Evaluates full `NiNode` transform chains; strips `1stperson`, `MeatCap`, `EditorMarker`, `PipBoyOff`, and LOD-only shells.
   - Extracts **exact** per-shape `BSShaderTextureSet` diffuse path, `NiAlphaProperty` (`flags`, `threshold`), and `NiStencilProperty` (`double_sided`).
   - Evaluates `NiSkinInstance`/`BSDismemberSkinInstance` + `NiSkinData` (`overall_transform` + per-bone `skin_transform` + weights) cleanly into character root space, strips degenerate/NaN triangles, normalizes top-2 bone weights (`w0 + w1 == 255`), and maps to canonical 12-bone humanoid / 8-bone creature rigs.
   - Extracts simplified Havok `bhkPackedNiTriStripsShape` / `bhkBoxShape` collision triangles (or decimated visual fallback triangles) into the `.pmdl` collision chunk.
4. `kf_compiler.c`: Parses Gamebryo `.kf` (`NiControllerSequence` / `NiTransformInterpolator`) clips from BSAs and retargets keyframe rotations/translations onto the canonical 12-bone humanoid & 8-bone creature rigs into `.panm` (synthesizing smooth canonical fallback clips only when a BSA clip is absent).
5. `tex_compiler.c`: DDS (`DXT1`/`DXT3`/`DXT5`/`RGBA8888`) decoder → Mitchell-Netravali sharpening downscaler (`64`/`128`/`256`) → 3-level mipmaps → median-cut CLUT8 quantizer (reserving transparent index `0` for alpha-tested textures) → 16×8 PSP GE tile swizzler; also includes the **build-time 4-layer `LAND` (`LTEX`/`TXST`/`ATXT`/`VTXT`) exterior-cell terrain `.ptex` baker** with guaranteed Mojave dirt fallback so roads and ground blend seamlessly in 1 GE pass with zero black patches.
6. `pack_writer.c`: Writes 16-byte-aligned indexed `.ppak` / `.pvpk` container archives (`world_core.ppak`, per-DLC `.ppak`, `voices_base.pvpk`, per-DLC `.pvpk`) + `world_index.pidx` + `catalog.pitm` + `story.psto` + `world_markers.pmrk` + `voice_index.pvox`.
7. `audio_video_stage.c`: Fast parallel multi-core (`nproc`) 3-pass converter: 100% Base+5 DLC stereo 44.1 kHz music/radio (fast-copy when already compliant), 100% mono 48 kbps voice lines packed into `.pvpk` + `voice_index.pvox`, 22.05 kHz mono PCM SFX, and `.bik` → 480×272 30 fps `.mps` + sidecar `.mp3`.
8. `self_test_fixture.c` & `pipeline_cli.c`: `--self-test` builds a compact, strictly valid v2 `.ppak`/`.pvpk` fixture (watermarked `SELF-TEST FIXTURE — INSTALL RETAIL DATA`) exercising every container, composite Vault 21 character, alpha-tested foliage, blended `LAND` terrain, concave interior collision, and voice index; CLI emits `[PROGRESS] pct|stage` and budget JSON for the desktop GUIs.

### 5.3 Audited `no_std` Rust MIPS2 Core (`psp_rust_core/`)

Preserves the proven `EABI32 ↔ O32` trampoline (`rust_o32_trampoline.S`) and ELF audit (`scripts/prepare_rust_psp_obj.py`: `0` double-FPU ops, `0` undefs), split into 6 clean `no_std` modules (`psp_rust_core/include/fnv_psp_rs.h`):
- `cull.rs`: 6-plane AABB frustum culler + 3-tier `detail_group` culling.
- `stream.rs`: O(1) exterior 3×3 cell ring scheduler + interior eviction planner.
- `terrain.rs`: `LAND` bilinear height/normal evaluator & single-pass cell tile mesh builder.
- `collide.rs`: **Capsule-vs-triangle collision** + 2D per-cell spatial grid lookup for concave retail interiors (`Doc Mitchell's House`, Vault corridors, doors, stairs) and exterior statics!
- `combat.rs`: `fnv_decomp`-matched FNV damage formula (DT/DR 20% floor, ammo subtypes `STD/HP/AP/OC/MC`, weapon condition, limb cripple, V.A.T.S. hit chance & crits).
- `skin.rs`: Deterministic 2-bone LBS vertex skinning with zero double-precision ops.

### 5.4 Clean-Slate Modular PSP Engine (`psp_engine/`, C11 `-Werror`, each `.c` < 650 lines)

1. **`core/` (`main.c`, `boot.c`, `pak_vfs.c`, `edram_me.c`, `config.c`, `input.c`, `save.c`):**
   - `boot.c` + `main.c`: Sets callbacks, 333 MHz clock, analog pad, `sceKernelDcacheWritebackInvalidateAll()`, and **calls `gfx_init()` FIRST** — rendering Frame 0 ("FALLOUT: NEW VEGAS PSP v2 — BOOTING...") and live Mojave Amber boot log lines for every step (`Display`, `VFS & Packs`, `Config`, `AV Modules`, `eDRAM/ME Probe`, `World Index`, `Audio`, `Title`).
   - `pak_vfs.c`: Unified virtual pack reader seamlessly mounting `disc0:/PSP_GAME/USRDIR/data/` **and** auto-detecting optional sidecar packs in `ms0:/PSP/GAME/FNVPSP/packs/` (and `ef0:/PSP/GAME/FNVPSP/packs/`), enabling Hybrid `<1.8 GB` UMD `.ISO`/`.CSO`/`.ZSO` + full 5-DLC / 65k-voice sidecars with zero user configuration!
   - `edram_me.c`: **Never calls `pspSdkLoadStartModule(..., PSP_MEMORY_PARTITION_KERNEL)` from user mode.** Reads `sceGeEdramGetSize()` safely (automatically using 4 MiB on PPSSPP or when `fnv_edram.prx` is loaded via CFW `PLUGINS.TXT`/`GAME.TXT`, else safe 2 MiB baseline; optional `kubridge` hook when `edram_4mb_prx=1`, restart required on Pause Menu toggle). Supports optional compile-time `ENABLE_ME_MIST=1` for `mcidclan` MIST/VME dual-core jobs.
   - `input.c` & `save.c`: Strictly Third-Person Only (**R = Fire**, **L = V.A.T.S.**, Analog = Move, 3 presets); FormID-based Save v2 (4 manual slots + AutoSave + CRC32 + RAM/Disk World Memory for killed enemies, looted containers, unlocked doors, quests, rep, companions, notes, implants, perks).
2. **`gfx/` (`gfx_device.c`, `gfx_texpool.c`, `gfx_mesh.c`, `gfx_terrain.c`, `gfx_sky.c`, `gfx_hud.c`, `gfx_pipboy.c`):**
   - `gfx_device.c`: Alternating double-buffered `GU_DIRECT` **1 MiB display lists** (`2 × 262,144` words); `psp_vfpu.h` strictly uses scratch matrices `M400–M700` (never clobbering `libpspgum` `M000–M300`!).
   - `gfx_texpool.c`: 256-slot (2 MiB VRAM) / 384-slot (4 MiB VRAM) + 64 MB Main-RAM LRU pool using standard safe `memcpy()` (never VFPU EDRAM stores or DCache writeback on `0x04000000+`), CLUT8 + 3-level mipmaps, per-submesh `NiAlphaProperty` (`sceGuAlphaFunc`) + `NiStencilProperty` cull control.
   - `gfx_mesh.c`: Multi-material `.pmdl` renderer with **per-FormID `TXST` texture override slots** (Vault 21 renders Vault 21!), composite `RACE`+`ARMO`+`WEAP` NPC rendering, `.panm` + Rust 2-bone LBS skinning, and 64-byte-aligned `memalign(64, ...)` non-indexed static vertex cache.
   - `gfx_terrain.c` & `gfx_sky.c`: Single-pass pre-baked blended `.plnd`/`.ptex` exterior terrain (zero black seams, locked 30 FPS), shimmering water planes, 24h sky dome + 3D weather + subtle configurable Mojave horizon fog.
   - `gfx_hud.c` & `gfx_pipboy.c`: Authentic 480×272 Mojave Amber (or Green/Blue/White) HUD + RobCo Pip-Boy 3000 (`STATS`, `ITEMS`, `DATA` w/ Quests, up to 256 `XMRK` map markers, Notes Codex, 6 Radio Stations) + `L+R+SELECT` live 3-pipeline perf monitor.
3. **`world/` (`world_stream.c`, `world_cell.c`, `world_camera.c`, `world_physics.c`, `world_ai.c`):**
   - Streams retail `.pcel` cells & `.plnd` terrain tiles from `.ppak` archives via Rust `stream.rs` + `cull.rs`; handles `XTEL` teleport doors seamlessly into any retail interior or DLC worldspace (**zero proxy rooms!**).
   - Over-the-right-shoulder Third-Person Only camera with spring-arm collision, shoulder combat tighten (no ADS zoom), V.A.T.S. orbit cam, and FNV dialogue close-up zoom.
   - Capsule-vs-triangle concave collision (`collide.rs`), swimming + `O2` breath gauge, and 24-hour Radiant AI schedules + combat AI.
4. **`gameplay/` (`fnv_logic.c`, `rpg_system.c`, `combat_vats.c`, `dialogue_quest.c`, `companions.c`, `minigames.c`):**
   - Redesigned FormID-driven `fnv_decomp_bridge/fnv_decomp_bridge.h` v2 + Rust `combat.rs`.
   - Full all-in-one FNV gameplay: Doc Mitchell 3-page CharGen, 13 skills, 16+ Perks, Dr. Usanagi's 9 Endurance-capped Implants, Hardcore `H2O`/`FOD`/`SLP`/`HoT`, crime/Karma/disguises, weapon mods & ammo subtypes, R-Fire / L-V.A.T.S. limb combat, FormID-keyed Act I–III + 5-DLC + side-quest/dialogue state machines hydrated directly from retail `story.psto` (`QUST`/`DIAL`/`INFO`/`TCLT`/`CTDA`/`NOTE`/`TERM`) & `voice_index.pvox`, choice-reactive 6-slide Ending Slideshow, all 8 companions + Companion Wheel + loyalty quests, Lockpicking/RobCo Hacking/3 Crafting stations, Blackjack/Roulette/Slots & 3-lane Caravan.
5. **`audio/` (`audio_me.c`, `audio_radio.c`, `audio_voice.c`, `media_video.c`):**
   - Official 333 MHz Media Engine `sceMp3` streaming thread + RAM-cached PCM SFX mixer (0 FPS drop, sleep/wake safe).
   - 6 Pip-Boy Radio stations (+real Mr. New Vegas & Tabitha DJs), 9 Dynamic Context Scores, `voice_index.pvox` + `.pvpk` streaming (408 B RAM for ~65k voice lines w/ music ducking), and `sceMpegRingbuffer` `.mps` + synced `.mp3` cutscene playback (with skippable storyboard fallback).

### 5.5 Cross-Platform Builders, Hybrid UMD Exporter & Documentation

- **Apple Silicon macOS SwiftUI App (`macos_app/`):** `FNV PSP Builder.app` + `.dmg` + `.zip` with 5 tabs (`Steam & Files`, `Optimize`, `Controls` + PDF button, `Build & Export` + Hybrid `<1.8 GB` UMD split + Standalone PSP Converter, `Roadmap`) and live 64 MB RAM / 2–4 MiB eDRAM gauges.
- **Windows x64 & Linux x64 Builders (`desktop_builder/`, `scripts/build_windows.ps1`, `scripts/build_linux.sh`, `.github/workflows/build-cross-platform.yml`):** Full feature parity GUI + native `fnv-pipeline` + `psp_image_export.py`, compiled via CI and attached to every GitHub release.
- **Documentation:** Illustrated 4-page `docs/FNV_PSP_Controls_Guide.pdf`, `docs/ROADMAP.md` (with 1:1 parity scorecard for `v2.0.0-alpha.1` → `v2.1` → `v2.2` → `v1.0.0` GECK `SCPT` VM & GitHub Wiki sync), and `README.md` with user's personal note preserved verbatim + CFW `PLUGINS.TXT` 4 MiB eDRAM instructions.

---

## 6. Builder Engineering Calls (Please Check While Reading)

1. **Versioning (`v2.0.0-alpha.1`):** Cleanly separates the clean-slate v2 rebuild from archived `legacy-v0` (`v0.1`–`v0.21.1`) while sorting monotonically above `v0.21.1` on GitHub Releases.
2. **Indexed `.ppak` / `.pvpk` Archives:** Packs loose cells, models, textures, animations, and 65k voice lines into indexed binary blobs instead of 100k loose files — eliminating FAT32 directory-scan stalls and gigabytes of Memory Stick cluster slack.
3. **CFW-Safe 4 MiB eDRAM Handling:** Drops user-mode `pspSdkLoadStartModule(..., PSP_MEMORY_PARTITION_KERNEL)` completely; auto-detects 4 MiB via `sceGeEdramGetSize()` (works natively on PPSSPP and with CFW `PLUGINS.TXT`/`GAME.TXT`-loaded `fnv_edram.prx`), supports optional `kubridge` when `edram_4mb_prx=1`, and requires a clean restart on Pause Menu toggle.
4. **Build-Time Blended 1-Pass `LAND` Terrain Baking:** Parses `LTEX`/`TXST`/`ATXT`/`VTXT` and pre-blends each exterior cell's 4-layer ground texture into a single CLUT8 `.ptex` tile (guaranteed Mojave dirt fallback, zero black seams, 1 GE pass at full 30 FPS).
5. **Concave Interior Capsule-vs-Triangle Collision:** Extracts simplified Havok `bhk*` (or decimated visual fallback) triangles into `.pmdl` and resolves capsule-vs-triangle collisions via a per-cell 2D spatial grid in `psp_rust_core`.
6. **Real `sceMpeg` Cutscenes (`.mps` + sidecar `.mp3`):** Uses `ffmpeg`-native MPEG-2 PS (`.mps`) for Sony's `sceMpegRingbuffer` paired with synchronized `.mp3` on `sceMp3`, with skippable Mojave storyboard fallback.
7. **Clean FormID-Driven `fnv_decomp_bridge.h` v2 & Save v2 (No Legacy Save v10 Migration):** Unifies all items, outfits (`MODS`→`TXST`), quests, dialogue, markers, and saves cleanly around retail FormIDs; ESM-hydrated FormID-keyed state machines drive story/companions/Radiant AI now, keeping the full GECK `SCPT` bytecode VM on the roadmap for `v1.0.0`.
8. **Clean Carry-Forward of Proven Low-Level Infrastructure:** Refactors and carries the verified `EABI32 ↔ O32` Rust trampoline + symbol auditor, verified `fnv_edram.prx` `.lib.ent`/`0xD8633888` kernel stub, and ISO-9660/CSO/ZSO codec into v2 rather than re-inventing solved low-level binary code.

## 7. Left to the Implementation Plan

- Exact byte layouts of structs in `common/fnvpsp_v2.h` and `fnv_decomp_bridge/fnv_decomp_bridge.h`.
- Exact TDD test cases, synthetic retail-format ESM/BSA/NIF/DDS/`TXST`/`MODS`/`LAND`/`bhk`/`.kf` test generators, and CI verification commands.
- Internal helper naming and SwiftUI/Tkinter styling details.
