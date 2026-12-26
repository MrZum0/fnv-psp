# Fallout: New Vegas PSP (`fnv-psp`)

> **⚠️ Work In Progress (`v0.7.0` Alpha)**
> This project is an **active work in progress** — **not** yet a complete retail port of *Fallout: New Vegas* + DLCs. `v0.7.0` fixes **4 critical retail FNV model-extraction/loading bugs** so original retail `.nif` character/creature/architecture/rock models actually render on PSP, replaces the old `±22m` Goodsprings arena with a **seamless walkable open-world Mojave Wasteland** (rolling desert terrain, paved I-15/US-95 highways, skyline landmarks & live continuous region streaming from Goodsprings to New Vegas), delivers a **10×–25× faster batched audio optimizer** (pure-C MP3 pass-through + 16-file parallel `ffmpeg` batches), and adds **Windows x64 & Linux x64 desktop builders** alongside Apple Silicon macOS!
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

---

## Project Decisions
- **Desktop Builders:** **Apple Silicon macOS** (`FNV PSP Builder.app` / `.dmg`), **Windows x64** (`FNV-PSP-Builder.exe` + `fnv-pipeline.exe`), and **Linux x64** (`FNV-PSP-Builder.sh` + native `fnv-pipeline`) — prebuilt packages in [GitHub Releases](../../releases)
- **Engine Architecture:** Hybrid — `fnv_decomp`-compatible game-logic ABI bridge + new PSP GU renderer (`disc0:/` UMD and `ms0:/` Memory Stick compatible)
- **Release Scope:** Base game (`22380`) + all 5 major DLCs (`DeadMoney` `72730`, `HonestHearts` `72740`, `OldWorldBlues` `72750`, `LonesomeRoad` `72760`, `GunRunnersArsenal` `72840`) + optional pre-order packs
- **Controls:** Strictly **Third-Person Only** (no first-person mode, no ADS zoom), **R-Trigger = Fire**, **L-Trigger = V.A.T.S.**, Analog Nub = Move — full illustrated guide in [`docs/FNV_PSP_Controls_Guide.pdf`](docs/FNV_PSP_Controls_Guide.pdf)

## What's New & Working (`v0.7.0`)
- **Fixed Real Retail *Fallout: New Vegas* Model Extraction & Streaming (`nif_tool.c`, `esm_tool.c`, `bsa_tool.c`, `engine_assets.c`, `engine_gfx.c`):**
  - **Fixed Gamebryo `user_ver == 11` NIF Parser Bug:** Removed the Skyrim-only (`user_ver >= 12`) 4-byte `material_crc` over-read that previously misaligned and rejected retail FNV `.nif` meshes; added Gamebryo Z-up → PSP Y-up coordinate/normal conversion and exact floor grounding (`bounds_center[1] = minp[1]`)
  - **Fixed Retail ESM `MODL` Paths & Case-Sensitivity:** Automatically prepends `"meshes/"` to retail ESM `MODL` strings and lowercases all extracted BSA & output `.pmdl`/`.ptex`/`.panm` filenames so case-sensitive PSP `disc0:/` ISO-9660 and Linux filesystems match 100%
  - **Eliminated the 512-Entry Cap:** `world_assets.pmap` and `cell_refs.pref` are now sorted and binary-searched directly on disk in `O(log N)` across ALL 15,000+ retail assets and 200,000+ cell placements, backed by `data/model_catalog.txt` and `data/tex_catalog.txt` (per-category budgets for `CHAR`, `CREA`, `ARCH`, `ROCK`, `PROP`, `GROUND`) and a 48-slot `.pmdl` cache
- **Seamless Walkable Open-World Mojave Wasteland (`engine_world.c`, `engine_gfx.c`, `engine_ui.c`):**
  - **No More `±22m` Invisible Wall!** Walk freely across a continuous `350m × 350m` Mojave Wasteland with smooth rolling desert terrain (`world_terrain_height`, flattening automatically on town pads & roads), paved **I-15 / US-95 highways**, and distant iconic **Mojave Skyline Landmarks** (Lucky 38 Needle, Dinky the T-Rex, Bison Steve Coaster, Helios One Solar Tower, Goodsprings Water Tower) visible from across the desert
  - Walk seamlessly out of **Goodsprings** → **Jean Sky Diving** → **Primm (I-15)** → **Nipton Hwy 95** → **Novac (Dinky)** → **Helios One Ridge** → **Boulder City** → **Gun Runners Kiosk** → **New Vegas Strip** — or take the daring **Sloan / Quarry Road** direct northern shortcut straight toward Vegas!
  - Live continuous player coordinate tracking on the 2D Pip-Boy Mojave Map + automatic first-visit Discovery XP banners + Fast Travel to all Mojave & 5 DLC zones
