# Fallout: New Vegas PSP (`fnv-psp`)

> **⚠️ Work In Progress (`v0.11.0` Alpha)**
> This project is an **active work in progress** — **not** yet a complete retail port of *Fallout: New Vegas* + DLCs. `v0.11.0` integrates a **genuine `no_std` Rust PSP acceleration core (`psp_rust_core` → `mipsel-sony-psp` `libfnv_psp_rs.a`)** linked directly into `EBOOT.PBP` alongside a **ReSA-PSP-DX-inspired vast `1,400m × 1,400m` open-world Mojave streaming architecture**: **28 connected Mojave locations** (adding Hoover Dam, The Fort, Camp McCarran, Nellis AFB, Camp Golf, Black Mountain Radio, Hidden Valley BoS, Camp Forlorn Hope, Nelson, Camp Searchlight, Cottonwood Cove & Red Rock/Jacobstown), **2-neighbor pre-streaming**, **in-between desert highway ruins/pylons**, **480m Distant Mega-Landmark Horizon Skyline** (Lucky 38, HELIOS One, Dinky, Hoover Dam, Ranger Statues, Black Mountain beacon, REPCONN), **4 live Graphics Presets**, **`[L+R+SELECT]` Performance Monitor**, and **live `nv-rs`-inspired FNV Ammo Subtype swapping (`STD / HP 1.75× / AP -15DT / OC / MC`)**!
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

## What's New & Working (`v0.11.0`)
- **Compiled `no_std` Rust PSP Acceleration Core (`psp_rust_core/` → `fnv_psp_rs_mips.o`):**
  - Cross-compiled directly to **`mipsel-sony-psp`** (`-Z build-std=core`, `opt-level = 3`, LTO, zero external dependencies), audited at build time (`scripts/prepare_rust_psp_obj.py`: 12/12 symbols, 0 undefs, 0 double-FPU ops, pure static MIPS relocs), and linked straight into `EBOOT.PBP` behind a 18-instruction MIPS **EABI32 ↔ O32 ABI bridge trampoline (`psp_engine/src/rust_o32_trampoline.S`)**.
  - Offloads the hottest per-frame PSP workloads into zero-aliasing Rust: **batch 2D frustum cone & distance culling (`fnv_rs_cull_spheres_batch`)**, **single-pass `44×44` terrain+road ring evaluation (`fnv_rs_eval_terrain_grid`)**, **character limb & de-T-pose vertex skinning (`fnv_rs_skin_pmdl_verts`)**, **O(1) multi-ring sector & skyline planning (`fnv_rs_plan_stream`)**, and **exact FNV DT/DR/Condition/Ammo-Subtype ballistics (`fnv_rs_calc_combat_damage`, `fnv_rs_calc_vats_hit`)**.
- **Vast `1,400m × 1,400m` Open-World Mojave Wasteland (28 Hubs + ReSA-PSP-DX Skyline Horizon):**
  - Expanded from 16 to **28 connected, seamlessly walkable & fast-travelable Mojave hubs** — adding **Hoover Dam**, **The Fort (Caesar)**, **Camp McCarran (NCR)**, **Nellis AFB (Boomers)**, **Camp Golf (Rangers)**, **Black Mountain Radio**, **Hidden Valley (BoS)**, **Camp Forlorn Hope**, **Nelson (Legion)**, **Camp Searchlight**, **Cottonwood Cove**, and **Red Rock & Jacobstown** (+ 4 DLC worlds & 5 enclosed furnished interiors).
  - Streams Primary Hub + up to **2 adjacent neighboring hubs (`135m`)** with ZERO disk I/O while walking, scatters **in-between desert highway ruins, power pylons & cacti**, and renders **480m Distant Mega-Landmark Horizon Silhouettes** (*Lucky 38 Tower & Strip Neon*, *HELIOS One Spire*, *Dinky the T-Rex*, *Hoover Dam Monolith*, *Ranger Unification Statues*, *Black Mountain blinking radio tower*, *REPCONN Dome*) so you can navigate the entire Mojave by sight!
