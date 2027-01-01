# Fallout: New Vegas PSP (`fnv-psp`)

> **⚠️ Work In Progress (`v2.0.0-alpha.1` Clean-Slate Rebuild)**
>
> **Thanks to everyone who's been taking a look at this project, as you can tell, it is very early days but I do intend to stick with this project. That said, the completed port will definitely take significant time, between AI token limitations and my own time being taken up by university, I don't think this project will be completed before March/April, at the earliest. But rest assured, I will stick with the project and go as far as I can with the hardware, hopefully some full implementation of the game, its story, world, DLC, etc.**
>
> This project is an **active work in progress** aiming to be **as close to a 1:1 port of *Fallout: New Vegas* (v1.4.0.525) + all 5 major DLCs as possible on Sony PSP-2000/3000 hardware** (and macOS PPSSPP). `v2.0.0-alpha.1` is a **complete clean-slate rebuild from scratch** (the legacy `v0.1`–`v0.21.1` codebase is archived intact on branch [`legacy-v0`](../../tree/legacy-v0)), designed from the ground up to permanently eliminate the `v0.21` boot black screen, hardcoded proxy rooms, wrong texture/Vault 101 heuristics, NPC rigging glitches, opaque foliage cards, black terrain seams, and FAT32 loose-file stalls!
>
> **🤖 AI-Powered Development Disclaimer**
> This project's code, architecture, build scripts, icon assets, PDF manual, and documentation are **powered by AI** (developed with AI assistance and human direction). Please review, test, and audit code carefully — especially before running on hardware or integrating upstream sources.
>
> **📖 Fully Open Source (MIT License)**
> Released under the [MIT License](LICENSE). **Zero copyrighted game assets, binaries, or proprietary data are included or distributed.** You must own a legal copy of *Fallout: New Vegas* (and any DLCs) on Steam/GOG to extract and convert game files.