- **10×–25× Faster Audio Stream Optimization (`profile_tool.c`):**
  - **Pure-C MPEG Layer III Header Inspector:** Already PSP-compatible `.mp3` voice/radio files are fast-copied directly in C with **zero `ffmpeg` process spawns**
  - **16-File Batched Parallel `ffmpeg` Encoding:** Remaining `.wav`/`.ogg`/high-bitrate audio files encode 16 per `ffmpeg` process with LAME `-compression_level 7` (identical PSP runtime decode cost!) across up to 16 CPU cores, with automatic per-file fallback so corrupt source files can never fail or wedge a batch
- **Windows, Linux & macOS Desktop Builders (`macos_app/`, `desktop_builder/`, `scripts/`):**
  - **macOS (Apple Silicon):** Native SwiftUI `FNV PSP Builder.app` (`.dmg` & `.zip`)
  - **Windows (x64) & Linux (x64):** Cross-platform `FNV-PSP-Builder` dark Mojave-Amber desktop GUI (`desktop_builder/fnv_psp_builder.py` + native `fnv-pipeline` + pure-Python LZ4 `.zso` fallback for `.ISO`/`.CSO`/`.ZSO` export), built automatically by GitHub Actions CI
- **Smart PSP Hardware Graphics, Act I Storyline & Core FNV RPG (`v0.4`–`v0.6`):**
  - **8-bit CLUT8 (`GU_PSM_T8`)** Median-Cut 256-color palettes (50% VRAM savings), **3-level swizzled hardware mipmaps (`GU_LINEAR_MIPMAP_LINEAR`)**, Mitchell-Netravali + unsharp sharpening, 4×4 Bayer dithering, non-diffuse skip (`_n/_g/_m/_e/_sk`), and `GU_LIGHT0` Mojave sun lighting
  - 5 Act I quests (*Ain't That a Kick in the Head* → *They Went That-a-Way* → Benny / Platinum Chip + *Ghost Town Gunfight*, *My Kind of Town*, *Boulder City Showdown*), 4 enterable interiors, 18+ NPCs, 7 factions, 8 perks, Level-Up, Barter, 6-limb CND/RAD, `pspaudio` stereo SFX, UMD-safe Memory Stick saves (`ms0:/PSP/SAVEDATA/FNVPSP000/slot0.fnvsav`), and the illustrated 4-page PDF Controls Guide
  - **Testing note:** Verified with Apple Silicon macOS + Linux/Windows CI builds, host C unit tests (retail FNV `user_ver==11` tangent NIF parsing, ESM `"meshes/"` prefixing, on-disk `pmap`/`pref` streaming, continuous Goodsprings → Strip open-world walking, CLUT8/mipmaps, ISO/CSO/ZSO pure-Python LZ4 round-trip), audio batch throughput benchmark, and `pspdev` cross-compilation (`psp-gcc 15.2.0`, zero warnings). **Not yet tested on physical PSP hardware or PPSSPP** — hardware/emulator testers are very welcome!

## Roadmap
- [ ] Real PSP-2000/3000 & PPSSPP hardware testing and 30 FPS open-world cell profiling
- [ ] Skeletal mesh skinning (`NiSkinInstance` bone weights) for animated multi-bone character `.pmdl` meshes
- [ ] Act II factions & Hoover Dam / Lucky 38 (Mr. House, NCR, Caesar's Legion, Yes Man)
- [ ] Streamed MP3/AT3 Radio New Vegas & voice line playback via `pspaudio` ring buffer
- [ ] Full retail GECK quest/dialogue scripting bytecode VM (clean-room MIPS interpreter)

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
Requirements: MinGW-w64 (`gcc` + `zlib`) or CMake + MSVC + zlib, Python 3.10+, optional `pyinstaller`, `lz4`, `ffmpeg`, `steamcmd`.
```powershell
.\scripts\build_windows.ps1 # Compiles fnv-pipeline.exe, builds FNV-PSP-Builder.exe & packages Windows-x64.zip
```

## Legal
*Fallout: New Vegas* and related trademarks belong to ZeniMax Media / Bethesda Softworks / Obsidian Entertainment. PlayStation Portable (PSP) is a trademark of Sony Interactive Entertainment. This open-source project is unaffiliated with and not endorsed by any of these companies.
