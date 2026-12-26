# Fallout: New Vegas PSP (`fnv-psp`)

> **⚠️ Work In Progress (`v0.6.0` Alpha)**
> This project is an **active work in progress** — **not** yet a complete retail port of *Fallout: New Vegas* + DLCs. `v0.6.0` brings **original character `.pmdl` models & game diffuse textures** into the PSP renderer, upgrades the texture optimizer to take full advantage of Sony PSP hardware (**8-bit CLUT8 `GU_PSM_T8` palettes, 3-level hardware mipmaps, Mitchell-Netravali sharpening, Bayer dithering, per-category budgets, and directional sun lighting**), and adds an **illustrated 4-page PDF Controls Guide**.
>
> **🤖 AI-Powered Development Disclaimer**
> This project's code, architecture scaffold, build scripts, icon assets, PDF manual, and documentation are **powered by AI** (developed with AI assistance and human direction). Please review, test, and audit code carefully — especially before running on hardware or integrating upstream sources.
>
> **📖 Fully Open Source (MIT License)**
> Released under the [MIT License](LICENSE). **Zero copyrighted game assets, binaries, or proprietary data are included or distributed.** You must own a legal copy of *Fallout: New Vegas* (and any DLCs) on Steam to extract and convert game files.

A native **Apple Silicon macOS installer app (`FNV PSP Builder.app`)**, **asset optimization pipeline (`fnv-pipeline`)**, **UMD ISO/CSO/ZSO exporter (`psp_image_export.py`)**, **Controls Guide PDF ([docs/FNV_PSP_Controls_Guide.pdf](docs/FNV_PSP_Controls_Guide.pdf))**, and **hybrid Sony PSP-2000/3000 engine (`EBOOT.PBP`)** inspired by:
- [`pedroh77/MacBeth`](https://github.com/pedroh77/MacBeth) — native Apple Silicon macOS packaging & Steam integration UX
- [`z2442/oot-PSP`](https://github.com/z2442/oot-PSP) — native PSP GU rendering, custom menus, control remapping & hardware targeting
- [`momusdigital/fnv_decomp`](https://github.com/momusdigital/fnv_decomp) — byte-exact *Fallout: New Vegas* 1.4.0.525 decompilation for portable game logic

---

## Project Decisions
- **Mac Host:** Apple Silicon (`arm64`, M1–M5), macOS 14+
- **Engine Architecture:** Hybrid — `fnv_decomp`-compatible game-logic ABI bridge + new PSP GU renderer (`disc0:/` UMD and `ms0:/` Memory Stick compatible)
- **Release Scope:** Base game (`22380`) + all 5 major DLCs (`DeadMoney` `72730`, `HonestHearts` `72740`, `OldWorldBlues` `72750`, `LonesomeRoad` `72760`, `GunRunnersArsenal` `72840`) + optional pre-order packs
- **Controls:** Strictly **Third-Person Only** (no first-person mode, no ADS zoom), **R-Trigger = Fire**, **L-Trigger = V.A.T.S.**, Analog Nub = Move — full illustrated guide in [`docs/FNV_PSP_Controls_Guide.pdf`](docs/FNV_PSP_Controls_Guide.pdf)
- **Deliverable:** Single self-contained macOS installer (`FNV PSP Builder.app`, also packaged as `.dmg`, `.zip`, `EBOOT.PBP`, and `FNV_PSP_Controls_Guide.pdf` in [GitHub Releases](../../releases))

## What Works Today (`v0.6.0`)
- **Smart PSP Hardware Texture Optimizer (`pipeline_core/tex_tool.c`):**
  - **8-Bit Palettized CLUT8 (`GU_PSM_T8`, Recommended Default):** Median-Cut 256-color 32-bit RGBA8888 palettes give smooth true-color gradients at **HALF the VRAM of 16-bit textures** (128×128 mipmapped = 22 KB vs 32 KB un-mipmapped 16-bit)
  - **Mitchell-Netravali (`B=1/3, C=1/3`) Resampling + Unsharp Detail Boost:** Keeps small PSP textures crisp instead of blurry box-filter mush
  - **3-Level Swizzled Hardware Mipmaps (`GU_LINEAR_MIPMAP_LINEAR`):** Eliminates distant texture shimmer and improves PSP GE 8 KB texture-cache hit rate
  - **4×4 Ordered Bayer Dithering** for both CLUT8 and 16-bit (`RGB565`/`RGBA4444`/`RGBA5551`) formats
  - **Per-Category Budgets & Non-Diffuse Skip:** Prioritizes Characters/Armor/Weapons (`128 px`) & UI (`256 px`), automatically scales Clutter/Junk down to `64 px`, and skips unused normal/glow/mask maps (`_n`, `_g`, `_m`, `_e`, `_sk`)
- **Original Character Models & World Textures in PSP Renderer (`engine_assets.c`, `engine_gfx.c`):**
  - Loads and binds extracted character/armor/creature `.pmdl` meshes onto **Courier 6** and **Mojave NPCs** (with archetype + `world_assets.pmap` matching for Vault/Courier, Raiders/Powder Gangers, Securitrons, and Benny)
  - **24-Slot LRU EDRAM Cache** with hardware `sceGuClutMode` / `sceGuClutLoad` + trilinear mipmaps + **Mojave Directional Sun Lighting (`GU_LIGHT0`)** and textured building facades
- **Illustrated 4-Page Controls Guide PDF ([`docs/FNV_PSP_Controls_Guide.pdf`](docs/FNV_PSP_Controls_Guide.pdf)):**
  - Vector PSP-2000/3000 hardware diagram, 3-preset comparison table (*Peace Walker*, *Resistance*, *Classic TPS*), V.A.T.S./Pip-Boy/Dialogue/Barter/Level-Up reference, and annotated 480×272 HUD & Folder/ISO/CSO/ZSO install instructions — also accessible via the **"Controls Guide (PDF)"** button inside `FNV PSP Builder.app`
- **Multi-Format PSP Exporter & Built-In Converter (`FNV PSP Builder.app` + `psp_image_export.py`):**
  - Exports **Memory Stick Folder (`PSP/GAME/FNVPSP`)**, bootable **UMD `.ISO`**, **zlib `.CSO`**, and **LZ4 `.ZSO`** (preserving `MEMSIZE=1` & `DISC_ID FNVP00001`), plus a standalone Folder/ISO/CSO/ZSO converter
- **Act I Mojave Map (10 Zones + 4 Interiors), Storyline & Core FNV RPG:**
  - **Doc Mitchell's House** → **Goodsprings** (+ **Prospector Saloon**) → **Primm** (+ **Vikki & Vance Casino**) → **Novac** (**Dinky the T-Rex**) → **Boulder City** → **New Vegas Strip** (**Lucky 38** & **The Tops Casino**) + all 5 DLC zones
  - 5 multi-stage quests (*Ain't That a Kick in the Head*, *They Went That-a-Way*, *Ghost Town Gunfight*, *My Kind of Town*, *Boulder City Showdown*), 18+ iconic NPCs, 7 Factions, 8 Perks, Level-Up, Barter (*That Gun* / *Cowboy Repeater*), 6-limb CND/RAD, 2D Mojave tactical map, `pspaudio` stereo SFX, and UMD-safe Memory Stick saves (`ms0:/PSP/SAVEDATA/FNVPSP000/slot0.fnvsav`)
  - **Testing note:** Verified with Apple Silicon host unit tests (CLUT8/mipmap/non-diffuse verification, character `.pmdl` binding, Act I story, ISO/CSO/ZSO bit-exact round-trip), visual PDF page inspection, and `pspdev` cross-compilation (`psp-gcc 15.2.0`, zero warnings). **Not yet tested on physical PSP hardware, PPSSPP, or full retail Steam installs** — hardware/emulator testers are very welcome!

## Roadmap
- [ ] Real PSP-2000/3000 & PPSSPP hardware testing and 30 FPS cell profiling
- [ ] Skeletal mesh skinning (`NiSkinInstance` bone weights) for multi-bone character `.pmdl` meshes
- [ ] Act II factions & Hoover Dam / Lucky 38 (Mr. House, NCR, Caesar's Legion, Yes Man)
- [ ] Streamed MP3/AT3 Radio New Vegas & voice line playback via `pspaudio` ring buffer
- [ ] Full retail GECK quest/dialogue scripting bytecode VM (clean-room MIPS interpreter)

## Building from Source
Requirements on Apple Silicon macOS:
- Command Line Tools (`clang`, `swiftc`)
- [`pspdev`](https://github.com/pspdev/pspdev) installed at `~/pspdev` (to rebuild `EBOOT.PBP`)
- Optional: `brew install --cask steamcmd` and `brew install ffmpeg`

```bash
./scripts/build_app.sh      # Rebuilds fnv-pipeline, EBOOT.PBP, icons, Controls PDF & FNV PSP Builder.app
./scripts/export_release.sh # Builds & exports .app, .dmg, .zip, EBOOT.PBP, PDF & SHA256SUMS.txt
```

Note: Because `FNV PSP Builder.app` is ad-hoc signed (not notarized), right-click → **Open** on first launch if macOS Gatekeeper prompts.

## Legal
*Fallout: New Vegas* and related trademarks belong to ZeniMax Media / Bethesda Softworks / Obsidian Entertainment. PlayStation Portable (PSP) is a trademark of Sony Interactive Entertainment. This open-source project is unaffiliated with and not endorsed by any of these companies.
