# Fallout: New Vegas PSP (`fnv-psp`)

> **⚠️ Work In Progress (`v0.14.0` Alpha)**
> This project is an **active work in progress** aiming to be **as close to a 1:1 port of *Fallout: New Vegas* + all 5 DLCs as possible on Sony PSP-2000/3000 hardware**. `v0.14.0` permanently fixes **character rigging & body sizing** (exact measured arm-angle de-T-pose eliminates waist-crossed arm wings, calf-preserving sanitizer + torso width clamp fixes cut-off boots and Hulk proportions), introduces **lossless retail NIF pass-through (`<= 2,800` verts)** binding real original FNV weapons, cacti, furniture & Mojave buildings, fixes **original retail FNV Radio MP3 extraction & 333 MHz Media Engine `sceMp3` playback** (native 44.1 kHz stereo MP3 fast-copy up to 320 kbps even without `ffmpeg`, skipping 22 kHz `*_mono` duplicates, 4 radio stations incl. **Black Mountain Radio** + `[TRI]` Skip Track), and ships the full `v0.14.0` roadmap: **all 8 Companions + 8-Slice PSP Companion Wheel**, playable **Blackjack / Roulette / Slots + 3-Lane Caravan**, **26 total quests** (14 flagship side quests & Vaults 3/11/19/22/34), and **Save v6**!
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

## What's New & Working (`v0.14.0`)
- **Fixed Character Rigging, Sizing & Lossless Original Retail Models (`nif_tool.c`, `pipeline_main.c`, `engine_anim.c`, `engine_assets.c`, `engine_gfx.c`):**
  - **Zero Waist-Crossed Arm Wings & True Human Proportions:** Measured exact outer-arm angles (`arm_drop_rad = 0.0` for already-hanging retail jumpsuits so forearms never fold across the waist!), restricted Layer 2b floor clipping strictly to genuine empty 2-bin zero-vertex gaps (keeping boots & calves intact!), and clamped horizontal torso scale (`<= 0.46m`) + upper-body trouser support!
  - **Lossless Retail Model Detail (`<= 2,800` verts):** Preserves 100% of original vertices, normals, UVs, skin weights & submeshes for all retail meshes `<= 2,800` vertices (`85%` default decimation, `>= 95%` floor for characters/weapons/creatures), expands `model_catalog.txt` with `WEAP`, `FLORA`, and `FURN` (fixing `eyebot` ED-E!), and binds retail `.pmdl` meshes onto equipped weapons, cacti, companions, Mojave buildings & interior furniture.
- **Fixed Original Retail FNV Radio Music (`profile_tool.c`, `pipeline_main.c`, `engine_audio.c`, `main.c`):**
  - **Native 44.1 kHz Stereo Retail MP3 Fast-Copy + Official PSPSDK `sceMp3`:** Always fast-copies retail MPEG-1 Layer III (`32..320 kbps`, even without `ffmpeg`!), skips `22.05 kHz` `*_mono.mp3` tabletop duplicates so `44.1 kHz` stereo originals play, prioritizes `Data/Sound/songs/` + `Data/Music/` first, uses official `sceUtilityLoadModule(PSP_MODULE_AV_MP3)` + `sceMp3GetMp3ChannelNum` + refill-retry, stops fake synth hijacking, and adds **Black Mountain Radio** (4 stations + `[TRI]` Skip Track) at locked **30 FPS**!
- **All 8 Companions + 8-Slice PSP Companion Wheel (`engine_companions.c`, `engine_ui.c`):**
  - Recruit **Boone, ED-E, Veronica, Cass, Arcade, Raul, Lily & Rex** across the Mojave (1-Humanoid + 1-Non-Humanoid party slots), live Companion Perks, combat/follow AI, radial 8-slice Companion Wheel & personal loyalty quests.
- **Playable Casino Gambling & 3-Lane Caravan (`engine_casino.c`, `engine_ui.c`):**
  - Playable **Blackjack, Roulette, Slots** (FNV Luck nudge, comp rewards & casino ban thresholds) + full **3-Lane Caravan** card game (21–26 lanes, Jack/Queen/King face cards).
