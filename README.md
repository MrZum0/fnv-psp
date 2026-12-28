# Fallout: New Vegas PSP (`fnv-psp`)

> **⚠️ Work In Progress (`v0.15.0` Alpha)**
> 
> **Thanks to everyone who's been taking a look at this project, as you can tell, it is very early days but I do intend to stick with this project. That said, the completed port will definitely take significant time, between AI token limitations and my own time being taken up by university, I don't think this project will be completed before March/April, at the earliest. But rest assured, I will stick with the project and go as far as I can with the hardware, hopefully some full implementation of the game, its story, world, DLC, etc.**
> 
> This project is an **active work in progress** aiming to be **as close to a 1:1 port of *Fallout: New Vegas* + all 5 DLCs as possible on Sony PSP-2000/3000 hardware**. `v0.15.0` delivers a major visual & open-world leap: **256-slot pinned EDRAM + 64 MB Main RAM texture pooling** (permanently fixing VRAM slot overwrites that caused black/maroon roads, Pepsi boulders & missing textures!), **strict western texture & model filters** (no Vault green panels in Doc Mitchell's House, no cabinet doors on Goodsprings Saloon, no beige cone NPCs, no opaque cabbage shrubs, and forward-aligned firearms) + **full surface texturing**, an expanded **`2,400m × 2,400m` 32-hub Mojave Wasteland** (+Goodsprings Cemetery, Primm Pass, Gibson Scrap Yard & 188 Trading Post), a **24-hour Mojave Day/Night cycle + Wait Menu + Pip-Boy Flashlight**, **RAM + Save v7 Persistent World State Memory** (dead enemies with 72h generic respawn vs permanent named bosses, looted crates & unlocked safes/terminals), an **overhauled over-the-shoulder 3rd-person camera** (360° walk facing, aim-lock on fire & raycast wall pull-in), and **less-subtle atmospheric Mojave fog**!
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

## What's New & Working (`v0.15.0`)
- **Fixed Texture Corruption, Missing Textures & Model Fidelity (`engine_gfx.c`, `engine_assets.c`, `pipeline_main.c`):**
  - **256-Slot Pinned EDRAM + Main-RAM Texture Pool (`MEMSIZE=1`):** Pins all 17 core world/road/rock/interior/NPC textures permanently in EDRAM, expands path tags to 96 chars, and overflows retail `.pmdl` textures into 16-byte-aligned 64 MB Main RAM — zero LRU evictions, zero corrupted roads/boulders, zero missing textures!
  - **Clean Western Surfaces, Strict Cone/Flora/Weapon Filters & Full Surface Texturing:** Rejects Vault/dungeon/cabinet textures from western buildings/interiors, rejects tapered cone NPC dresses via upper-chest width verification (`chest_x`), rejects opaque alpha-card bushes & ammo-box weapon matches, auto-aligns gun barrels forward (`-Z`), and textures porches, railings, trims, shutters, water towers, crates & horizon mega-landmarks!
- **Expanded `2,400m × 2,400m` Open-World Mojave (32 Hubs, 35 Highway Corridors):**
  - Scaled the continuous Mojave ~1.7× with 4 new iconic stops (**Goodsprings Cemetery**, **Primm Pass**, **Gibson Scrap Yard**, **188 Trading Post**) and `920m` Horizon Skyline LODs.
- **24-Hour Day/Night Cycle, Wait Menu & Pip-Boy Flashlight (`engine_world.c`, `engine_gfx.c`, `engine_ui.c`):**
  - Dynamic 6-phase 24-hour Mojave sky, rising/setting sun, moon, 24 twinkling desert stars, glowing night windows, dynamic `sceGuLight` + **Pip-Boy Wrist Light (`GU_LIGHT1`)**, live `DAY D HH:MM AM/PM` HUD clock, and **1–24h Wait Menu** (hostile check, HP/AP/Hardcore tick, AutoSave).
- **Persistent World State Memory across RAM & AutoSaves (Save v7):**
  - Deterministic FNV-1a `WorldMemory` remembers slain enemies (permanent named bosses vs authentic 72h generic cell respawn), looted crates & unlocked safes/terminals across cell streaming, interior transitions, and Save v7 checkpoints.
- **Overhauled Over-the-Shoulder Third-Person Camera & Tighter Atmospheric Fog:**
  - Modern right-shoulder framing (`3.65m` ext / `2.85m` int), dynamic fire zoom, 360° exploration walk facing vs instant aim-lock on fire/crouch/V.A.T.S., raycast wall & prop collision pull-in, spring damping, and less-subtle Mojave fog (`LOW 20–56m`, `BALANCED 28–82m`, `HIGH 40–115m`, `HORIZON 56–158m`).
- **Previous Milestones (`v0.11–v0.14.0`):**
  - All 8 Companions + 8-Slice PSP Companion Wheel, playable Blackjack/Roulette/Slots + 3-Lane Caravan, 26 Quests incl. Vaults 3/11/19/22/34, lossless retail NIF pass-through & native 44.1 kHz stereo retail Radio MP3 fast-copy on PSP 333 MHz Media Engine (`sceMp3`/`sceMpeg`), Allegrex VFPU 2-bone LBS skinning, 4-layer `mojave_land.plnd` terrain, Doc Mitchell CharGen, Lockpicking, Hacking, Crafting, Weapon Mods, Explosives/Melee V.A.T.S., Crime/Karma/Disguises & audited `no_std` Rust MIPS2 core.

## Refined 1:1 Port Roadmap (`v0.15.0` → `v1.0.0`)
See [`docs/ROADMAP.md`](docs/ROADMAP.md) for the complete 1:1 retail *Fallout: New Vegas* parity scorecard & engineering audit:
- [x] **`v0.11`** — Audited `no_std` Rust PSP MIPS2 core (`psp_rust_core`), vast open-world Mojave streaming, Skyline LODs, Graphics Presets, Perf Monitor & Ammo Subtypes (`STD/HP/AP/OC/MC`)
- [x] **`v0.12`** — `NiNode` transform baking, distinct NPC outfits, gabled Mojave buildings/cacti/landmarks, 12-Quest Multi-Objective Branching System, ESM `LAND` (`mojave_land.plnd`), `.bik` MP4 transcoding & streamed Radio
- [x] **`v0.13`** — Permanent 3-Layer below-foot player shard fix; Doc Mitchell 3-page CharGen; Lockpicking & RobCo Terminal Hacking; Campfire/Workbench/Reloading crafting; 3-Slot Weapon Mods; Thrown Explosives & Melee/Unarmed V.A.T.S.; Crime/Karma/Pickpocketing & Faction Disguises; Save v5
- [x] **`v0.13.5`** — Zero-FPS-Drop PSP 333 MHz Media Engine Audio/Video (`sceMp3`/`sceMpeg`), Allegrex VFPU `NiSkinInstance` 2-bone LBS skinning, wrist-locked Pip-Boy, `.kf`/`.panm` state machine & live 4-layer `mojave_land.plnd` terrain
- [x] **`v0.14.0`** — Rigging/sizing/lossless retail NIFs & fixed native 44.1 kHz stereo retail Radio MP3s (4 stations); all 8 Companions + 8-Slice Companion Wheel; playable Blackjack/Roulette/Slots + 3-Lane Caravan; 26 total quests incl. Vaults 3/11/19/22/34; Save v6
- [x] **`v0.15.0`** — **Pinned 256-Slot VRAM/RAM Texture Pool, Visual/Model Overhaul, 2.4km 32-Hub Mojave, 24h Day/Night + Wait + Flashlight, RAM/AutoSave World Memory (Save v7), Overhauled 3rd-Person Camera & Atmospheric Fog**
- [ ] **`v0.15.5`** — **1:1 Living Mojave Weather, Act II–III Story & 4 Faction Endings:** Weather (dust storms/rain), Swimming, Radiant AI schedules; full NCR/Legion/House/Yes Man alliances; *Second Battle of Hoover Dam* (4 endings) + dynamic Ending Slideshow; full Hardcore `SLP`/weighted ammo/Stimpak HoT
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
