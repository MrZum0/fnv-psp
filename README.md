# Fallout: New Vegas PSP (`fnv-psp`)

> **⚠️ Work In Progress (`v0.10.0` Alpha)**
> This project is an **active work in progress** — **not** yet a complete retail port of *Fallout: New Vegas* + DLCs. `v0.10.0` closes major gaps toward the full retail RPG based directly on PPSSPP `v0.9.0` testing feedback: **integrated widescreen 2.35:1 Opening Cutscene** (*"War. War never changes..."* + Benny's Goodsprings Cemetery ambush), **4-Slot Persistent Save/Load & Auto-Save** (`AUTOSAVE` + `SLOT 1..3`), **fixed visible Courier 6 + opaque diffuse alpha fix** (eliminating both the invisible player character and wood alpha holes while doubling CLUT8 RGB fidelity & raising default character/weapon textures to `256px` and fallbacks to `128×128`), **8 iconic FNV Armors & 5 Headgears + Pip-Boy 3000 wrist unit + 10 FNV Weapons**, **all 13 original FNV skills + Difficulty (`Normal`/`Hard`/`Very Hard`) + Hardcore (`H2O`/`FOD`) + Sneak Attack Criticals**, an **expanded `520m × 520m` Mojave with 16 connected locations**, and an **exhaustive Original-Game Gap Analysis & Full Roadmap** in the installers, [`docs/ROADMAP.md`](docs/ROADMAP.md), and the [GitHub Wiki](https://github.com/MrZum0/fnv-psp/wiki)!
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

## What's New & Working (`v0.10.0`)
- **Opening Intro Cutscene (`MODE_INTRO`, `engine_gfx.c`, `engine_ui.c`):**
  - 2.35:1 widescreen letterbox 3D opening sequence (*"War. War never changes..."* New Vegas Strip twilight → Hoover Dam → Goodsprings Cemetery night with Benny in white checkered suit, spinning Platinum Chip, 2 Great Khans & Maria gunshot muzzle flash into Doc Mitchell's House; skippable via `[START]` / `[R]`).
- **4-Slot Persistent Save/Load & Auto-Save (`engine_save.c`, `FNV_SAVE_VERSION = 3`):**
  - Persistent `AUTOSAVE` + 3 manual slots (`slot1..slot3.fnvsav`) storing Level, Caps, Active Cell, Playtime, Difficulty, Hardcore state, all 13 skills, inventory, equipped armor/helm/weapons, quest progress, and exact Mojave coordinates. Auto-saves on door transitions, fast travel, quest milestones & level-up, with a Pause 4-slot Save/Load picker and Title Screen `CONTINUE`.
- **Fixed Invisible Player Character & High-Resolution Graphics (`engine_gfx.c`, `engine_assets.c`, `tex_tool.c`, `nif_tool.c`, `pipeline_main.c`):**
  - Disabled `GU_BLEND` for all opaque 3D rendering, switched 3D texture modulation to `GU_TCC_RGB`, and forced opaque `alpha = 255` on non-UI diffuse DDS textures before CLUT8 quantization — fixing BOTH the near-invisible Courier 6 and transparent wood siding patches while dedicating all 256 CLUT colors to crisp RGB detail!
  - Bumped default character/weapon texture resolution to `256px`, raised character/armor/weapon NIF fidelity to `75%`, upgraded built-in swizzled fallbacks to `128×128`, replaced giant yellow road squares with crisp dark asphalt + narrow dashed yellow centerlines, and hardened the 4-band full-body character validator.
- **Full Original-Inspired Armor, Headgear & Weapon Systems (`fnv_decomp_bridge.h`, `engine_logic_bridge.c`, `engine_gfx.c`, `engine_rpg.c`):**
  - **8 Equipable FNV Armors** rendered distinctly on Courier 6 (Vault 21 Jumpsuit w/ yellow trim, Leather Armor w/ pauldron, Powder Guard Armor, NCR Trooper Armor, Metal Armor, Combat Armor Mk II, NCR Ranger Combat Armor w/ sweeping duster coat, T-45d Power Armor w/ bulky pauldrons & fusion pack) + **RobCo Pip-Boy 3000** glowing wrist unit!
  - **5 Headgears** (Cowboy Hat, 1st Recon Beret, NCR Trooper Helm, NCR Ranger Riot Helm w/ glowing crimson visor) & **10 FNV Weapons** (9mm Pistol, .357 Magnum, Caravan Shotgun, Cowboy Repeater, Service Rifle, That Gun, Laser Rifle w/ crimson beam tracers, Anti-Materiel Scoped Sniper, Maria, etc.).
- **Deeper RPG Challenge & Expanded `520m × 520m` Mojave (16 Hubs):**
  - All **13 original FNV skills**, Difficulty (`Normal` / `Hard` / `Very Hard`), **Hardcore Mode** (`H2O` Dehydration & `FOD` Starvation + Purified Water & Gecko Steak), `2.0×` Sneak Attack Criticals, aggressive chase/strafe combat AI, and **6 new in-between Mojave locations** (`Goodsprings Source`, `Mojave Outpost (NCR)`, `Wolfhorn Ranch`, `REPCONN Test Site`, `El Dorado Substation`, `Freeside East Gate`) — 16 walkable & fast-travelable Mojave locations + 4 DLC worlds + 5 furnished interiors!
- **Exhaustive Original-Game Gap Analysis & Full Roadmap:**
  - Every missing/partial original FNV + 5 DLC system is audited and scheduled (`v0.11 → v1.0+`) inside the macOS & Windows/Linux installers, [`docs/ROADMAP.md`](docs/ROADMAP.md), and the [GitHub Repository Wiki](https://github.com/MrZum0/fnv-psp/wiki).
  - **Testing note:** Verified with Apple Silicon macOS compilation (`clang -Werror`, `psp-gcc 15.2.0` zero warnings, `swiftc`), native Windows x64 & Linux x64 GitHub Actions CI builds + self-tests, host C unit tests (Intro Cutscene, 4-slot Save/Load v3, all 13 skills, 8 Armors + 5 Headgears, Hardcore H2O/FOD, Difficulty scaling, 16 Mojave hubs across `520m × 520m`, opaque CLUT8 diffuse conversion & 8 quests), and 4-page PDF inspection. **Real PPSSPP testing feedback directly shaped `v0.10.0` — continued PPSSPP / PSP hardware testing is very welcome!**

## Full Roadmap (`v0.11` → `v1.0+`)
See [`docs/ROADMAP.md`](docs/ROADMAP.md) and the **[GitHub Wiki](https://github.com/MrZum0/fnv-psp/wiki)** for the complete item-by-item original-game gap analysis:
- [ ] **`v0.11`** — `NiNode` multi-submesh retail `.pmdl` baking, VFPU `NiSkinInstance` skeletal skinning + `.kf` animation states, ESM `LAND` 33×33 heightmap streaming & `256px` VRAM LRU
- [ ] **`v0.12`** — Hardware `sceMpeg` playback of transcoded retail `.bik` FMV cutscenes + streamed MP3/AT3 Radio New Vegas, Mojave Music Radio, ambient score & original voiced NPC dialogue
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
