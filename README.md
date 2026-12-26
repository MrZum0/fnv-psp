# Fallout: New Vegas PSP (`fnv-psp`)

> **⚠️ Work In Progress (`v0.4.0` Alpha)**
> This project is an **active work in progress** — **not** yet a complete retail port of *Fallout: New Vegas* + DLCs. `v0.4.0` moves beyond a single-room demo by adding real interior/exterior door transitions, multi-mesh `cell_refs.pref` streaming, active enemy combat with limb damage, FNV Factions/Perks/Level-Up/Barter/CND/Repair, Memory Stick Save/Load, real `.kf` quaternion curve decoding, and a `pspaudio` stereo SFX mixer.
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

## What Works Today (`v0.4.0`)
- **macOS Installer (`FNV PSP Builder.app`):**
  - Interactive **SteamCMD** launcher in Terminal (full Steam Guard support; passwords are never stored) + local `Data/` auto-detection
  - Live PSP-2000/3000 RAM (52 MB usable) & VRAM (2 MB) budget gauges, texture/decimation/audio controls, **Cancel** button, **480×272 PSP preview**, and **Run Self-Test Fixture** mode
- **Asset Pipeline (`pipeline_core/` — C11, native `arm64`):**
  - **BSA v104 Reader & Zlib Extractor:** Extracts `.dds`, `.nif`, `.kf`, `.wav`, `.mp3`, `.ogg`
  - **DDS → Swizzled `.ptex`:** Decodes DXT1/3/5 & RGB(A), power-of-two box downscaler, 16-byte × 8-row PSP GE hardware swizzling
  - **NIF v20.2.0.7 → `.pmdl` & Real `.kf` Quaternion Decoder → `.panm`:** Spatial-clustering decimation, **embedded diffuse texture path extraction**, and real binary **`NiTransformData` quaternion + translation keyframe decoding** into `.panm`
  - **TES4 ESM Parser (Base + 5 DLCs):** Emits `world_index.pidx`, `strings.ptxt`, `cell_refs.pref` (including **`XTEL` teleport doors**), `world_assets.pmap` (`FormID → .pmdl` incl. `DOOR`), and `dialogue.pdlg` (`DIAL`/`INFO`/`CTDA` skill checks + `QUST` `CNAM`/`NNAM` logs)
  - **Parallel Audio Optimizer:** `posix_spawn` 8-worker `ffmpeg -nostdin` pool with 15s timeout, symlink-loop protection, and skip-existing resume
- **Hybrid PSP Engine (`psp_engine/` → `EBOOT.PBP`, 15 MIPS modules):**
  - **World & Interiors:** Multi-mesh `cell_refs.pref` streaming (`24` `.pmdl` cache slots, `16`-slot LRU EDRAM `.ptex` cache) + interactive exterior/interior doors (**Goodsprings ↔ Prospector Saloon**) + DLC fast-travel palettes
  - **Original FNV RPG Loop:** Faction Reputation (Fame/Infamy & authentic FNV titles), **8 Perks** (*Toughness*, *Action Boy*, *Bloody Mess*, *Swift Learner*, *Commando*, *Rapid Reload*, *Educated*, *Confirmed Bachelor*), interactive **Level-Up Skill Point & Perk Screen**, **6-limb CND & Crippling**, **RAD / RadAway / Doctor's Bag**, **Weapon CND & Repair**, and **ammo-pool reloading**
  - **Multi-Character Cast & Barter:** **Victor**, **Doc Mitchell** (Doctor heal + Medicine check), **Chet** & **Trudy** (live **Barter Trade Screen** scaled by Barter skill), **Sunny Smiles** (Guns check), plus active enemy return fire with red tracers & cover LOS
  - **Memory Stick Persistence & PSP Audio:** Binary save/load (`slot0.fnvsav` with Title `CONTINUE` & Pause `SAVE/LOAD`) + **44.1 kHz stereo `pspaudio` background SFX mixer thread**
  - **5-Tab Pip-Boy 3000 (`STATS | ITEMS | DATA | MAP | RADIO`)** + scrolling Mojave compass + 3D-projected V.A.T.S. brackets
  - **Testing note:** Verified with Apple Silicon host unit tests and cross-compiled cleanly via `pspdev` (`psp-gcc 15.2.0`, zero warnings). **Not yet tested on physical PSP hardware, PPSSPP, or full retail Steam installs** — hardware/emulator testers are very welcome!

## Roadmap
- [ ] Real PSP-2000/3000 & PPSSPP hardware testing and 30 FPS cell profiling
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
