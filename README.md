# Fallout: New Vegas PSP (`fnv-psp`)

> **⚠️ Work In Progress (`v0.13.5` Alpha)**
> This project is an **active work in progress** aiming to be **as close to a 1:1 port of *Fallout: New Vegas* + all 5 DLCs as possible on Sony PSP-2000/3000 hardware**. `v0.13.5` permanently fixes the **50% radio FPS drop** and brings **true integration of original FNV music, radio, SFX & NPC voice acting** via PSP's **secondary 333 MHz Media Engine (`sceMp3` + `sceMpeg`)** and a pure-integer zero-libm RAM SFX mixer (locked **30 FPS**!), adds **Sony PSP Allegrex VFPU `NiSkinInstance` 2-bone matrix skinning** + **Layer 4 impossible-edge pruner** + **wrist-locked Pip-Boy 3000** + **multi-clip `.kf`/`.panm` animation state machine** (fixing all remaining player mesh glitches!), and wires **multi-material retail `.pmdl` buildings** + **live `mojave_land.plnd` 4-layer terrain splatting**!
>
> **🤖 AI-Powered Development Disclaimer**
> This project's code, architecture scaffold, build scripts, icon assets, PDF manual, and documentation are **powered by AI** (developed with AI assistance and human direction). Please review, test, and audit code carefully — especially before running on hardware or integrating upstream sources.
>
> **📖 Fully Open Source (MIT License)**
> Released under the [MIT License](LICENSE). **Zero copyrighted game assets, binaries, or proprietary data are included or distributed.** You must own a legal copy of *Fallout: New Vegas* (and any DLCs) on Steam/GOG to extract and convert game files.