A cross-platform **macOS (Apple Silicon) / Windows (x64) / Linux (x64) builder GUI**, **portable C11 retail asset compiler (`fnv-pipeline`)**, **Hybrid `<1.8 GB` UMD ISO/CSO/ZSO exporter (`psp_image_export.py`)**, **illustrated 4-page Controls Guide PDF ([docs/FNV_PSP_Controls_Guide.pdf](docs/FNV_PSP_Controls_Guide.pdf))**, and **clean-slate hybrid Sony PSP-2000/3000 engine (`EBOOT.PBP`)** inspired by:
- [`pedroh77/MacBeth`](https://github.com/pedroh77/MacBeth) — native Apple Silicon macOS packaging & Steam integration UX
- [`z2442/oot-PSP`](https://github.com/z2442/oot-PSP) — native PSP GU rendering, custom menus, control remapping & hardware targeting
- [`momusdigital/fnv_decomp`](https://github.com/momusdigital/fnv_decomp) — *Fallout: New Vegas* 1.4.0.525 decompilation for portable game logic
- [`slaterain/nv-rs`](https://github.com/slaterain/nv-rs) & [`AndrewAltimit/rust-psp`](https://github.com/AndrewAltimit/rust-psp) — audited `no_std` Rust MIPS2 core (`mipsel-sony-psp`) behind our `EABI32 ↔ O32` trampoline
- [`hobbo91/ReSA-PSP-DX`](https://github.com/hobbo91/ReSA-PSP-DX) — open-world PSP streaming, horizon fog & live performance telemetry
- **PSP Hardware & Media Engine References:** [`TheMrIron2/psp-survival-guide`](https://themriron2.github.io/psp-survival-guide/optimisation.html), [`mcidclan/psp-media-engine-custom-core`](https://github.com/mcidclan/psp-media-engine-custom-core), [`mcidclan/psp-media-engine-mist`](https://github.com/mcidclan/psp-media-engine-mist), [`mcidclan/psp-undocumented-sorcery`](https://github.com/mcidclan/psp-undocumented-sorcery) (`edram-0x400000`), plus cross-hardware FNV port research (`fnv_decomp_psvita_port`, `FNV-NX`, `Fallout_Android`, `FNV-iOS-Shim`, `Fallout-NV-MacOS`, `NVForever`, `mojave-ci`).

---

## Project Decisions
- **Desktop Builders:** **Apple Silicon macOS** (`FNV PSP Builder.app` / `.dmg` / `.zip`), **Windows x64** (`FNV-PSP-Builder.exe` + `fnv-pipeline.exe`), and **Linux x64** (`FNV-PSP-Builder.sh` + native `fnv-pipeline`) — prebuilt packages in [GitHub Releases](../../releases)
- **Engine Architecture:** Clean-slate modular hybrid (`<320` lines per `.c` file) — FormID-driven `fnv_decomp` ABI + audited `no_std` Rust MIPS2 core + boot-first safe PSP GU renderer
- **Release Scope:** Base game (`22380`) + all 5 major DLCs (`DeadMoney` `72730`, `HonestHearts` `72740`, `OldWorldBlues` `72750`, `LonesomeRoad` `72760`, `GunRunnersArsenal` `72840`)
- **Controls:** Strictly **Third-Person Only** (no first-person mode, no ADS zoom), **R-Trigger = Fire**, **L-Trigger = V.A.T.S.**, Analog Nub = Move — full illustrated guide in [`docs/FNV_PSP_Controls_Guide.pdf`](docs/FNV_PSP_Controls_Guide.pdf)

## What's New in the Clean-Slate `v2.0.0-alpha.1` Rebuild
- **Guaranteed Boot-First Display (Zero Black Screen):** `engine_boot_sequence()` opens 480×272 `GU_DIRECT` (alternating **2×1 MiB** display lists) and renders a live Mojave Amber boot/diagnostic console on **Frame 0** before touching storage, AV modules, eDRAM checks, or asset packs. Launching `EBOOT.PBP` without `data/` shows a clear on-screen diagnostic notice instead of a silent crash.
- **CFW-Safe 2/4 MiB eDRAM & Safe VFPU/Texture Pool:**
  - Completely eliminates user-mode `pspSdkLoadStartModule(..., PSP_MEMORY_PARTITION_KERNEL)` (which returned `0x80020149` on 6.60/6.61 CFW and caused launch black screens).
  - Auto-detects 4 MiB hardware eDRAM safely via `sceGeEdramGetSize()` (works automatically on PPSSPP and on real PSP-2000/3000 CFW when companion `fnv_edram.prx` is enabled via `seplugins/game.txt` or ARK-4 `PLUGINS.TXT` — add `game, ms0:/PSP/GAME/FNVPSP/fnv_edram.prx, on`), falling back seamlessly to 2 MiB VRAM otherwise.
  - Confines custom VFPU assembly strictly to scratch Matrix 4 (`M400–M700`, never touching `libpspgum` `M000–M300`) and uses safe `memcpy()` for all EDRAM uploads.
- **True Retail-Data-First Asset Compiler (`pipeline_core/`):**
  - Zero filename-substring texture/outfit heuristics and zero hardcoded proxy rooms!
  - Parses `FalloutNV.esm` + all 5 DLC ESMs by FormID, including **`ARMO` `MODS` → `TXST`** alternate texture overrides (fixing Vault 21 jumpsuits rendering as leftover FO3 Vault 101!), `LTEX`/`TXST` 1-pass pre-baked blended `LAND` exterior terrain tiles (zero black road seams, full 30 FPS), `NiSkinData` top-2 normalized weights + `1stperson`/`MeatCap` stripping (fixing melted-cone NPCs & wing shards), `NiAlphaProperty` threshold + `NiStencilProperty` double-sided foliage, `kf_compiler.c` `.kf` → `.panm` retargeting, and concave static collision triangles.
  - Packs all cells, models, textures, animations, and ~65,000+ voice lines into **16-byte-aligned indexed `.ppak` / `.pvpk` archive packs** (eliminating 100k loose FAT32 files).
- **Audited `no_std` Rust MIPS2 Core (`psp_rust_core/`):** `8/8` O32 symbols verified with `0` undefs and `0` double-precision FPU ops, adding **4-iteration concave capsule-vs-triangle collision** (`collide.rs`) so interiors like Doc Mitchell's House are walkable through walls and doorways without outer-AABB trapping.
- **Hybrid `<1.8 GB` UMD `.ISO`/`.CSO`/`.ZSO` + Auto-Mounted `ms0:/` Sidecar Packs:** Folder export (`ms0:/PSP/GAME/FNVPSP/`) stays 100% self-contained; whenever an `.ISO`/`.CSO`/`.ZSO` export exceeds 1.75 GiB, `psp_image_export.py` automatically produces a bootable `<1.8 GB` core disc image plus an `ms0:/PSP/GAME/FNVPSP/packs/` sidecar folder for full 5-DLC & 65k-voice archives mounted transparently by `pak_vfs.c`.
- **All-in-One Gameplay & Audio:** Strictly Third-Person Only (R = Fire, L = V.A.T.S.), Doc Mitchell 3-page CharGen, 13 skills, 16 Perks, Dr. Usanagi's 9 Endurance-capped Implants, all 8 Companions + Companion Wheel, all 7 minigames (Lockpick, Hack, Craft, Blackjack, Roulette, Slots, Caravan), Swimming + `O2`, 24h Day/Night + Wait + Weather + Radiant AI, Act I–III + 5 DLCs + Ending Slideshow, 6 Radio stations + real DJs + 9 Dynamic Scores, 408 B RAM `voice_index.pvox`, MPEG-2 `.mps` + `.mp3` cutscenes, and FormID Save v2 + World Memory.

## 1:1 Port Roadmap (`v2.0.0-alpha.1` → `v1.0.0`)
See [`docs/ROADMAP.md`](docs/ROADMAP.md) for the complete 1:1 parity scorecard:
- [x] **`v2.0.0-alpha.1`** — Clean-slate retail-data-first rebuild: Frame-0 boot console, CFW-safe 2/4 MiB eDRAM, audited Rust MIPS2 core + concave collision, `MODS`→`TXST` + `LAND` + `NiSkinData` + `NiAlphaProperty` + `.kf` compiler, `.ppak`/`.pvpk` packs, Hybrid `<1.8 GB` UMD exporter, full all-in-one RPG/5-DLC/audio engine, and cross-platform builders
- [ ] **`v2.1.0`** — Retail FaceGen `.egm`/`.tri` morphs & `.lip` lip-sync, full multi-cell DLC sub-worlds, companion inventory UI, ~120+ weapons & ~88 perks
- [ ] **`v2.2.0`** — Multi-cell Vaults 3/11/19/22/34 & Nellis/McCarran interiors, ~75+ retail side quests & hardware-validated `mcidclan` MIST/VME modules
- [ ] **`v1.0.0`** — Native `fnv_decomp` + clean-room GECK `SCPT`/`CTDA`/`DIAL`/`INFO` bytecode VM running every retail script at certified 30 FPS on PSP-2000/3000

## Building from Source

### macOS (Apple Silicon)
Requirements: Command Line Tools (`clang`, `swiftc`), [`pspdev`](https://github.com/pspdev/pspdev) at `~/pspdev`, Rust nightly (`mipsel-sony-psp`), optional `brew install --cask steamcmd` & `brew install ffmpeg`.
```bash
./scripts/build_app.sh      # Rebuilds fnv-pipeline, Rust core, EBOOT.PBP, fnv_edram.prx, PDF & FNV PSP Builder.app
./scripts/export_release.sh # Exports .app, .dmg, .zip, EBOOT.PBP, fnv_edram.prx, PDF & SHA256SUMS.txt
```

### Linux (x64 / arm64)
```bash
./scripts/build_linux.sh    # Builds native fnv-pipeline, runs --self-test & packages FNV-PSP-Builder-Linux.tar.gz
python3 desktop_builder/fnv_psp_builder.py
```

### Windows (x64)
```powershell
.\scripts\build_windows.ps1 # Compiles fnv-pipeline.exe, builds FNV-PSP-Builder.exe & packages Windows-x64.zip
```

## Legal
*Fallout: New Vegas* and related trademarks belong to ZeniMax Media / Bethesda Softworks / Obsidian Entertainment. PlayStation Portable (PSP) is a trademark of Sony Interactive Entertainment. This open-source project is unaffiliated with and not endorsed by any of these companies.
