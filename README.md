# Fallout: New Vegas PSP (`fnv-psp`)

> **⚠️ Work In Progress (`v0.17.0` Alpha)**
>
> **Thanks to everyone who's been taking a look at this project, as you can tell, it is very early days but I do intend to stick with this project. That said, the completed port will definitely take significant time, between AI token limitations and my own time being taken up by university, I don't think this project will be completed before March/April, at the earliest. But rest assured, I will stick with the project and go as far as I can with the hardware, hopefully some full implementation of the game, its story, world, DLC, etc.**
>
> This project is an **active work in progress** aiming to be **as close to a 1:1 port of *Fallout: New Vegas* + all 5 DLCs as possible on Sony PSP-2000/3000 hardware**. `v0.17.0` delivers a **comprehensive visual, animation, world-prop, interior, and UI fidelity overhaul** driven directly by frame-by-frame inspection of real running gameplay footage — replacing cyan-box Deathclaws with **articulated sculpted & textured Mojave Creature Rigs** (Deathclaws, Geckos, Radscorpions, X-42 Robo-Scorpions, Super Mutants/Nightkin, Feral Ghouls, Enclave ED-E Eyebot & Rex Cyberdog), fixing **cone-bodied NPCs** (mean-width & symmetric-shoulder chest validation), **arms-overhead/pelvis-sink firing poses** (anatomical `.kf` pose clamping), and **paddle weapons** (sleek VFPU wrist-seated firearms + star muzzle flash + glowing twin tracers), eliminating the **floating dark desert carpet border** (dedicated height-welded outer desert skirt + harmonized Mojave sand/wash palette + 3-layer jagged Spring Mountain/Red Rock skyline), replacing purple-plinth desert cars, blocky cliffs, flat red signs, thick poles, and wireframe scaffolds with **authentic Mojave props** (`style 21` rusted Corvega wrecks, multi-tier sandstone outcrops, twin-post highway billboards, cemetery wooden crosses & headstones, slender timber utility poles, Joshua trees & corrugated steel industrial buildings), detailing **Doc Mitchell's House** (partition archway, baseboards/molding, wall art, IV stand, 1950s kitchen & clean doors), and upgrading the **Title Screen** (live 3D Mojave Sunset + glowing Strip skyline + NCR Veteran Ranger), **Opening Cutscene** (panoramic starlit Mojave vista), **FNV Dialogue Camera Face-Zoom**, and **zero-overlap word-wrapped HUD**!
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
- **Cross-Hardware FNV Port Research (`v0.16.0`):** [`RealComradeGrigory/fnv_decomp_psvita_port`](https://github.com/RealComradeGrigory/fnv_decomp_psvita_port) (PS Vita NIF/ESM/culling/LOD breakthroughs), [`CypherNoodle/FNV-NX`](https://github.com/CypherNoodle/FNV-NX) (Switch runtime config & telemetry), [`ttom795/Fallout_Android`](https://github.com/ttom795/Fallout_Android) (Android ARM64), [`arjuk95-dot/FNV-iOS-Shim`](https://github.com/arjuk95-dot/FNV-iOS-Shim) (iOS Metal), [`thetheoryofR/Fallout-NV-MacOS`](https://github.com/thetheoryofR/Fallout-NV-MacOS) (Apple Silicon Metal), [`LootJunkieAzza/NVForever`](https://github.com/LootJunkieAzza/NVForever) (Rust FNV engine), and [`phase-1ne/mojave-ci`](https://github.com/phase-1ne/mojave-ci) (parity verification)

---

## Project Decisions
- **Desktop Builders:** **Apple Silicon macOS** (`FNV PSP Builder.app` / `.dmg`), **Windows x64** (`FNV-PSP-Builder.exe` + `fnv-pipeline.exe`), and **Linux x64** (`FNV-PSP-Builder.sh` + native `fnv-pipeline`) — prebuilt packages in [GitHub Releases](../../releases)
- **Engine Architecture:** Hybrid — `fnv_decomp`-compatible game-logic ABI bridge + new PSP GU renderer (`disc0:/` UMD and `ms0:/` Memory Stick compatible)
- **Release Scope:** Base game (`22380`) + all 5 major DLCs (`DeadMoney` `72730`, `HonestHearts` `72740`, `OldWorldBlues` `72750`, `LonesomeRoad` `72760`, `GunRunnersArsenal` `72840`) + optional pre-order packs
- **Controls:** Strictly **Third-Person Only** (no first-person mode, no ADS zoom), **R-Trigger = Fire**, **L-Trigger = V.A.T.S.**, Analog Nub = Move — full illustrated guide in [`docs/FNV_PSP_Controls_Guide.pdf`](docs/FNV_PSP_Controls_Guide.pdf)

## What's New & Working (`v0.17.0`)
- **Live-Gameplay Forensic Visual, Rigging & Combat Overhaul (`engine_gfx.c`, `engine_assets.c`, `engine_anim.c`, `engine_world.c`, `pipeline_main.c`):**
  - **Articulated Mojave Creatures & Companions:** Dedicated sculpted & textured rigs for **Deathclaws** (horned skull, hunched spine, sweeping tail, triple slashing claws), **Geckos** (neck frill, scales, tail), **Radscorpions / Bark Scorpions / X-42 Robo-Scorpion** (6 animated legs, twin pincers, arched stinger tail), **Super Mutants / Nightkin**, **Feral Ghouls / Glowing Ones**, **ED-E Eyebot** & **Rex Cyberdog** — completely eliminating cyan-box creatures!
  - **Zero Cone NPCs, Upright Firing & Wrist-Seated Weapons:** Replaced fragile `chx_max-chx_min` check with mean-width + symmetric-shoulder chest validation (fixes Ringo & Chomps Lewis cone bodies) + upgraded garment texturing across all Mojave factions; added finite anatomical pose clamping to `anim_sample_clip()` & crisp procedural firing/melee stances (fixes arms-overhead `\o/` & pelvis-sink bug); locked sleek detailed firearms + crossed-plane star muzzle flash bloom + glowing twin bullet/laser tracers directly to the VFPU-deformed right wrist!
- **Seamless Mojave Desert Terrain, Authentic Landmarks & Cozy Doc Mitchell's House (`engine_gfx.c`, `engine_world.c`):**
  - **Zero Desert Carpet Seam:** Added a dedicated non-starving outer desert skirt buffer (`step_s = 27.5m` matching `44×44` `TCACHE` width exactly) evaluating real `world_terrain_height()` at every corner, smoothly fading scrub wash to sand on the outer ring, harmonizing sand/dirt luminance, and adding 3 jagged layered Spring Mountain / Red Rock skyline ranges.
  - **Authentic Desert & Town Props:** New `style 21` **Rusted Desert Corvega** directly on the sand (zero purple casino carpet plinths!), multi-tier sculpted **sandstone outcrops & quarry cliffs** (`draw_rock_formation`), raised twin-post **highway billboards & Sloan hazard signs** (`draw_highway_sign`), weathered **cemetery wooden crosses & headstones**, slender Mojave **timber utility poles** with crossarms & ceramic insulators (`draw_power_pylon`), gnarled **Joshua trees**, and corrugated steel **industrial buildings** (`draw_industrial_building`).
  - **Cozy Doc Mitchell's House & Interiors:** Removed floating yellow cubes above doors, added baseboards/chair-rail molding, interior partition archway separating Doc's exam alcove from the living area, Mojave wall art, IV stand + first-aid cabinet (`style 22`), 1950s kitchen counter & stove (`style 23`), and keyword-matched interior furniture binding!
- **Authentic Title Screen, Panoramic Intro, FNV Dialogue Camera & Zero-Overlap HUD (`engine_gfx.c`, `engine_world.c`, `engine_dialogue.c`, `engine_ui.c`):**
  - **Live 3D Mojave Sunset Title Screen:** Sweeping desert highway, glowing distant Lucky 38 & New Vegas Strip neon skyline, sunset mountain range, and silhouetted **NCR Veteran Ranger** with glowing crimson visor lenses behind a clean Fallout: New Vegas menu (`CONTINUE` / `NEW GAME`).
  - **Panoramic Intro Cutscene & FNV Dialogue Face-Zoom:** Rebuilt Scene 1 into a starlit Mojave vista with distant glowing Strip skyline & Joshua trees; added smooth **FNV close-up dialogue camera** aimed directly at the NPC speaker's face!
  - **Zero-Overlap HUD & Word-Wrapped Subtitles:** Hides gameplay HP/AP/crosshair during Dialogue/Pip-Boy/menus, word-wraps subtitles cleanly across 3 full lines (`180 chars/s` fast reveal, zero mid-word splits!), dynamically right-aligns `[DISGUISED: ...]` badges, and strictly prevents top-left/top-center HUD collisions!
- **Previous Milestones (`v0.11–v0.16.0`):**
  - Cross-hardware FNV port breakthroughs (`NiAlphaProperty` cutouts, NIF `NaN` sanitization, UV/normal decimation, ESM `GRUP` + Gamebryo Z-up `REFR`, Rust 6-plane AABB + `detailGroup` culler, `fnv_psp.cfg`, spike profiler), 3D Weather, Act III Hoover Dam (4 endings + 6-slide Slideshow), all 5 playable DLCs + GRA (32 quests), Save v8, 256-slot pinned VRAM/RAM pool, 2.4km 32-hub Mojave, 24h Day/Night + Wait, 8 Companions + Wheel, Casinos + Caravan, 333 MHz ME Radio (4 stations) & VFPU LBS skinning.

## Refined 1:1 Port Roadmap (`v0.17.0` → `v1.0.0`)
See [`docs/ROADMAP.md`](docs/ROADMAP.md) for the complete 1:1 retail *Fallout: New Vegas* parity scorecard & engineering audit:
- [x] **`v0.11`** — Audited `no_std` Rust PSP MIPS2 core (`psp_rust_core`), vast open-world Mojave streaming, Skyline LODs, Graphics Presets, Perf Monitor & Ammo Subtypes (`STD/HP/AP/OC/MC`)
- [x] **`v0.12`** — `NiNode` transform baking, distinct NPC outfits, gabled Mojave buildings/cacti/landmarks, 12-Quest Multi-Objective Branching System, ESM `LAND` (`mojave_land.plnd`), `.bik` MP4 transcoding & streamed Radio
- [x] **`v0.13`** — Permanent 3-Layer below-foot player shard fix; Doc Mitchell 3-page CharGen; Lockpicking & RobCo Terminal Hacking; Campfire/Workbench/Reloading crafting; 3-Slot Weapon Mods; Thrown Explosives & Melee/Unarmed V.A.T.S.; Crime/Karma/Pickpocketing & Faction Disguises; Save v5
- [x] **`v0.13.5`** — Zero-FPS-Drop PSP 333 MHz Media Engine Audio/Video (`sceMp3`/`sceMpeg`), Allegrex VFPU `NiSkinInstance` 2-bone LBS skinning, wrist-locked Pip-Boy, `.kf`/`.panm` state machine & live 4-layer `mojave_land.plnd` terrain
- [x] **`v0.14.0`** — Rigging/sizing/lossless retail NIFs & fixed native 44.1 kHz stereo retail Radio MP3s (4 stations); all 8 Companions + 8-Slice Companion Wheel; playable Blackjack/Roulette/Slots + 3-Lane Caravan; 26 total quests incl. Vaults 3/11/19/22/34; Save v6
- [x] **`v0.15.0`** — Pinned 256-Slot VRAM/RAM Texture Pool, Visual/Model Overhaul, 2.4km 32-Hub Mojave, 24h Day/Night + Wait + Flashlight, RAM/AutoSave World Memory (Save v7), Overhauled 3rd-Person Camera & Atmospheric Fog
- [x] **`v0.16.0`** — Cross-Hardware FNV Port Architecture (`NiAlphaProperty`, NIF `NaN`/UV-Normal LOD, ESM `GRUP`/Z-up `REFR`, Rust 6-Plane AABB + `detailGroup` Culler, `fnv_psp.cfg`, Spike Profiler), 3D Weather, Hardcore `SLP`/`HoT`, Act III Hoover Dam (4 Endings + 6-Slide Slideshow), All 5 Playable DLCs + GRA (32 Quests) & Save v8
- [x] **`v0.17.0`** — **Gameplay Fidelity, Articulated Creature Rigs, Seamless Mojave Terrain, Authentic Desert/Town/Interior Props, Live 3D Sunset Title + NCR Ranger, FNV Dialogue Camera & Zero-Overlap Word-Wrapped HUD Overhaul**
- [ ] **`v0.18.0`** — **1:1 Full World (~187 Locations), `XTEL` Interiors, Swimming, Radiant AI & FaceGen:** Stream all ~187 Mojave exterior cells & hundreds of enterable `XTEL` interiors from `FalloutNV.esm`, Swimming & Radiant AI schedules, retail FaceGen NPC faces + `.lip` lip-sync, ~120+ weapons, ~88 perks & Clinic Implants
- [ ] **`v0.19.0`** — **1:1 Full Multi-Cell DLC Sub-Worlds, Companion Inventory & Exact Voice Mapping:** Full multi-cell Sierra Madre/Zion/Big MT/Divide streaming, companion inventory sharing, Mysterious Broadcast & per-INFO FormID voice mapping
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