A cross-platform **macOS (Apple Silicon) / Windows (x64) / Linux (x64) builder GUI**, **portable C11 asset optimization pipeline (`fnv-pipeline`)**, **UMD ISO/CSO/ZSO exporter (`psp_image_export.py`)**, **illustrated 4-page Controls Guide PDF ([docs/FNV_PSP_Controls_Guide.pdf](docs/FNV_PSP_Controls_Guide.pdf))**, and **hybrid Sony PSP-2000/3000 engine (`EBOOT.PBP`)** inspired by:
- [`pedroh77/MacBeth`](https://github.com/pedroh77/MacBeth) — native Apple Silicon macOS packaging & Steam integration UX
- [`z2442/oot-PSP`](https://github.com/z2442/oot-PSP) — native PSP GU rendering, custom menus, control remapping & hardware targeting
- [`momusdigital/fnv_decomp`](https://github.com/momusdigital/fnv_decomp) — byte-exact *Fallout: New Vegas* 1.4.0.525 decompilation for portable game logic
- [`slaterain/nv-rs`](https://github.com/slaterain/nv-rs) — architectural reference for typed Rust *Fallout: New Vegas* combat, weapons, and O(1) cell-grid systems
- [`AndrewAltimit/rust-psp`](https://github.com/AndrewAltimit/rust-psp) — reference for `no_std` Rust on `mipsel-sony-psp`, VFPU math, and PSP hardware/ME architecture
- [`hobbo91/ReSA-PSP-DX`](https://github.com/hobbo91/ReSA-PSP-DX) — architectural reference for vast PSP open-world streaming, distant horizon LODs, graphics presets, and live performance telemetry

---

## Project Decisions
- **Desktop Builders:** **Apple Silicon macOS** (`FNV PSP Builder.app` / `.dmg`), **Windows x64** (`FNV-PSP-Builder.exe` + `fnv-pipeline.exe`), and **Linux x64** (`FNV-PSP-Builder.sh` + native `fnv-pipeline`) — prebuilt packages in [GitHub Releases](../../releases)
- **Engine Architecture:** Hybrid — `fnv_decomp`-compatible game-logic ABI bridge + new PSP GU renderer (`disc0:/` UMD and `ms0:/` Memory Stick compatible)
- **Release Scope:** Base game (`22380`) + all 5 major DLCs (`DeadMoney` `72730`, `HonestHearts` `72740`, `OldWorldBlues` `72750`, `LonesomeRoad` `72760`, `GunRunnersArsenal` `72840`) + optional pre-order packs
- **Controls:** Strictly **Third-Person Only** (no first-person mode, no ADS zoom), **R-Trigger = Fire**, **L-Trigger = V.A.T.S.**, Analog Nub = Move — full illustrated guide in [`docs/FNV_PSP_Controls_Guide.pdf`](docs/FNV_PSP_Controls_Guide.pdf)

## What's New & Working (`v0.13.5`)
- **Zero-FPS-Drop PSP 333 MHz Media Engine Hardware Audio & Video (`engine_audio.c`, `engine_media.c`, `profile_tool.c`, `main.c`):**
  - **50% Radio FPS Drop Eliminated:** Replaced all `sinf()`/`expf()`/`fmodf()` calls in the audio render loop with a 256-entry Q15 integer sine LUT + integer phase accumulators, lowered audio thread priorities (`0x26..0x28` vs main render thread `0x20`), and offloaded ALL MP3 decoding to PSP's secondary **333 MHz Media Engine (`sceMp3` + `sceAudioSRCChReserve`)** -> locked **30.0 FPS**!
  - **True Integration of Original FNV Music, Radio, SFX & NPC Voice Acting:** `fnv-pipeline` now emits PSP Media Engine compliant `44.1 kHz` CBR MPEG-1 Layer III (`-write_xing 0 -id3v2_version 0`), indexes `data/audio_catalog.txt` (with automatic directory scan fallback for existing builds!), and pre-decodes all 9 core gameplay SFX slots into instant RAM-cached `22 kHz` mono PCM WAVs (`data/sound/psp_sfx/sfx_0.wav`..`sfx_8.wav`). Streams **Inon Zur Mojave Ambient Score** (Radio OFF), **Radio New Vegas**, **Mojave Music Radio** (with live track titles on Pip-Boy `RADIO`), **9 authentic FNV SFX**, and **character-matched retail NPC Voice Acting** with automatic music ducking during dialogue!
  - **PSP Media Engine `sceMpeg` Cutscene Engine (`engine_media.c`):** Loads `PSP_AV_MODULE_AVCODEC`, `PSP_AV_MODULE_MP3`, and `PSP_AV_MODULE_MPEGBASE`, indexes `data/video/video_catalog.txt`, and decodes PSP `.pmf`/`.mps` H.264 streams with seamless fallback to the 3D Benny opening cutscene.
- **VFPU `NiSkinInstance` 2-Bone Skinning, `.kf` State Machine & Final Player Mesh Fixes (`nif_tool.c`, `engine_anim.c`, `engine_assets.c`, `engine_gfx.c`, `cull.rs`):**
  - Parses real retail `NiSkinInstance`/`NiSkinData` bone weights (`FNVPSP_PMDL_FLAG_SKINNED`) with smooth anatomical weight generation for legacy `.pmdl`s, skins vertices on PSP's **Allegrex VFPU (`lv.q`/`vtfm4.q`/`vscl.q`/`vadd.q`)** (eliminating groin tearing, chicken-wing shoulders & ribcage pinching!), adds a **Layer 4 Impossible-Edge & Outlier Triangle Pruner**, locks Courier 6's Pip-Boy 3000 directly onto the exact deformed left wrist bone, and drives an 8-state multi-clip `.kf`/`.panm` cross-fade animation state machine.
- **Multi-Material Retail `.pmdl` Architecture & Live `mojave_land.plnd` 4-Layer Terrain (`nif_tool.c`, `engine_assets.c`, `engine_world.c`, `engine_gfx.c`):**
  - Extracts per-shape `BSShaderTextureSet` diffuse textures (`FNVPSP_PMDL_FLAG_MULTIMAT`) for multi-material retail `.pmdl` Mojave buildings, blends real bilinearly sampled `FalloutNV.esm` `mojave_land.plnd` elevation tiles into `world_terrain_height`, and renders **4-Layer Mojave Terrain Splatting** (Sand, Scrub Dirt/Wash, Steep Canyon Sandstone Rock, Weathered Asphalt Highway + dashed amber centerline).
- **Previous Milestones (`v0.11–v0.13.0`):**
  - 3-Layer below-foot shard sanitizer, Doc Mitchell 3-page CharGen (40-pt S.P.E.C.I.A.L., 3 Tags, 8 Traits), Lockpicking & RobCo Terminal Hacking minigames, Campfire/Workbench/Reloading crafting, 3-Slot Weapon Mods, Thrown Explosives & Melee/Unarmed V.A.T.S., Crime/Karma/Pickpocketing ("Shady Sands Shuffle") & Faction Disguises, Save v5, audited `no_std` Rust MIPS2 core (`psp_rust_core`), `1,400m × 1,400m` 28-hub Mojave streaming, 480m Skyline LODs & 12-Quest Multi-Objective Branching System.

## Refined 1:1 Port Roadmap (`v0.13.5` → `v1.0.0`)
See [`docs/ROADMAP.md`](docs/ROADMAP.md) for the complete 1:1 retail *Fallout: New Vegas* parity scorecard & engineering audit:
- [x] **`v0.11`** — Audited `no_std` Rust PSP MIPS2 core (`psp_rust_core`), vast `1,400m × 1,400m` 28-hub Mojave streaming, 480m Skyline LODs, Graphics Presets, Perf Monitor & Ammo Subtypes (`STD/HP/AP/OC/MC`)
- [x] **`v0.12`** — `NiNode` transform baking, distinct NPC outfits, gabled Mojave buildings/cacti/landmarks, subtle fog (`52m–250m`) + 32-seg sky dome, 12-Quest Multi-Objective Branching System, ESM `LAND` (`mojave_land.plnd`), `.bik` MP4 transcoding & streamed Radio
- [x] **`v0.13`** — Permanent 3-Layer below-foot player shard fix + head/hair/Pip-Boy polish; Doc Mitchell 3-page CharGen (S.P.E.C.I.A.L./Tags/8 Traits); Lockpicking & RobCo Terminal Hacking minigames; Campfire/Workbench/Reloading crafting; 3-Slot Weapon Mods; Thrown Explosives & Melee/Unarmed V.A.T.S.; Crime/Karma/Pickpocketing ("Shady Sands Shuffle") & Faction Disguises; Save v5
- [x] **`v0.13.5`** — **Zero-FPS-Drop PSP Media Engine Audio/Video, VFPU `NiSkinInstance` Skinning & 4-Layer Retail Terrain:** Secondary 333 MHz ME hardware `sceMp3` Radio New Vegas / Mojave Music / Inon Zur Ambient / NPC Voice Acting + RAM-cached retail PCM SFX + pure-integer LUT mixer (locked 30 FPS!) + `sceMpeg` video engine; real `NiSkinData` export + Allegrex VFPU 2-bone LBS skinning + Layer 4 edge pruner + wrist-locked Pip-Boy + `.kf`/`.panm` state machine; multi-material retail `.pmdl` buildings & live `mojave_land.plnd` 4-layer terrain splatting
- [ ] **`v0.14.0`** — **1:1 Companions, Casinos, Caravan & 25+ Side Quests:** All 8 Companions + 8-slice PSP Companion Wheel & personal quests; Blackjack/Roulette/Slots + 3-lane Caravan card game; 25+ flagship Mojave side quests & Vaults 3/11/19/22/34
- [ ] **`v0.15.0`** — **1:1 Living Mojave, Act II–III Story & 4 Faction Endings:** 24h Day/Night + Wait/Sleep + Flashlight + Weather + Swimming + Radiant AI schedules; full NCR/Legion/House/Yes Man alliances; *Second Battle of Hoover Dam* (4 endings) + dynamic Ending Slideshow; full Hardcore `SLP`/weighted ammo/Stimpak HoT
- [ ] **`v0.16.0`** — **1:1 All 5 Major DLC Full Campaigns:** Complete *Dead Money*, *Honest Hearts*, *Old World Blues*, *Lonesome Road* & *Gun Runners' Arsenal* (all 27 unique weapons, 40+ mods & challenges)
- [ ] **`v0.17.0`** — **1:1 Full World (~187 Locations), `XTEL` Interiors, FaceGen & Arsenal Parity:** Stream all ~187 Mojave exterior cells & hundreds of enterable `XTEL` interiors from `FalloutNV.esm`, retail FaceGen NPC faces + `.lip` lip-sync, ~120+ weapons, ~88 perks & Clinic Implants
- [ ] **`v1.0.0`** — **1:1 `fnv_decomp` + Clean-Room GECK Script VM Certification:** Direct MIPS `fnv_decomp` compilation + `SCPT`/`CTDA`/`DIAL`/`INFO`/`QUST` GECK bytecode VM executing every retail quest & DLC script natively from user ESMs at certified locked 30 FPS on PSP-2000/3000

## Building from Source

### macOS (Apple Silicon)
Requirements: Command Line Tools (`clang`, `swiftc`), [`pspdev`](https://github.com/pspdev/pspdev) at `~/pspdev` (to rebuild `EBOOT.PBP`), optional `brew install --cask steamcmd` & `brew install ffmpeg`.
```bash
./scripts/build_app.sh      # Rebuilds fnv-pipeline, EBOOT.PBP, icons, Controls PDF & FNV PSP Builder.app
./scripts/export_release.sh # Builds & exports .app, .dmg, .zip, EBOOT.PBP, PDF & SHA256SUMS.txt
```
Note: Because `FNV PSP Builder.app` is ad-hoc signed (not notarized), right-click → **Open** on first launch if macOS Gatekeeper prompts.

### Linux (x64 / arm64)
Requirements: `build-essential` (`gcc`/`clang`), `zlib1g-dev`, `python3`, `python3-tk`, optional `ffmpeg` & `steamcmd`.
```bash
./scripts/build_linux.sh    # Builds native fnv-pipeline, runs self-test & packages FNV-PSP-Builder-Linux.tar.gz
python3 desktop_builder/fnv_psp_builder.py
```

### Windows (x64)
Requirements: MSYS2 UCRT64 (`gcc` + `zlib`) or CMake + MSVC + zlib, Python 3.10+, optional `pyinstaller`, `lz4`, `ffmpeg`, `steamcmd`.
```powershell
.\scripts\build_windows.ps1 # Compiles fnv-pipeline.exe, builds FNV-PSP-Builder.exe & packages Windows-x64.zip
```

## Legal
*Fallout: New Vegas* and related trademarks belong to ZeniMax Media / Bethesda Softworks / Obsidian Entertainment. PlayStation Portable (PSP) is a trademark of Sony Interactive Entertainment. This open-source project is unaffiliated with and not endorsed by any of these companies.
