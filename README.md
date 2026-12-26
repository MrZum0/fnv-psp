# Fallout: New Vegas PSP (`fnv-psp`)

> **⚠️ Work In Progress (`v0.5.0` Alpha)**
> This project is an **active work in progress** — **not** yet a complete retail port of *Fallout: New Vegas* + DLCs. `v0.5.0` adds the **Act I Mojave Wasteland map and main storyline** (Doc Mitchell's House → Goodsprings → Primm → Novac → Boulder City → New Vegas Strip & The Tops), an interactive **2D Mojave Pip-Boy tactical map**, and **multi-format PSP export (Memory Stick Folder, UMD `.ISO`, zlib `.CSO`, and LZ4 `.ZSO`)** plus a built-in standalone PSP format converter.
>
> **🤖 AI-Powered Development Disclaimer**
> This project's code, architecture scaffold, build scripts, icon assets, and documentation are **powered by AI** (developed with AI assistance and human direction). Please review, test, and audit code carefully — especially before running on hardware or integrating upstream sources.
>
> **📖 Fully Open Source (MIT License)**
> Released under the [MIT License](LICENSE). **Zero copyrighted game assets, binaries, or proprietary data are included or distributed.** You must own a legal copy of *Fallout: New Vegas* (and any DLCs) on Steam to extract and convert game files.

A native **Apple Silicon macOS installer app (`FNV PSP Builder.app`)**, **asset optimization pipeline (`fnv-pipeline`)**, **UMD ISO/CSO/ZSO exporter (`psp_image_export.py`)**, and **hybrid Sony PSP-2000/3000 engine (`EBOOT.PBP`)** inspired by:
- [`pedroh77/MacBeth`](https://github.com/pedroh77/MacBeth) — native Apple Silicon macOS packaging & Steam integration UX
- [`z2442/oot-PSP`](https://github.com/z2442/oot-PSP) — native PSP GU rendering, custom menus, control remapping & hardware targeting
- [`momusdigital/fnv_decomp`](https://github.com/momusdigital/fnv_decomp) — byte-exact *Fallout: New Vegas* 1.4.0.525 decompilation for portable game logic

---

## Project Decisions
- **Mac Host:** Apple Silicon (`arm64`, M1–M5), macOS 14+
- **Engine Architecture:** Hybrid — `fnv_decomp`-compatible game-logic ABI bridge + new PSP GU renderer (`disc0:/` UMD and `ms0:/` Memory Stick compatible)
- **Release Scope:** Base game (`22380`) + all 5 major DLCs (`DeadMoney` `72730`, `HonestHearts` `72740`, `OldWorldBlues` `72750`, `LonesomeRoad` `72760`, `GunRunnersArsenal` `72840`) + optional pre-order packs
- **Controls:** Strictly **Third-Person Only** (no first-person mode, no ADS zoom), **R-Trigger = Fire**, **L-Trigger = V.A.T.S.**, Analog Nub = Move, presets inspired by *Peace Walker*, *Resistance: Retribution*, and classic TPS
- **Deliverable:** Single self-contained macOS installer (`FNV PSP Builder.app`, also packaged as `.dmg` and `.zip` in [GitHub Releases](../../releases))

## What Works Today (`v0.5.0`)
- **macOS Installer & Multi-Format PSP Exporter (`FNV PSP Builder.app`):**
  - **Multi-Format Export:** Output standard **Memory Stick Folder (`PSP/GAME/FNVPSP`)**, bootable **UMD `.ISO`**, **zlib-compressed `.CSO`**, and **LZ4-compressed `.ZSO`** (via macOS `libcompression.dylib`, preserving `MEMSIZE=1` and `DISC_ID FNVP00001`, with automatic sector verification)
  - **Built-In PSP Format Converter:** Convert any existing PSP homebrew folder (with `EBOOT.PBP` or `PSP_GAME/`) or `.iso` / `.cso` / `.zso` file into `.iso`, `.cso`, or `.zso` directly from the app
  - Interactive **SteamCMD** launcher in Terminal (full Steam Guard support; passwords are never stored) + local `Data/` auto-detection, live RAM/VRAM gauges, Cancel button, and **Run Self-Test Fixture** mode
- **Asset Pipeline (`pipeline_core/` — C11, native `arm64`):**
  - **BSA v104 Reader & Zlib Extractor:** Extracts `.dds`, `.nif`, `.kf`, `.wav`, `.mp3`, `.ogg`
  - **DDS → Swizzled `.ptex`:** Decodes DXT1/3/5 & RGB(A), power-of-two box downscaler, 16-byte × 8-row PSP GE hardware swizzling
  - **NIF v20.2.0.7 → `.pmdl` & Real `.kf` Quaternion Decoder → `.panm`:** Spatial-clustering decimation, embedded diffuse texture path extraction, and real binary `NiTransformData` quaternion + translation keyframe decoding
  - **TES4 ESM Parser (Base + 5 DLCs):** Emits `world_index.pidx`, `strings.ptxt`, `cell_refs.pref` (including `XTEL` teleport doors), `world_assets.pmap` (`FormID → .pmdl` incl. `DOOR`), and `dialogue.pdlg` (`DIAL`/`INFO`/`CTDA` skill checks + `QUST` `CNAM`/`NNAM` logs)
  - **Parallel Audio Optimizer:** `posix_spawn` 8-worker `ffmpeg -nostdin` pool with 15s timeout, symlink-loop protection, and skip-existing resume
- **Hybrid PSP Engine (`psp_engine/` → `EBOOT.PBP`, 15 MIPS modules):**
  - **Original Act I Mojave Map (10 Exterior Zones + 4 Enterable Interiors):**
    - **Doc Mitchell's House** (authentic opening!) → **Goodsprings** (Prospector Saloon, General Store, Water Tower) → **Primm** (Bison Steve rollercoaster + **Vikki & Vance Casino**) → **Novac** (**Dinky the T-Rex** + Dino Dee-lite Motel) → **Boulder City** (Memorial & Khan ruins) → **New Vegas Strip** (**Lucky 38 Tower**, Gomorrah & **The Tops Casino**) + all 5 DLC zones (Sierra Madre, Zion Canyon, Big MT, The Divide, Gun Runners Kiosk)
  - **Act I Storyline, 5 Multi-Stage Quests & Iconic Cast:**
    - *Ain't That a Kick in the Head* → *They Went That-a-Way* → confronting **Benny** inside The Tops (Speech check or shootout) to recover the **Platinum Chip** and **Maria** (9mm), plus *Ghost Town Gunfight*, *My Kind of Town* (clear convicts or reprogram **Primm Slimm** via Science), and *Boulder City Showdown* (Speech truce with **Jessup** or fight)
    - 18+ iconic characters including Doc Mitchell, Victor, Sunny Smiles, Chet, Ringo, Trudy, Easy Pete, Johnson Nash, Lt. Hayes, Primm Slimm, Manny Vargas, Craig Boone, Cliff Briscoe (sells **That Gun**), Lt. Monroe, Jessup, Swank, Benny, Yes Man, and Vendortron (sells **Cowboy Repeater**)
  - **2D Mojave Pip-Boy Tactical Map & 5-Tab Pip-Boy 3000 (`STATS | ITEMS | DATA | MAP | RADIO`):**
    - Stylized Mojave highway map (I-15 / US-95 routes, pulsing `[Q]` quest target markers, fast travel) + selectable quest tracking in `DATA`
  - **Core FNV RPG, UMD-Safe Saves & PSP Stereo Audio:**
    - Faction Reputation titles, 8 Perks, Level-Up Skill/Perk screen, 6-limb CND & crippling, RAD / RadAway / Doctor's Bag, Weapon CND & Repair, ammo-pool reloads, 44.1 kHz stereo `pspaudio` SFX mixer, and `disc0:/` + `ms0:/` asset loading with Memory Stick saves at `ms0:/PSP/SAVEDATA/FNVPSP000/slot0.fnvsav`
  - **Testing note:** Verified with Apple Silicon host unit tests (full Act I story + ISO/CSO/ZSO round-trip verification) and cross-compiled cleanly via `pspdev` (`psp-gcc 15.2.0`, zero warnings). **Not yet tested on physical PSP hardware, PPSSPP, or full retail Steam installs** — hardware/emulator testers are very welcome!

## Roadmap
- [ ] Real PSP-2000/3000 & PPSSPP hardware testing and 30 FPS cell profiling
- [ ] Act II factions & Hoover Dam / Lucky 38 (Mr. House, NCR, Caesar's Legion, Yes Man)
- [ ] Streamed MP3/AT3 Radio New Vegas & voice line playback via `pspaudio` ring buffer
- [ ] Full retail GECK quest/dialogue scripting bytecode VM (clean-room MIPS interpreter)
- [ ] Skeletal mesh skinning (`NiSkinInstance` bone weights) & upstream `momusdigital/fnv_decomp` parity linking

## Building from Source
Requirements on Apple Silicon macOS:
- Command Line Tools (`clang`, `swiftc`)
- [`pspdev`](https://github.com/pspdev/pspdev) installed at `~/pspdev` (to rebuild `EBOOT.PBP`)
- Optional: `brew install --cask steamcmd` and `brew install ffmpeg`

```bash
./scripts/build_app.sh      # Rebuilds fnv-pipeline, EBOOT.PBP, icons & FNV PSP Builder.app
./scripts/export_release.sh # Builds & exports .app, .dmg, .zip, EBOOT.PBP & SHA256SUMS.txt
```

Note: Because `FNV PSP Builder.app` is ad-hoc signed (not notarized), right-click → **Open** on first launch if macOS Gatekeeper prompts.

## Legal
*Fallout: New Vegas* and related trademarks belong to ZeniMax Media / Bethesda Softworks / Obsidian Entertainment. PlayStation Portable (PSP) is a trademark of Sony Interactive Entertainment. This open-source project is unaffiliated with and not endorsed by any of these companies.
