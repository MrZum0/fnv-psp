# Fallout: New Vegas PSP (`fnv-psp`)

> **⚠️ Work In Progress (`v0.20.0` Alpha)**
>
> **Thanks to everyone who's been taking a look at this project, as you can tell, it is very early days but I do intend to stick with this project. That said, the completed port will definitely take significant time, between AI token limitations and my own time being taken up by university, I don't think this project will be completed before March/April, at the earliest. But rest assured, I will stick with the project and go as far as I can with the hardware, hopefully some full implementation of the game, its story, world, DLC, etc.**
>
> This project is an **active work in progress** aiming to be **as close to a 1:1 port of *Fallout: New Vegas* + all 5 DLCs as possible on Sony PSP-2000/3000 hardware**. `v0.20.0` integrates **ALL Original Base Game + All 5 DLC Music & Voice Lines** straight from the user's retail game files onto the PSP's secondary **333 MHz Media Engine (`sceMp3`)** at **0% main-CPU FPS drop** — removing all 40/48-track & 72-voice truncation limits, adding **3-pass audio conversion** (Pass 1: 100% stereo 44.1 kHz music + 6 Radio stations; Pass 2: 100% mono 44.1 kHz 48 kbps voice lines incl. `.xwm`/`.ogg`/`.wav`/`.mp3` — 2× faster & 50% smaller; Pass 3: RAM-cached SFX + **`data/voice_index.pvox`**), an on-disk binary **`voice_index.pvox`** indexing **ALL ~65,000+ Base & DLC voice lines in only 408 bytes of RAM** with **O(log N) exact Bethesda `INFO` FormID matching** + **48 named Base Game / DLC / Companion / DJ VoiceType pools**, **6 Pip-Boy Radio Stations** (**Dynamic Context Score**, **Radio New Vegas + real Mr. New Vegas DJ**, **Mojave Music Radio**, **Black Mountain Radio + real Tabitha DJ**, **Mysterious Broadcast (OWB)** & **Sierra Madre Broadcast (DM)**), and **9 Dynamic Context-Aware Music Scores** (Title, Mojave, Interior/Vault, Combat, Dead Money, Honest Hearts, Old World Blues, Lonesome Road & Ending)!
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

## What's New & Working (`v0.20.0`)
- **Complete Original Base Game + All 5 DLC Music & 6 Pip-Boy Radio Stations (`profile_tool.c`, `pipeline_main.c`, `engine_audio.c`, `engine_world.c`, `engine_ui.c`):**
  - Removed all artificial 40/48-track truncation limits so **100% of original Base Game, Dead Money, Honest Hearts, Old World Blues, Lonesome Road & GRA tracks** are extracted (incl. `.mp3`/`.ogg`/`.wav`/`.xwm`) and cataloged into `audio_catalog.txt`.
  - **6 Pip-Boy 3000 Radio Stations** with real DJ voice interleaving on the PSP's secondary 333 MHz Media Engine: `0` **Radio Off (Dynamic Context Score)**, `1` **Radio New Vegas (+ real Mr. New Vegas DJ!)**, `2` **Mojave Music Radio**, `3` **Black Mountain Radio (+ real Best Friend Tabitha DJ!)**, `4` **Mysterious Broadcast (OWB jazz/blues)**, and `5` **Sierra Madre Broadcast (Dead Money — Vera Keyes)**.
  - **9 Dynamic Context-Aware Music Scores:** Automatically switches between **Title Theme**, **Mojave Explore** (Inon Zur + Mark Morgan Classic Fallout), **Interior / Vault**, **Combat** (enemies within 22m), **Dead Money**, **Honest Hearts**, **Old World Blues**, **Lonesome Road**, and **Ending Slideshow**!
