# Fallout: New Vegas PSP (`fnv-psp`)

> **⚠️ Work In Progress (`v0.18.0` Alpha)**
>
> **Thanks to everyone who's been taking a look at this project, as you can tell, it is very early days but I do intend to stick with this project. That said, the completed port will definitely take significant time, between AI token limitations and my own time being taken up by university, I don't think this project will be completed before March/April, at the earliest. But rest assured, I will stick with the project and go as far as I can with the hardware, hopefully some full implementation of the game, its story, world, DLC, etc.**
>
> This project is an **active work in progress** aiming to be **as close to a 1:1 port of *Fallout: New Vegas* + all 5 DLCs as possible on Sony PSP-2000/3000 hardware**. `v0.18.0` delivers a **Complete Retail Base Game + All 5 DLC Visual & Immersion Overhaul** directly referenced against full retail Base + DLC gameplay — rebuilding **all 4 Story DLC worldspaces** with authentic architecture, landmarks, props, skies, and character rigs (**Dead Money** Spanish terracotta Villa colonnade, courtyard fountain, bell tower, looming crimson Casino spire, Bomb Collar Speaker `style 24`, 37 Gold Bars pedestal `style 25` & Ghost People Hazmat rigs; **Honest Hearts** Navajo red canyon cliffs, shimmering turquoise Virgin River + wooden Sorrows Footbridge, lush Zion Pines, Sorrows teepees & bandaged Joshua Graham SLCPD SWAT rig; **Old World Blues** starlit cobalt dome sky, Geodesic Think Tank Dome, crackling Tesla Coil Pylons `style 26`, 1950s atomic mainframes `style 27` & the hovering **Think Tank brain-in-biogel-jar trio** Dr. Klein/Dr. 0/Dr. Dala with 3 articulated cyan CRT eye/mouth monitor arms; **Lonesome Road** bruised crimson ash sky, corrugated Hopeville Silo w/ cyan strip lights, Collapsed I-15 Overpass w/ rebar, half-buried ICBM Warhead `style 28` & Ulysses in his Old World Flag Duster), upgrading **Base Game landmarks & water** (Art-Deco Strip Casinos + Palms, fluted Hoover Dam Crest + Winged Figures + Lake Mead, Dinky open toothy sniper jaw, shimmering water at Goodsprings Source/Lake Mead/Colorado River, Doc Mitchell window sunbeams, wall clock, Snellen eye chart, `Radiation King` radio `style 29` & red `FIRE HOSE` cabinet `style 30`), adding **4 iconic DLC Armors (12 total, 100% Save v8 compatible)** & **5 distinct 3D DLC Weapons**, plus retail **crimson `[STEAL]` prompt/reticle + `WG/VAL` readout**, top-right Dialogue NPC speaker plate, and RobCo Pip-Boy `MODEL 3000` bezel!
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

