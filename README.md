# Fallout: New Vegas PSP (`fnv-psp`)

> **⚠️ Work In Progress (`v0.3.0` Alpha)**
> This project is an **active work in progress** — **not** yet a finished or fully playable port of retail *Fallout: New Vegas* + DLCs. Porting the full game (GECK scripting VM, full Havok physics replacement, exact retail `.kf` bone curves, voice/radio streaming, and 30 FPS tuning across every cell on 333 MHz MIPS PSP hardware) is a long-term engineering effort.
>
> **🤖 AI-Powered Development Disclaimer**
> This project's code, architecture scaffold, build scripts, icon assets, and documentation are **powered by AI** (developed with AI assistance and human direction). Please review, test, and audit code carefully — especially before running on hardware or integrating upstream sources.
>
> **📖 Fully Open Source (MIT License)**
> Released under the [MIT License](LICENSE). **Zero copyrighted game assets, binaries, or proprietary data are included or distributed.** You must own a legal copy of *Fallout: New Vegas* (and any DLCs) on Steam to extract and convert game files.

A native **Apple Silicon macOS installer app (`FNV PSP Builder.app`)**, **asset optimization pipeline (`fnv-pipeline`)**, and **hybrid Sony PSP-2000/3000 engine (`EBOOT.PBP`)** inspired by:
- [`pedroh77/MacBeth`](https://github.com/pedroh77/MacBeth) — native Apple Silicon macOS packaging & Steam integration UX
- [`z2442/oot-PSP`](https://github.com/z2442/oot-PSP) — native PSP GU rendering, custom menus, control remapping & hardware targeting
- [`momusdigital/fnv_decomp`](https://github.com/momusdigital/fnv_decomp) — byte-exact *Fallout: New Vegas* 1.4.0.525 decompilation for portable game logic

---

## Project Decisions
- **Mac Host:** Apple Silicon (`arm64`, M1–M5), macOS 14+
- **Engine Architecture:** Hybrid — `fnv_decomp`-compatible game-logic ABI bridge + new PSP GU renderer
- **Release Scope:** Base game (`22380`) + all 5 major DLCs (`DeadMoney` `72730`, `HonestHearts` `72740`, `OldWorldBlues` `72750`, `LonesomeRoad` `72760`, `GunRunnersArsenal` `72840`) + optional pre-order packs
- **Controls:** Strictly **Third-Person Only** (no first-person mode, no ADS zoom), **R-Trigger = Fire**, **L-Trigger = V.A.T.S.**, Analog Nub = Move, presets inspired by *Peace Walker*, *Resistance: Retribution*, and classic TPS
- **Deliverable:** Single self-contained macOS installer (`FNV PSP Builder.app`, also packaged as `.dmg` and `.zip` in [GitHub Releases](../../releases))

## What Works Today (`v0.3.0`)
- **macOS Installer (`FNV PSP Builder.app`):**
  - Interactive **SteamCMD** launcher in Terminal (full Steam Guard support; passwords are never stored or read by the app) + local `Data/` auto-detection
  - Live PSP-2000/3000 RAM (52 MB usable) & VRAM (2 MB) budget gauges, texture/decimation/audio controls, **Cancel** button, and **Run Self-Test Fixture** mode
  - Interactive **480×272 PSP preview** with selectable HUD themes and control schemes
- **Asset Pipeline (`pipeline_core/` — C11, native `arm64`):**
  - **BSA v104 Reader & Zlib Extractor:** Extracts `.dds`, `.nif`, `.kf`, `.wav`, `.mp3`, `.ogg`
  - **DDS → Swizzled `.ptex`:** Decodes DXT1/3/5 & RGB(A), box-downscales to power-of-two budgets, packs 16/32-bit PSP formats, applies **16-byte × 8-row PSP GE hardware swizzling**
  - **NIF v20.2.0.7 → `.pmdl` & `.kf` → `.panm`:** Decimates `NiTriShapeData`/`NiTriStripsData` via spatial clustering, extracts **real embedded diffuse texture paths** (`textures\...\*.dds`), and bakes `.panm` keyframe clips from `NiControllerSequence`/`NiTransformData`
  - **TES4 ESM Parser (Base + 5 DLCs):** Emits `world_index.pidx`, `strings.ptxt`, `cell_refs.pref` (`REFR`/`ACHR`/`ACRE`), `world_assets.pmap` (`FormID → .pmdl`), and `dialogue.pdlg` (`DIAL`/`INFO`/`CTDA` skill checks + `QUST` `CNAM`/`NNAM` logs)
  - **Parallel Audio Optimizer:** `posix_spawn` 8-worker `ffmpeg -nostdin` pool with 15s per-file timeout, symlink-loop protection, and skip-existing resume
- **Hybrid PSP Engine (`psp_engine/` → `EBOOT.PBP`):**
  - Targets PSP-2000/3000 (`MEMSIZE=1`, 333 MHz CPU / 166 MHz bus, embedded `ICON0.PNG`)
  - **16-slot LRU PSP EDRAM texture cache** + frustum-culled `.pmdl` rendering with embedded `.ptex` textures
  - **Havok Replacement v1:** Capsule/AABB sliding collision, jump gravity, and ray-AABB cover line-of-sight blocking
  - **Authentic FNV-Style 480×272 UI:** Title screen, scrolling compass with bearing-accurate enemy pips, bracketed segmented `HP`/`AP` bars, **3D-projected V.A.T.S. brackets**, **typewriter NPC dialogue with live skill checks**, and **4-tab Pip-Boy 3000 (`STATS | ITEMS | DATA | MAP`)** with DLC fast-travel palettes
  - **Note on testing:** Verified on Apple Silicon host unit tests and compiled cleanly via `pspdev` (`psp-gcc 15.2.0`). **Not yet verified on physical PSP hardware, PPSSPP, or full retail Steam installs** — contributors with hardware or emulators are very welcome to test and open issues/PRs!

## Roadmap
- [ ] Exact per-bone quaternion/translation curve decoding for all retail `.kf` animation blocks
- [ ] Full `cell_refs.pref` multi-mesh cell instantiation & static lighting per cell
- [ ] PSP audio streaming ring buffer (`pspaudio` + MP3/AT3 playback)
- [ ] Clean-room MIPS GECK quest/dialogue scripting VM
- [ ] Upstream `momusdigital/fnv_decomp` parity linking & 30 FPS hardware profiling

## Building from Source
Requirements on Apple Silicon macOS:
- Command Line Tools (`clang`, `swiftc`)
- [`pspdev`](https://github.com/pspdev/pspdev) installed at `~/pspdev` (to rebuild `EBOOT.PBP`)
- Optional: `brew install --cask steamcmd` and `brew install ffmpeg`

```bash
# Build FNV PSP Builder.app (rebuilds fnv-pipeline, EBOOT.PBP, icons & ad-hoc signs)
./scripts/build_app.sh

# Build & export .app, .dmg, .zip, standalone EBOOT.PBP, and SHA256SUMS.txt
./scripts/export_release.sh
```

Note: Because `FNV PSP Builder.app` is ad-hoc signed (not notarized), right-click → **Open** on first launch if macOS Gatekeeper prompts.

## Repository Layout
```text
fnv-psp/
├── common/fnvpsp_formats.h     # Shared binary formats (.ptex, .pmdl, .pidx, .ptxt, .pref, .pmap, .pdlg, .panm)
├── fnv_decomp_bridge/          # Hybrid ABI seam & sync script for momusdigital/fnv_decomp
├── pipeline_core/              # Native arm64 C11 CLI (BSA, DDS, NIF/KF, ESM, parallel ffmpeg, profiles)
├── psp_engine/                 # MIPS Allegrex PSP GU engine -> EBOOT.PBP (333 MHz, MEMSIZE=1)
├── macos_app/                  # SwiftUI Apple Silicon installer sources & icon assets
├── scripts/                    # build_app.sh, export_release.sh, make_icons.py, sync_fnv_decomp.sh
└── tests/                      # Host unit tests (VATS, physics/LOS, dialogue, PMAP/PDLG/PREF/PMDL/PANM)
```

## Legal
*Fallout: New Vegas* and related trademarks belong to ZeniMax Media / Bethesda Softworks / Obsidian Entertainment. PlayStation Portable (PSP) is a trademark of Sony Interactive Entertainment. This open-source project is unaffiliated with and not endorsed by any of these companies.