- **ReSA-PSP-DX Graphics Presets, Live Performance Monitor & Live FNV Ammo Subtypes:**
  - Pause Menu **Graphics Presets**: `LOW (45m)`, `BALANCED (60m)`, `HIGH (78m)`, `HORIZON (96m)` dynamically tuning PSP `GU_FOG` & Rust batch culling.
  - **Live Performance Monitor (`[L+R+SELECT]` or Pause Menu)**: displays real-time FPS, CPU frame time (`ms`), active Rust backend, Sector `(gx, gz)`, Hub `#/28`, Skyline LOD count, Props Visible/Culled %, VRAM KB, and 64 MB RAM status.
  - **Live FNV Ammo Subtype Swapping**: pressing Reload on a full magazine cycles `STD` → `HP (1.75× DMG / 3× Enemy DT)` → `AP (0.95× DMG / -15 Enemy DT)` (or `OC` / `MC` for Energy Weapons!) with `[DT SHIELDED - USE AP!]` HUD feedback.
- **Opening Cutscene, 4-Slot Saves, Visible Courier + 8 Armors, 13 Skills & Cross-Platform Builders (`v0.8.0–v0.10.0+`):**
  - Widescreen 2.35:1 Benny Goodsprings Cemetery intro, `AUTOSAVE` + `SLOT 1..3` (v3), opaque 3D Courier 6 + opaque diffuse CLUT8 (`256px` char, `128×128` fallbacks), 8 FNV Armors + 5 Headgears + Pip-Boy 3000 wrist, 10 FNV Weapons, 13 FNV skills, Difficulty & Hardcore `H2O`/`FOD`, 8 Act I→II quests, Folder/ISO/CSO/ZSO exporter & macOS/Windows/Linux builders + 4-page PDF Controls Guide.
  - **Testing note:** Verified with `cargo test` (6 Rust unit tests), `cargo +nightly build -Z build-std=core --target mipsel-sony-psp --release`, `clang -Werror`, `psp-gcc` zero warnings (linking `libfnv_psp_rs.a`), `swiftc`, native Windows x64 & Linux x64 GitHub Actions CI builds, and expanded host C+Rust integration tests (`MODE_INTRO`, 28-hub `1.4km` Mojave walk/travel, Rust skyline LODs, AP vs HP ammo ballistics, 13 skills, 8 armors, 4-slot v3 saves & opaque CLUT8 diffuse conversion). **Real PPSSPP / PSP hardware visual playtesting is very welcome!**

## Full Roadmap (`v0.11` → `v1.0+`)
See [`docs/ROADMAP.md`](docs/ROADMAP.md) and the **[GitHub Wiki](https://github.com/MrZum0/fnv-psp/wiki)** for the complete item-by-item original-game gap analysis:
- [x] **`v0.11`** — Audited `no_std` Rust PSP MIPS2 core (`psp_rust_core` behind EABI32↔O32 trampoline), vast `1,400m × 1,400m` 28-hub Mojave streaming, 480m Distant Mega-Landmark Horizon Skyline, 4 Graphics Presets, `[L+R+SELECT]` Perf Monitor & live `STD/HP/AP/OC/MC` Ammo Subtypes
- [ ] **`v0.12`** — PSP Media Engine (ME) offloading (`rust-psp` `me.rs` + `ReSA-PSP-DX` architecture), `sceMpeg` hardware playback of transcoded retail `.bik` FMV cutscenes, streamed MP3/AT3 Radio New Vegas & voiced NPC dialogue, `NiNode` multi-submesh `.pmdl` baking, VFPU `NiSkinInstance` skeletal skinning & ESM `LAND` 33×33 heightmap streaming
- [ ] **`v0.13`** — Full Doc Mitchell character creation (S.P.E.C.I.A.L./Rorschach/Traits), Lockpicking & Terminal Hacking minigames, Campfire/Reloading/Workbench crafting, 3-slot Weapon Mods, Ammo Subtypes, Explosives/Melee V.A.T.S., Crime/Karma/Pickpocket/Faction Disguises
- [ ] **`v0.14`** — All 8 Companions + 8-slice PSP Companion Wheel & loyalty quests; Blackjack/Roulette/Slots + Caravan card game; 25+ flagship Mojave side quests & Vaults 3/11/19/22/34
- [ ] **`v0.15`** — Full NCR/Legion/House/Yes Man Act II alliances, 24h Day/Night + Wait/Sleep + Radiant AI schedules, Second Battle of Hoover Dam (4 endings) & dynamic Ending Slideshow
- [ ] **`v0.16`** — Complete playable *Dead Money*, *Honest Hearts*, *Old World Blues*, *Lonesome Road* & full *Gun Runners' Arsenal* campaigns and unique mechanics
- [ ] **`v1.0+`** — Direct MIPS `fnv_decomp` compilation + clean-room `SCPT`/`CTDA`/`DIAL`/`INFO`/`QUST` GECK Script VM running all ~187 Mojave locations & 88 perks straight from user ESMs at 30 FPS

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