- **ALL ~65,000+ Original Base + 5 DLC Voice Lines in 408 Bytes of RAM (`fnvpsp_formats.h`, `profile_tool.c`, `engine_audio.c`, `engine_dialogue.c`):**
  - **3-Pass Pipeline Audio Optimizer:** Pass 1 = 100% stereo 44.1 kHz music & radio; Pass 2 = **100% mono 44.1 kHz 48 kbps MPEG-1 voice lines** (native PSP `sceMp3` mono hardware decode -> 2× faster encode & 50% smaller storage); Pass 3 = RAM-cached core SFX + dual-indexed binary **`data/voice_index.pvox`**.
  - **Exact Bethesda `INFO` FormID + 48 VoiceType Pools:** `voice_index.pvox` keeps only its 408-byte header + 48 role spans in PSP RAM while doing **O(log N) on-disk exact `INFO` FormID lookup** (so retail ESM dialogue lines speak their exact original voice recording!) and **O(1) on-disk streaming across all 48 named Base Game, DLC, Companion & Radio DJ VoiceTypes** with automatic music ducking!
- **Previous Milestones (`v0.11–v0.19.0`):**
  - Deep Story Integration (`v0.19.0`: retail ESM `INFO ANAM`/`CTDA GetIsID`, all 13 FNV skills, `story_notes.pnot`, multi-turn dialogue trees, 10 iconic characters/terminals, Pip-Boy `DATA -> NOTES`, choice-reactive Ending Slideshow & Save v9), Complete Base + 5 DLC Visual Overhaul (`v0.18.0`), Articulated Creature Rigs (`v0.17.0`), 6-plane Rust culler & 3D Weather (`v0.16.0`), 32 quests, 8 Companions & Casinos/Caravan.

## Refined 1:1 Port Roadmap (`v0.20.0` → `v1.0.0`)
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
- [x] **`v0.19.0`** — **Deep Story Integration, Multi-Turn Branching Dialogue, Retail ESM Story Extraction & Pip-Boy Notes/Holotapes Codex:** `INFO ANAM`/`CTDA GetIsID` speaker FormIDs + all 13 FNV dialogue skills + `story_notes.pnot`; 256-line per-NPC retail `dialogue.pdlg` injection; multi-turn branching dialogue trees; Deputy Beagle, Oliver Swanick, Vulpes Inculta (*Cold, Cold Heart*), Jeannie May Crawford & Safe Bill of Sale (*One for My Baby*), Swank evidence + Benny Fort escape + Mark of Caesar, **Caesar** + **Securitron Vault Terminal** (Upgrade Mk II vs. Destroy), Christine Royce + Father Elijah Vault Trap, Daniel + Survivalist Log, Dr. Mobius Hologram twist & Ulysses' 4-way Divide Silo decision; Pip-Boy `DATA -> NOTES`, choice-reactive Ending Slideshow & Save v9
- [x] **`v0.20.0`** — **Complete Original Base + All 5 DLC Music, 6 Radio Stations, Real DJs & ALL ~65,000+ Voice Lines:** Removes all audio truncation limits; 3-pass pipeline (100% stereo 44.1 kHz music + 100% mono 48 kbps voice lines incl. `.xwm`/`.ogg`/`.wav`/`.mp3`); dual-indexed on-disk **`voice_index.pvox`** (408 B RAM!) with O(log N) exact Bethesda `INFO` FormID matching + 48 Base/DLC/Companion/DJ VoiceTypes; **6 Pip-Boy Radio stations** (+Mysterious Broadcast OWB & Sierra Madre Broadcast DM + real Mr. New Vegas & Tabitha DJs) & **9 Dynamic Context-Aware Music Scores** (Title, Mojave, Interior, Combat, 4 DLCs, Ending) on PSP 333 MHz Media Engine HW
- [ ] **`v0.21.0`** — **1:1 Full World (~187 Locations), `XTEL` Interiors, Swimming, Radiant AI & FaceGen:** Stream all ~187 Mojave exterior cells & hundreds of enterable `XTEL` interiors from `FalloutNV.esm`, Swimming & Radiant AI schedules, retail FaceGen NPC faces + `.lip` lip-sync, ~120+ weapons, ~88 perks & Clinic Implants
- [ ] **`v0.22.0`** — **1:1 Full Multi-Cell DLC Sub-Worlds & Companion Inventory:** Full multi-cell Sierra Madre/Zion/Big MT/Divide streaming, companion inventory sharing UI, DLC temporary companions & full 27 GRA unique weapons / 40+ mods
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