## What's New & Working (`v0.18.0`)
- **Complete Visual Overhaul of All 4 Story DLCs (`engine_gfx.c`, `engine_world.c`, `engine_assets.c`, `engine_dialogue.c`):**
  - **Dead Money (*Sierra Madre*):** Authentic Spanish Mediterranean terracotta-stucco Villa Arcade colonnade w/ wrought-iron balconies, tiered Villa Courtyard Fountain, crumbling Bell Tower w/ bronze bell & looming crimson **Sierra Madre Casino** spire; dedicated wall-mounted **Bomb Collar Radio Speaker** (`style 24`, pulsing red LED) & **37 Gold Bullion Bars** vault pedestal (`style 25`); hunched **Ghost People** in Hazmat suits w/ glowing emerald goggles & Cosmic Knife Spears + tuxedo **Dean Domino**!
  - **Honest Hearts (*Zion Canyon*):** Towering stratified Navajo red sandstone canyon walls, shimmering turquoise **Virgin River** (`style 31`), rustic wooden **Sorrows Footbridge** (`style 32`), lush green **Zion Pines**, **Sorrows Teepee Camp** w/ campfire, and **Joshua Graham ("The Burned Man")** with layered white linen head bandages, SLCPD tactical vest, rolled white sleeves & engraved `.45 Auto`!
  - **Old World Blues (*Big MT*):** Starlit cobalt-indigo Big MT sky, futuristic silver-white **Geodesic Think Tank Dome** w/ glowing Saturnite ring & radar dishes, crackling copper **Nikola Tesla Coil Pylons** (`style 26`), 1950s **Atomic Mainframe** banks (`style 27`) w/ tape reels & cyan oscilloscopes, and the hovering **Think Tank Brain-in-Biogel-Jar Trio** (**Dr. Klein** cobalt, **Dr. 0** violet, **Dr. Dala** lime-green) with 3 articulated cyan CRT eye/mouth monitor arms!
  - **Lonesome Road (*The Divide*):** Bruised crimson-charcoal ash sky & scorched Divide terrain, corrugated steel **Hopeville Missile Silo** w/ cool cyan/green floor-edge strip lighting, **Collapsed I-15 Overpass** w/ sheared concrete piers & jutting steel rebar, half-buried glowing **ICBM Nuclear Warhead** (`style 28`), and **Ulysses** in his sleeveless Old World Flag Duster, respirator, dreadlocks & Old Glory flagstaff!
- **Base Game Iconic Landmarks, Water Planes, DLC Gear & Retail HUD Polish (`engine_gfx.c`, `engine_ui.c`, `engine_quest.c`, `engine_logic_bridge.c`):**
  - **Base Game Landmarks & Water:** Dedicated Art-Deco **New Vegas Strip Casinos** (*The Tops*, *Gomorrah*, *Vikki & Vance* w/ porte-cochères, vertical animated neon pylons & Strip Palms), fluted Art-Deco **Hoover Dam Crest** w/ bronze Winged Figures of the Republic & **Lake Mead**, **Dinky the T-Rex** open snarling toothy sniper jaw, shimmering animated **water planes** (Goodsprings Source, Virgin River, Lake Mead, Colorado River), plus **Doc Mitchell's House** slatted-window daylight sunbeams, wall clock, Snellen eye chart, `Radiation King` radio (`style 29`), red `FIRE HOSE` wall cabinet (`style 30`) & overhead stage light trusses!
  - **4 Iconic DLC Armors (12 Total) & 5 Signature 3D DLC Weapons:** Unlocks *Assassin Suit (DM)*, *Joshua Graham's Armor*, *Stealth Suit Mk II* & *Ulysses' Duster* (100% Save v8 compatible!) + dedicated 3D models for *Holorifle*, *LAER*, *Red Glare*, *A Light Shining in Darkness `.45`* & *Cosmic Knife Spear / Old Glory*.
  - **Authentic Retail HUD Polish:** Crimson `[STEAL]` / `PICKPOCKET` interact banner & crosshair + `WG / VAL / KARMA` readout, top-right framed amber NPC speaker badge during Dialogue, and RobCo Pip-Boy `MODEL 3000` bezel engraving!
- **Previous Milestones (`v0.11–v0.17.0`):**
  - Articulated Mojave Creature Rigs, seamless height-welded desert terrain, 3D Mojave Sunset Title + NCR Veteran Ranger, FNV Dialogue face-zoom, cross-hardware FNV port tech (`NiAlphaProperty`, Rust 6-plane AABB + `detailGroup` culler, `fnv_psp.cfg`), 3D Weather, Act III Hoover Dam (4 endings + 6-slide Slideshow), 32 quests, 8 Companions, Casinos/Caravan, 333 MHz ME Radio & Save v8.

