# Fallout: New Vegas PSP (`fnv-psp`)

> **⚠️ Work In Progress (`v0.16.0` Alpha)**
>
> **Thanks to everyone who's been taking a look at this project, as you can tell, it is very early days but I do intend to stick with this project. That said, the completed port will definitely take significant time, between AI token limitations and my own time being taken up by university, I don't think this project will be completed before March/April, at the earliest. But rest assured, I will stick with the project and go as far as I can with the hardware, hopefully some full implementation of the game, its story, world, DLC, etc.**
>
> This project is an **active work in progress** aiming to be **as close to a 1:1 port of *Fallout: New Vegas* + all 5 DLCs as possible on Sony PSP-2000/3000 hardware**. `v0.16.0` brings **major architectural lessons researched from active cross-hardware *Fallout: New Vegas* ports** (PS Vita `fnv_decomp_psvita_port`, Nintendo Switch `FNV-NX`, Android `Fallout_Android`, iOS `FNV-iOS-Shim`, macOS Metal `Fallout-NV-MacOS`, Rust `NVForever`, and `mojave-ci`) straight into our PSP pipeline, Rust MIPS2 core, and engine — adding **NIF `NaN`/color sanitization**, **`NiAlphaProperty` foliage/fence alpha cutouts (`GU_ALPHA_TEST` + `GU_TCC_RGBA`)**, **UV-region + normal-axis-preserving decimation**, **exact ESM `GRUP` cell attribution + `SCOL`/`FURN`/marker filtering**, **fixed Gamebryo Z-up → PSP Y-up `REFR` placement**, **authentic Doc Mitchell outfit/face (`republican_02` + `headhumanold`)**, **Rust 6-plane homogeneous AABB frustum + 3-tier `detailGroup` batch culling**, **runtime `fnv_psp.cfg`** (FOV, Detail Dist, Graphics, Weather) & **frame-time spike telemetry** — alongside **3D Dynamic Weather** (Dust Storm, Zion Rain, Sierra Madre Toxic Cloud), **Hardcore `SLP` + Stimpak `HoT`**, **Act III *Second Battle of Hoover Dam* (4 faction endings + 6-slide Ending Slideshow)**, **all 5 playable DLC campaigns + GRA challenges (32 total quests)**, and **Save v8**!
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

## What's New & Working (`v0.16.0`)
- **Cross-Hardware FNV Port Pipeline & Engine Breakthroughs (`nif_tool.c`, `esm_tool.c`, `cull.rs`, `engine_gfx.c`, `engine_assets.c`):**
  - **NIF Fidelity & Alpha Cutouts:** Added `NaN`/non-finite vertex & `WoodSteps01NV`-style color channel sanitization, per-submesh **`NiAlphaProperty` (`0x0201`) export** (`GU_ALPHA_TEST` + `GU_TCC_RGBA` cutouts for foliage/fences), `NiLODNode`/`BSLeafAnimNode` handling, and **UV-region + normal-axis-preserving spatial decimation** (zero UV seam smearing or 90° wall folding!).
  - **ESM World Accuracy & Z-up Coordinate Fix:** Added exact `GRUP` cell-child attribution, full `SCOL`/`FURN`/`MSTT`/`ACTI`/`TREE` placed-model coverage, deleted/disabled/editor-marker filtering, **fixed Gamebryo Z-up → PSP Y-up `REFR` placement & yaw**, and authentic Doc Mitchell `republican_02` outfit & `headhumanold` face!
  - **Rust MIPS2 6-Plane Frustum + 3-Tier `detailGroup` Culler:** 13th audited O32 symbol (`fnv_rs_cull_aabbs_frustum_batch`) with homogeneous clip-plane extraction, conservative floating-point cancellation epsilon, and `SHORT`/`NORMAL`/`FAR` clutter/flora distance scaling.
  - **Runtime `fnv_psp.cfg` & Frame-Time Spike Profiler:** Saves Graphics Preset, `DETAIL DIST`, `CAMERA FOV` (`56°–78°`), Perf Monitor, Difficulty & Hardcore beside Memory Stick saves, plus live `CUR/MAX MS` & `6-PL DROP` telemetry in `[L+R+SELECT]` Perf Monitor.
- **Dynamic 3D Weather, Hazards, Hardcore `SLP`/`HoT`, Act III Hoover Dam, 5-DLC Campaigns & Save v8:**
  - **4-State Weather:** Mojave `CLEAR`, `DUST STORM`, `ZION RAIN`, and `SIERRA CLOUD` with 3D drifting particles & dynamic fog + radiation zones (Camp Searchlight / Divide).
  - **Act III *Second Battle of Hoover Dam* & 6-Slide Ending Slideshow:** Interactive Ranger Grant & **Legate Lanius** (`[SPEECH 75]` or battle) resolving all **4 faction endings** (NCR, Legion, House, Yes Man) into a narrated cinematic Ending Slideshow!
  - **All 5 Playable DLCs & 32 Total Quests (Save v8):** *Dead Money* (Bomb Collar proximity timer + speaker disable, Dean Domino & **37 Gold Bars**), *Honest Hearts* (Zion Rain + Joshua Graham), *Old World Blues* (Dr. Klein `[SCIENCE 40]` + X-42 Robo-Scorpion), *Lonesome Road* (Divide Warheads + **Ulysses** `[SPEECH 60]` or battle), and **GRA 1★/2★/3★ Challenges** + Hardcore `SLP` & delayed Stimpak `HoT`.
