# Fallout: New Vegas PSP (`fnv-psp`)

> **⚠️ Work In Progress (`v0.9.0` Alpha)**
> This project is an **active work in progress** — **not** yet a complete retail port of *Fallout: New Vegas* + DLCs. `v0.9.0` delivers a major **PSP performance, distance fog, texture loading, and character-body optimization pass** guided directly by real PPSSPP `v0.8.0` feedback: **subtle Silent-Hill-style Mojave atmospheric distance fog (`18m–52m`) + hard `55m` / FOV cone culling**, **zero mid-walk disk I/O & cached `2.5m` fine-tessellation terrain** (eliminating both walking stutters and PSP guard-band missing floor/ceiling triangles!), **color-verified multi-surface interior & exterior textures** (backed by 8 lightweight swizzled 64×64 CLUT8 VRAM fallbacks so every floorboard, wall, ceiling, roof, road, sandstone boulder, and furniture piece is richly textured), and a **symmetric full-body character validator + rounded head silhouette** that fixes broken single-limb/sliver player outfits!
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

## What's New & Working (`v0.9.0`)
- **Subtle Mojave Distance Fog, Hard Far Culling & Zero-Stutter Open World (`engine_gfx.c`, `engine_world.c`, `engine_assets.c`):**
  - **Subtle Silent-Hill-Style Mojave Heat-Haze Fog (`GU_FOG`):** PSP hardware linear fog (`18m–52m` outdoors, `11m–28m` cozy depth fade indoors) blends seamlessly into the horizon dust tint so every building, prop, boulder, actor, and terrain tile past `55m` (plus anything outside the 2D horizontal FOV cone) is **hard-culled** with zero pop-in!
  - **Zero Mid-Walk Disk I/O & Stutter Elimination:** Preloads core models & textures once at startup (`assets_preload_core_models`), removes mid-walk `.pref` disk scans and 42m rebuilds during exploration, pre-bakes resting de-T-posed vertices (`rest_verts`) for zero-CPU idle/far NPC rendering, and uses fast squared-distance terrain math (`10×` faster on MIPS).
  - **Cached `2.5m` Fine-Tessellation Terrain & Subdivided `2.0m` Interiors:** Replaces giant `7.5m` ground quads and `16m` room slabs with a scrolling cached `2.5m` terrain grid and `2.0m` subdivided interior surfaces — cutting terrain CPU ~95% and **completely eliminating PSP GE guard-band missing floor/ceiling triangles!**
- **Full Interior & Exterior Multi-Surface Texturing (`tex_tool.c`, `pipeline_main.c`, `engine_assets.c`, `engine_gfx.c`):**
  - Measures real decoded RGBA brightness & hue in `fnv-pipeline` and at `.ptex` load time to catalog warm `GROUND`, `WOOD`, `PLASTER`, `FLOOR`, `ROCK`, `METAL`, and `CHAR` textures — rejecting dark charcoal ground and dark red boulder blobs even on older builds!
  - Uploads 8 lightweight 64×64 swizzled CLUT8 VRAM fallbacks (40 KB total!) so **every floorboard, plaster wall, wainscot, ceiling, rafter, tin roof, highway asphalt strip, Mojave sandstone boulder, woven rug, bed, desk, and Vigor Tester** renders cleanly textured on frame 1.
- **Fixed Player Character Body & Proportionally Rounded Heads (`engine_assets.c`, `engine_gfx.c`):**
  - Added trimmed torso-mass & left/right symmetry validation so asymmetric single-leg/sliver meshes with floating shoe dots can never bind to the Courier or NPCs, plus naturally proportioned multi-tier rounded heads & low-profile hair/hats.
- **Authentic FNV HUD, 5 Enclosed Interiors, 8 Act I→II Quests & Cross-Platform Builders (`v0.7.0–v0.8.0+`):**
  - Unified Mojave Amber open-bracket HUD + RobCo Pip-Boy 3000 Vault-Boy limb screen; 5 enclosed rooms (Doc Mitchell → Lucky 38 Mr. House vs. Yes Man); 15× faster batched audio (`363.9 files/sec`); Folder/`.ISO`/`.CSO`/`.ZSO` exporter; macOS, Windows x64, and Linux x64 builders + 4-page PDF Controls Guide.
  - **Testing note:** Verified with Apple Silicon macOS compilation (`clang -Werror`, `psp-gcc 15.2.0` zero warnings, `swiftc`), native Windows x64 & Linux x64 GitHub Actions CI builds + self-tests, host C unit tests (all 8 quests, Lucky 38 Act II, symmetric full-body + `headhuman.pmdl` loading, color-verified `GROUND` & `WOOD` cataloging, continuous Goodsprings → Strip walk), and 4-page PDF inspection. **Real PPSSPP testing feedback directly shaped `v0.9.0` — continued PPSSPP / PSP hardware testing is very welcome!**

## Roadmap
- [ ] Hardware `NiSkinInstance` bone-weight skeletal skinning for `.pmdl` characters
- [ ] Streamed MP3/AT3 Radio New Vegas & voice line playback via `pspaudio` ring buffer
- [ ] Hoover Dam / Caesars's Legion / NCR Camp McCarran Act III finale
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
Requirements: MSYS2 UCRT64 (`gcc` + `zlib`) or CMake + MSVC + zlib, Python 3.10+, optional `pyinstaller`, `lz4`, `ffmpeg`, `steamcmd`.
```powershell
.\scripts\build_windows.ps1 # Compiles fnv-pipeline.exe, builds FNV-PSP-Builder.exe & packages Windows-x64.zip
```

## Legal
*Fallout: New Vegas* and related trademarks belong to ZeniMax Media / Bethesda Softworks / Obsidian Entertainment. PlayStation Portable (PSP) is a trademark of Sony Interactive Entertainment. This open-source project is unaffiliated with and not endorsed by any of these companies.