## Refined 1:1 Port Roadmap (`v0.18.0` → `v1.0.0`)
See [`docs/ROADMAP.md`](docs/ROADMAP.md) for the complete 1:1 retail *Fallout: New Vegas* parity scorecard & engineering audit:
- [x] **`v0.11`** — Audited `no_std` Rust PSP MIPS2 core (`psp_rust_core`), vast open-world Mojave streaming, Skyline LODs, Graphics Presets, Perf Monitor & Ammo Subtypes (`STD/HP/AP/OC/MC`)
- [x] **`v0.12`** — `NiNode` transform baking, distinct NPC outfits, gabled Mojave buildings/cacti/landmarks, 12-Quest Multi-Objective Branching System, ESM `LAND` (`mojave_land.plnd`), `.bik` MP4 transcoding & streamed Radio
- [x] **`v0.13`** — Permanent 3-Layer below-foot player shard fix; Doc Mitchell 3-page CharGen; Lockpicking & RobCo Terminal Hacking; Campfire/Workbench/Reloading crafting; 3-Slot Weapon Mods; Thrown Explosives & Melee/Unarmed V.A.T.S.; Crime/Karma/Pickpocketing & Faction Disguises; Save v5
- [x] **`v0.13.5`** — Zero-FPS-Drop PSP 333 MHz Media Engine Audio/Video (`sceMp3`/`sceMpeg`), Allegrex VFPU `NiSkinInstance` 2-bone LBS skinning, wrist-locked Pip-Boy, `.kf`/`.panm` state machine & live 4-layer `mojave_land.plnd` terrain
- [x] **`v0.14.0`** — Rigging/sizing/lossless retail NIFs & fixed native 44.1 kHz stereo retail Radio MP3s (4 stations); all 8 Companions + 8-Slice Companion Wheel; playable Blackjack/Roulette/Slots + 3-Lane Caravan; 26 total quests incl. Vaults 3/11/19/22/34; Save v6
- [x] **`v0.15.0`** — Pinned 256-Slot VRAM/RAM Texture Pool, Visual/Model Overhaul, 2.4km 32-Hub Mojave, 24h Day/Night + Wait + Flashlight, RAM/AutoSave World Memory (Save v7), Overhauled 3rd-Person Camera & Atmospheric Fog
- [x] **`v0.16.0`** — Cross-Hardware FNV Port Architecture (`NiAlphaProperty`, NIF `NaN`/UV-Normal LOD, ESM `GRUP`/Z-up `REFR`, Rust 6-Plane AABB + `detailGroup` Culler, `fnv_psp.cfg`, Spike Profiler), 3D Weather, Hardcore `SLP`/`HoT`, Act III Hoover Dam (4 Endings + 6-Slide Slideshow), All 5 Playable DLCs + GRA (32 Quests) & Save v8
- [x] **`v0.17.0`** — **Gameplay Fidelity, Articulated Creature Rigs, Seamless Mojave Terrain, Authentic Desert/Town/Interior Props, Live 3D Sunset Title + NCR Ranger, FNV Dialogue Camera & Zero-Overlap Word-Wrapped HUD Overhaul**
- [x] **`v0.18.0`** — **Complete Retail Base Game + All 5 DLC Visual & Immersion Overhaul:** Dedicated Strip Casinos/Hoover Dam/Water Planes/Doc Mitchell props + all 4 Story DLCs visually rebuilt (Sierra Madre Villa/Ghost People, Zion Virgin River/Joshua Graham, Big MT Think Tank Dome & Floating Brain-Jar Trio, Divide Hopeville Silo/Overpass/Warhead/Ulysses) + 4 DLC Armors (12 total), 5 DLC 3D Weapons & Retail `[STEAL]`/Speaker/Pip-Boy HUD Polish
- [ ] **`v0.19.0`** — **1:1 Full World (~187 Locations), `XTEL` Interiors, Swimming, Radiant AI & FaceGen:** Stream all ~187 Mojave exterior cells & hundreds of enterable `XTEL` interiors from `FalloutNV.esm`, Swimming & Radiant AI schedules, retail FaceGen NPC faces + `.lip` lip-sync, ~120+ weapons, ~88 perks & Clinic Implants
- [ ] **`v0.20.0`** — **1:1 Full Multi-Cell DLC Sub-Worlds, Companion Inventory & Exact Voice Mapping:** Full multi-cell Sierra Madre/Zion/Big MT/Divide streaming, companion inventory sharing, Mysterious Broadcast & per-INFO FormID voice mapping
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
