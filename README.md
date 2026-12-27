# Fallout: New Vegas PSP (`fnv-psp`)

> **⚠️ Work In Progress (`v0.13.0` Alpha)**
> This project is an **active work in progress** aiming to be **as close to a 1:1 port of *Fallout: New Vegas* + all 5 DLCs as possible on Sony PSP-2000/3000 hardware**. `v0.13.0` permanently eliminates below-foot player model shards via a **3-Layer DSU Connected-Component + Gamebryo Ground-Plane + 64-Bin Y-Density Character Sanitizer** (working both at runtime on existing `.pmdl`s and in `nif_tool.c` before decimation), polishes head/hair/Pip-Boy/weapon alignment, and ships the full **`v0.13.0` Core RPG Depth & Minigames milestone**: **Doc Mitchell 3-page Vigor Tester Character Creation** (40-pt S.P.E.C.I.A.L., 3 Tag Skills, 8 Traits), **Lockpicking & RobCo Terminal Hacking minigames**, **Campfire / Workbench / Reloading Bench crafting**, **3-Slot Weapon Mods**, **Thrown Explosives & Melee/Unarmed V.A.T.S. Special Moves**, and **Crime / Karma Titles / Pickpocketing ("Shady Sands Shuffle") & Faction Armor Disguises**!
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

## What's New & Working (`v0.13.0`)
- **Permanent Below-Foot Player Model Shard Fix & Character Rig Polish (`nif_tool.c`, `engine_assets.c`, `engine_gfx.c`, `cull.rs`):**
  - **3-Layer Character Mesh Sanitizer:** Union-Find connected-component island pruning + Gamebryo ground-plane clip (`y < -0.75` on standing body meshes) + 64-bin Y-density gap floor detector + true `indices[]` compaction & active-vertex tight AABB removes 100% of floating blue fragments beneath Courier 6's boots even on previously converted `.pmdl` files, planting Courier 6 solidly on the ground at full height.
  - **Per-Submesh NIF Validation & Rig Polish:** `nif_tool.c` validates each humanoid submesh independently before merging/decimation; `engine_gfx.c` fixes Doc Mitchell's floating grey hair ring, tucks necks inside collars, tightens Courier 6's forearm Pip-Boy 3000, fixes right-arm forward weapon grip (`s_ra = -0.54`), and adds 3D Melee/Unarmed/Explosive hand models.
- **Core RPG Depth & Minigames (`v0.13.0` Milestone — `engine_minigames.c`, Save v5):**
  - **Doc Mitchell Character Creation (Vigor Tester):** Interactive 3-page CharGen — 40-point S.P.E.C.I.A.L. allocator, 3 Tag Skills (+15 each), and up to 2 of 8 mechanical FNV Traits (*Wild Wasteland*, *Built to Destroy*, *Trigger Discipline*, *Fast Shot*, *Good Natured*, *Four Eyes*, *Kamikaze*, *Skilled*).
  - **Lockpicking & RobCo Terminal Hacking:** Analog Nub bobby-pin angle + R-Trigger lock torque + pin snapping across Very Easy–Very Hard safes; green RobCo CRT hex memory dump with 8 candidate words, `LIKENESS=X/Y`, and 3 clickable bracket tricks (`(.$#)`, `[<^>]`, `{!@%}`).
  - **Campfire, Workbench & Reloading Bench Crafting:** Sculpted 3D stations across Goodsprings & Mojave with Survival, Repair, Science & Explosives recipes (Gecko Steak, Healing Powder, Weapon Repair Kits, Frag Grenades, Dynamite, Recycled MFCs, Hollow Point/AP Ammo, Silencer Mods).
  - **3-Slot Weapon Mods, Explosives & Melee/Unarmed V.A.T.S.:** Purchasable/craftable Scope, Extended Mag & Silencer/Rifled Barrel mods attachable in Pip-Boy `ITEMS`; parabolic 3D Frag Grenades & Dynamite with AoE blast; Combat Knife, Machete & Power Fist with special V.A.T.S. moves (*Back Slash*, *Mauler*, *Uppercut*, *Ranger Takedown*).
  - **Crime, Karma, Pickpocketing & Faction Disguises:** Full Karma scale & titles (*Messiah* ↔ *Devil*), `[STEAL]` owned containers, crouched **Pickpocketing** (including **"Shady Sands Shuffle"** live explosive planting!), and **Faction Armor Disguises** (Powder Guard / NCR armor + HUD `[DISGUISED]` badge).
- **Previous Milestones (`v0.11–v0.12`):**
  - Real `NiNode` world-transform baking, 6 distinct NPC outfit archetypes, `256px` CLUT8 + `70–80%` mesh fidelity, gabled Mojave architecture, ribbed Saguaro cacti, subtle distant fog (`52m–250m`) + 32-segment seamless sky dome, 12-Quest Multi-Objective Branching System, ESM `LAND` `33×33→9×9` (`mojave_land.plnd`), `.bik` → `480×272` PSP MP4 transcoding, streamed Pip-Boy Radio, compiled `no_std` Rust PSP MIPS2 core (`psp_rust_core`), `1,400m × 1,400m` 28-hub Mojave streaming, 480m Skyline LODs, Graphics Presets, `[L+R+SELECT]` Perf Monitor, Opening Cutscene & 4-Slot Saves.

## Refined 1:1 Port Roadmap (`v0.13` → `v1.0.0`)
See [`docs/ROADMAP.md`](docs/ROADMAP.md) for the complete 1:1 retail *Fallout: New Vegas* parity scorecard & engineering audit:
- [x] **`v0.11`** — Audited `no_std` Rust PSP MIPS2 core (`psp_rust_core`), vast `1,400m × 1,400m` 28-hub Mojave streaming, 480m Skyline LODs, Graphics Presets, Perf Monitor & Ammo Subtypes (`STD/HP/AP/OC/MC`)
- [x] **`v0.12`** — `NiNode` transform baking, distinct NPC outfits, gabled Mojave buildings/cacti/landmarks, subtle fog (`52m–250m`) + 32-seg sky dome, 12-Quest Multi-Objective Branching System, ESM `LAND` (`mojave_land.plnd`), `.bik` MP4 transcoding & streamed Radio
- [x] **`v0.13`** — Permanent 3-Layer below-foot player shard fix + head/hair/Pip-Boy polish; Doc Mitchell 3-page CharGen (S.P.E.C.I.A.L./Tags/8 Traits); Lockpicking & RobCo Terminal Hacking minigames; Campfire/Workbench/Reloading crafting; 3-Slot Weapon Mods; Thrown Explosives & Melee/Unarmed V.A.T.S.; Crime/Karma/Pickpocketing ("Shady Sands Shuffle") & Faction Disguises; Save v5
- [ ] **`v0.13.5`** — **1:1 Retail Asset & PSP Media Engine (ME) Parity:** Secondary 333 MHz ME hardware `sceMpeg` H.264 `.bik` FMV & MP3/AT3 voice/radio/score decoding (`rust-psp` `me.rs`), VFPU `NiSkinInstance` bone-weight skinning + `.kf` animation state machine, multi-material retail `.pmdl` architecture/interiors & live `mojave_land.plnd` 4-layer splat terrain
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