- **26 Total Playable Quests & Save v6 (`engine_quest.c`, `engine_dialogue.c`, `engine_save.c`):**
  - Added 14 flagship side quests & Vaults (*Volare!*, *Still in the Dark*, *Beyond the Beef*, *G.I. Blues*, *Three-Card Bounty*, *Oh My Papa*, *The Legend of the Star* -> Pew Pew, *Vaults 3/11/19/22/34* -> All-American, *ED-E My Love*, *I Forgot to Remember to Forget*) persisted in Save v6!
- **Previous Milestones (`v0.11–v0.13.5`):**
  - Zero-FPS-Drop PSP 333 MHz Media Engine `sceMp3`/`sceMpeg`, Allegrex VFPU `NiSkinInstance` 2-bone LBS skinning, 4-layer `mojave_land.plnd` terrain, Doc Mitchell CharGen, Lockpicking & RobCo Hacking, Campfire/Workbench/Reloading crafting, 3-Slot Weapon Mods, Explosives & Melee V.A.T.S., Crime/Karma/Pickpocketing & Faction Disguises, audited `no_std` Rust MIPS2 core & 28-hub `1,400m × 1,400m` Mojave streaming.

## Refined 1:1 Port Roadmap (`v0.14.0` → `v1.0.0`)
See [`docs/ROADMAP.md`](docs/ROADMAP.md) for the complete 1:1 retail *Fallout: New Vegas* parity scorecard & engineering audit:
- [x] **`v0.11`** — Audited `no_std` Rust PSP MIPS2 core (`psp_rust_core`), vast `1,400m × 1,400m` 28-hub Mojave streaming, 480m Skyline LODs, Graphics Presets, Perf Monitor & Ammo Subtypes (`STD/HP/AP/OC/MC`)
- [x] **`v0.12`** — `NiNode` transform baking, distinct NPC outfits, gabled Mojave buildings/cacti/landmarks, subtle fog (`52m–250m`) + 32-seg sky dome, 12-Quest Multi-Objective Branching System, ESM `LAND` (`mojave_land.plnd`), `.bik` MP4 transcoding & streamed Radio
- [x] **`v0.13`** — Permanent 3-Layer below-foot player shard fix + head/hair/Pip-Boy polish; Doc Mitchell 3-page CharGen (S.P.E.C.I.A.L./Tags/8 Traits); Lockpicking & RobCo Terminal Hacking minigames; Campfire/Workbench/Reloading crafting; 3-Slot Weapon Mods; Thrown Explosives & Melee/Unarmed V.A.T.S.; Crime/Karma/Pickpocketing ("Shady Sands Shuffle") & Faction Disguises; Save v5
- [x] **`v0.13.5`** — Zero-FPS-Drop PSP 333 MHz Media Engine Audio/Video (`sceMp3`/`sceMpeg`), Allegrex VFPU `NiSkinInstance` 2-bone LBS skinning, wrist-locked Pip-Boy, `.kf`/`.panm` state machine & live 4-layer `mojave_land.plnd` terrain
- [x] **`v0.14.0`** — **Rigging/Sizing/Lossless Retail Models & Original Radio MP3 Fixes + 1:1 Companions, Casinos, Caravan & 26 Quests:** Exact measured arm-angle de-T-pose (zero waist wings!), calf-preserving sanitizer + torso width clamp, lossless retail NIF pass-through (`<=2,800` verts) + bound retail weapons/flora/furniture/buildings; fixed native 44.1 kHz stereo retail Radio MP3 fast-copy (skipping `*_mono` duplicates) + official PSPSDK `sceMp3` + Black Mountain Radio (4 stations + Skip Track); all 8 Companions + 8-slice PSP Companion Wheel & loyalty quests; playable Blackjack/Roulette/Slots + 3-lane Caravan; 26 total quests incl. Vaults 3/11/19/22/34; Save v6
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