- **Previous Milestones (`v0.11–v0.15.0`):**
  - Pinned 256-slot VRAM/RAM texture pool, 2.4km 32-hub Mojave, 24h Day/Night + Wait + Flashlight, RAM/AutoSave World Memory, overhauled 3rd-person camera, all 8 Companions + 8-Slice Wheel, Casinos + Caravan, native 44.1 kHz stereo retail Radio on 333 MHz ME (4 stations), VFPU 2-bone LBS skinning, 4-layer `mojave_land.plnd` terrain, CharGen, Lockpicking, Hacking, Crafting, Weapon Mods, Explosives/Melee V.A.T.S. & Crime/Disguises.

## Refined 1:1 Port Roadmap (`v0.16.0` → `v1.0.0`)
See [`docs/ROADMAP.md`](docs/ROADMAP.md) for the complete 1:1 retail *Fallout: New Vegas* parity scorecard & engineering audit:
- [x] **`v0.11`** — Audited `no_std` Rust PSP MIPS2 core (`psp_rust_core`), vast open-world Mojave streaming, Skyline LODs, Graphics Presets, Perf Monitor & Ammo Subtypes (`STD/HP/AP/OC/MC`)
- [x] **`v0.12`** — `NiNode` transform baking, distinct NPC outfits, gabled Mojave buildings/cacti/landmarks, 12-Quest Multi-Objective Branching System, ESM `LAND` (`mojave_land.plnd`), `.bik` MP4 transcoding & streamed Radio
- [x] **`v0.13`** — Permanent 3-Layer below-foot player shard fix; Doc Mitchell 3-page CharGen; Lockpicking & RobCo Terminal Hacking; Campfire/Workbench/Reloading crafting; 3-Slot Weapon Mods; Thrown Explosives & Melee/Unarmed V.A.T.S.; Crime/Karma/Pickpocketing & Faction Disguises; Save v5
- [x] **`v0.13.5`** — Zero-FPS-Drop PSP 333 MHz Media Engine Audio/Video (`sceMp3`/`sceMpeg`), Allegrex VFPU `NiSkinInstance` 2-bone LBS skinning, wrist-locked Pip-Boy, `.kf`/`.panm` state machine & live 4-layer `mojave_land.plnd` terrain
- [x] **`v0.14.0`** — Rigging/sizing/lossless retail NIFs & fixed native 44.1 kHz stereo retail Radio MP3s (4 stations); all 8 Companions + 8-Slice Companion Wheel; playable Blackjack/Roulette/Slots + 3-Lane Caravan; 26 total quests incl. Vaults 3/11/19/22/34; Save v6
- [x] **`v0.15.0`** — Pinned 256-Slot VRAM/RAM Texture Pool, Visual/Model Overhaul, 2.4km 32-Hub Mojave, 24h Day/Night + Wait + Flashlight, RAM/AutoSave World Memory (Save v7), Overhauled 3rd-Person Camera & Atmospheric Fog
- [x] **`v0.16.0`** — **Cross-Hardware FNV Port Architecture (NIF NaN/`NiAlphaProperty`/UV-Normal LOD, ESM `GRUP`/Z-up `REFR`, Rust 6-Plane AABB + `detailGroup` Culler, `fnv_psp.cfg`, Spike Profiler), 3D Weather, Hardcore `SLP`/`HoT`, Act III Hoover Dam (4 Endings + 6-Slide Ending Slideshow), All 5 Playable DLC Campaigns + GRA (32 Quests) & Save v8**
- [ ] **`v0.17.0`** — **1:1 Full World (~187 Locations), `XTEL` Interiors, Swimming, Radiant AI & FaceGen:** Stream all ~187 Mojave exterior cells & hundreds of enterable `XTEL` interiors from `FalloutNV.esm`, Swimming & Radiant AI schedules, retail FaceGen NPC faces + `.lip` lip-sync, ~120+ weapons, ~88 perks & Clinic Implants
- [ ] **`v0.18.0`** — **1:1 Full Multi-Cell DLC Sub-Worlds, Companion Inventory & Exact Voice Mapping:** Full multi-cell Sierra Madre/Zion/Big MT/Divide streaming, companion inventory sharing, Mysterious Broadcast & per-INFO FormID voice mapping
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
