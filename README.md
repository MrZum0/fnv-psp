# Fallout: New Vegas PSP (`fnv-psp`)

> **⚠️ Work In Progress (`v0.8.0` Alpha)**
> This project is an **active work in progress** — **not** yet a complete retail port of *Fallout: New Vegas* + DLCs. `v0.8.0` delivers a major visual, character, interior, UI, and story overhaul guided directly by real PPSSPP testing feedback: **mounted heads + live de-T-pose & walk-cycle animation** for retail `.pmdl` characters, **5 fully enclosed & furnished interiors** (ceilings, timber rafters, hanging lamps, sunlit windows, flush doors, and detailed furniture including **Lucky 38 Penthouse**), **western Mojave buildings + sky dome + warm desert sand**, an **authentic *Fallout: New Vegas* Mojave Amber open-bracket HUD & RobCo Pip-Boy 3000 bezel**, and **8 Act I → Act II quests** culminating with **Mr. House vs. Yes Man**!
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

## What's New & Working (`v0.8.0`)
- **Fixed Character Models — Real Heads, Live De-T-Pose & Walk Animation (`engine_gfx.c`, `engine_assets.c`, `pipeline_main.c`):**
  - **No More Headless or T-Posed Characters!** Retail FNV armor/outfit `.nif` meshes omit heads and ship in bind T-pose; `v0.8.0` separately catalogs & loads `headhuman.pmdl` (with detailed sculpted head/face + character-specific hair/hats like Boone's red 1st Recon beret, Doc Mitchell's silver hair, cowboy hats, and NCR helmets), automatically folds outstretched T-pose arms down into a natural stance, and animates legs, arms, breathing, recoil, and weapons every frame!
  - **Sliver & Fragment Rejection:** Strictly filters out `_go` ground-folded clothes, gloves, boots, hats, `1stperson` arms, and ultra-thin sliver meshes (`is_sliver` AABB check) so Doc Mitchell and Mojave NPCs always render as solid full-body characters — plus custom monowheel **Securitron rigs** for Victor, Yes Man, Primm Slimm, and Strip Securitrons!
- **5 Fully Enclosed, Furnished Interiors & Western Mojave Visuals (`engine_gfx.c`, `engine_world.c`):**
  - **Real Rooms (No More Fog Void or Floating Doors!):** **Doc Mitchell's House**, **Prospector Saloon**, **Vikki & Vance Casino**, **The Tops Casino**, and the new **Lucky 38 Penthouse** all feature 4 enclosed walls with wainscoting, ceilings with exposed timber rafters, hanging pendant lamps, glowing Mojave sunlight windows, flush framed South exit doors, and recognizable multi-part furniture (realistic retro **Vit-o-matic Vigor Tester**, exam bed with pillow & blanket, Doc's desk & lamp, saloon bar + barstools + poker tables + jukebox, Vikki & Vance vintage 1930s sedan, slot machine banks, Aces Theater stage, and **Mr. House's towering emerald CRT monitor**!).
  - **Mojave Exterior Upgrade:** Added a 3-band **Mojave sky dome + sun disc + distant red-rock canyon mesas**, fixed dark/black ground textures so desert sand renders warm golden-tan with crisp narrow I-15 / US-95 highways, and upgraded town buildings with western false-front parapets, corrugated roofs, wooden porch awnings & posts, warm windows, flush doorways, 4-legged steel water towers, and multi-arm saguaro cacti.
- **Authentic *Fallout: New Vegas* 480×272 HUD & RobCo Pip-Boy 3000 (`engine_ui.c`):**
  - Replaced clunky opaque boxes with authentic **unified Mojave Amber open hairline corner brackets**, **22-tick HP & AP bars** (with blinking V.A.T.S. AP cost preview), **integrated bottom-left Compass** with quest waypoint & actor markers, borderless top-left location/objective text, **top-center Target Actor Health Bar**, **`[ HIDDEN ] / [ CAUTION ] / [ DANGER ]`** sneak indicator, dynamic recoil crosshair, and a **RobCo Pip-Boy 3000 bezel** with bottom hardware tab LEDs & **Vault-Boy limb health silhouette**!
- **Expanded Act I → Act II Storyline (8 Quests + 26+ Iconic NPCs):**
  - *Ain't That a Kick in the Head* (Doc Mitchell + **Vit-o-matic Vigor Tester** `+6 Guns / +6 Speech` check) → *They Went That-a-Way* → *Ghost Town Gunfight* (+ Chet `Barter 28` militia leather armor `+3 DT`) → *My Kind of Town* → *One for My Baby* (**Craig Boone** `1st Recon Beret`) → *That Lucky Old Sun* (**Fantastic** at Helios One Ridge) → *Boulder City Showdown* → **Act II: *The House Always Wins* / *Wild Card: Ace in the Hole*** inside the **Lucky 38 Penthouse** (**Mr. House** vs. **Yes Man** + **Lucky 38 Laser** + **Ambassador Crocker** & **Chomps Lewis**)!
- **Walkable Mojave Open World, 15× Faster Batched Audio & Cross-Platform Builders (`v0.7.0+`):**
  - Seamless `350m × 350m` walkable Mojave Wasteland from Goodsprings to New Vegas + 5 DLC zones; pure-C MP3 fast-copy + 16-file batched parallel `ffmpeg` (`363.9 files/sec`); CLUT8 + 3-level mipmaps; Folder/`.ISO`/`.CSO`/`.ZSO` exporter; macOS, Windows x64, and Linux x64 builders + illustrated 4-page PDF guide.
  - **Testing note:** Verified with Apple Silicon macOS compilation (`clang -Werror`, `psp-gcc 15.2.0` zero warnings, `swiftc`), native Windows x64 & Linux x64 GitHub Actions CI builds + self-tests, host C unit tests (all 8 quests, Lucky 38 / Mr. House Act II, retail `headhuman.pmdl` loading, non-sliver checks, continuous Goodsprings → Strip walk), audio throughput benchmark, and 4-page PDF inspection. **Real PPSSPP testing feedback directly shaped `v0.8.0` — continued PPSSPP / PSP hardware testing is very welcome!**

## Roadmap
- [ ] Hardware `NiSkinInstance` bone-weight skeletal skinning for `.pmdl` characters
- [ ] Streamed MP3/AT3 Radio New Vegas & voice line playback via `pspaudio` ring buffer
- [ ] Hoover Dam / Caesars's Legion / NCR Camp McCarran Act III finale
- [ ] Full retail GECK quest/dialogue scripting bytecode VM (clean-room MIPS interpreter)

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
