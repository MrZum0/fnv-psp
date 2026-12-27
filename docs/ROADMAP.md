# Fallout: New Vegas PSP (`fnv-psp`) — Full Project Roadmap & Original-Game Gap Analysis

> **⚠️ Work In Progress (`v0.12.0` Alpha) — Fully Open Source (MIT) — AI-Powered Development**
> This document is the living master roadmap and complete feature-gap audit between the current Sony PSP-2000/3000 hybrid Rust+C engine (`v0.12.0`) and the complete retail *Fallout: New Vegas* (v1.4.0.525) + all 5 major DLCs (*Dead Money*, *Honest Hearts*, *Old World Blues*, *Lonesome Road*, *Gun Runners' Arsenal*).
>
> **Reference Projects & Inspiration:** [`pedroh77/MacBeth`](https://github.com/pedroh77/MacBeth), [`z2442/oot-PSP`](https://github.com/z2442/oot-PSP), [`momusdigital/fnv_decomp`](https://github.com/momusdigital/fnv_decomp), [`slaterain/nv-rs`](https://github.com/slaterain/nv-rs) (Rust FNV architecture), [`AndrewAltimit/rust-psp`](https://github.com/AndrewAltimit/rust-psp) (`mipsel-sony-psp` `no_std` Rust + VFPU/ME reference), and [`hobbo91/ReSA-PSP-DX`](https://github.com/hobbo91/ReSA-PSP-DX) (vast open-world PSP streaming, presets & performance telemetry).
>
> **Locked PSP Hardware & Design Invariants:**
> - **Target Hardware:** Sony PSP-2000/3000 (333 MHz MIPS, 64 MB RAM via `MEMSIZE=1`, 2 MB EDRAM VRAM, 480×272 LCD, smooth **30 FPS**).
> - **Controls:** Strictly **Third-Person Only** (no first-person mode, no ADS zoom), **R-Trigger = Fire**, **L-Trigger = V.A.T.S.**, Analog Nub = Move.
> - **Zero Copyrighted Assets:** All retail game data is supplied legally by the user via SteamCMD or local install and converted on-device by `fnv-pipeline`.

---

## What Is Implemented Today (`v0.12.0`)

| System | Status in `v0.12.0` |
|---|---|
| **`NiNode` Submesh Baking, Zero T-Posing & Distinct NPCs** | Real NIF `NiNode` scene-graph world transforms & `MeatCap`/`Gore`/`PipBoyOn` submesh filtering (`nif_tool.c`), runtime outlier-trimmed bounds & shard clipping (`engine_assets.c`), bulletproof Rust `+74°/-72°` de-T-pose skinning (`cull.rs`), forearm-mounted Pip-Boy 3000, fitted hair caps & 6 distinct NPC outfit archetypes |
| **High-Detail Environment, Subtle Fog & Seamless Sky** | `256px` world/char CLUT8 + `70–80%` mesh fidelity; gabled western buildings (4-pane shuttered windows, porch stairs/railings, chimneys & coolers), ribbed Saguaro cacti, detailed Securitron Victor, sculpted multi-part horizon landmarks, subtle Mojave fog (`52m–134m` BALANCED, up to `250m` HORIZON), dual-ring outer desert skirt & 32-segment dual-mountain sky dome |
| **Authentic 12-Quest Multi-Objective & Branching System** | Split-pane Pip-Boy `DATA` quest log (`[X]`/`[ ]`/`[-]`/`(OPT)` objectives, ESM FormIDs & `dialogue.pdlg` `QUST` hydration), true FNV choices (*Ghost Town Gunfight* vs *Run Goodsprings Run*, *Primm Slimm* vs *NCR Law*, *HELIOS Grid* vs *ARCHIMEDES II*, *Come Fly With Me*, *Back in the Saddle*, *Ring-a-Ding-Ding!*, *Lucky 38*, *Hoover Dam/The Fort*) + exact 28-hub compass & map waypoints |
| **ESM `LAND` Heightmaps, `.bik` Cutscenes & Streamed Radio** | Parses `FalloutNV.esm` `LAND` `VHGT` `33×33→9×9` heightmaps (`mojave_land.plnd`), transcodes retail `.bik` videos to `480×272` PSP MP4s, and streams WAV/ambient Radio New Vegas & Mojave Music Radio on the 44.1 kHz PSP audio thread |
| **`no_std` Rust PSP Core (`psp_rust_core/`)** | Genuine `no_std` Rust core (`psp_rust_core`, MIT, zero external deps) cross-compiled directly to **`mipsel-sony-psp`** (`-Z build-std=core`), build-time audited (`prepare_rust_psp_obj.py`), and linked into `EBOOT.PBP` behind a MIPS EABI32↔O32 trampoline (`rust_o32_trampoline.S`) — accelerating batch frustum culling, single-pass `44×44` terrain+road evaluation, non-aliasing `.pmdl` limb skinning, O(1) spatial sector streaming & `nv-rs`-inspired FNV ballistics |
| **Vast Open World & ReSA-PSP-DX Streaming** | Continuous **`1,400m × 1,400m` Mojave Wasteland** with **28 connected locations** (adding Hoover Dam, The Fort, Camp McCarran, Nellis AFB, Camp Golf, Black Mountain Radio, Hidden Valley BoS, Camp Forlorn Hope, Nelson, Camp Searchlight, Cottonwood Cove, Red Rock & Jacobstown), **2-neighbor seamless pre-streaming**, **in-between roadside ruins/pylons**, **480m Distant Mega-Landmark Horizon Skyline** (Lucky 38, HELIOS One, Dinky, Hoover Dam, Ranger Statues, Black Mountain beacon, REPCONN), 4 DLC worlds & 5 enclosed furnished interiors |
| **ReSA-PSP-DX Graphics Presets & Perf Monitor** | 4 live draw-distance presets (`LOW 45m`, `BALANCED 60m`, `HIGH 78m`, `HORIZON 96m`), live **`[L+R+SELECT]` Performance Monitor** (`CPU ms`, Sector `(gx,gz)`, Hub `#/28`, Skyline LODs, Props Visible/Culled %, VRAM KB, `64MB RAM`) |
| **Live Ammo Subtypes, Armor, Weapons & RPG** | Full-mag Reload swaps FNV Ammo Subtypes (`STD`, `HP 1.75×`, `AP -15DT`, `OC 1.25×`, `MC 1.5×/-10DT`) with `[DT SHIELDED]` feedback; all **13 original FNV skills**, S.P.E.C.I.A.L., 8 Perks, Difficulty (`Normal`/`Hard`/`Very Hard`), Hardcore (`H2O`/`FOD`), `2.0×` Sneak Crits, V.A.T.S., **8 Iconic FNV Armors** + **5 Headgears** + **Pip-Boy 3000 wrist** & **10 FNV Weapons** |
| **Opening Cutscene & 4-Slot Saves** | Widescreen 2.35:1 3D opening (*"War. War never changes..."* + Benny's Goodsprings Cemetery ambush) + 4-slot persistent Save/Load (`AUTOSAVE` + `SLOT 1..3`, v3) with auto-saves |
| **Asset Pipeline & Cross-Platform Builders** | Native Apple Silicon macOS (`.app`/`.dmg`), Windows x64 (`.exe`), and Linux x64 builders; SteamCMD, BSA v104, DDS→CLUT8 (`256px` char/UI, opaque diffuse alpha fix), NIF→`.pmdl` (`75%` char fidelity), ESM→`.pidx`/`.pref`/`.pmap`, 15× faster batched audio, Folder/ISO/CSO/ZSO exporter & 4-page PDF Controls Guide |

---

## Complete Original-Game Gap Analysis (Every Element Not Yet Implemented)

Below is a systematic audit of **every single gameplay, story, world, graphics, audio, and engine system** in original *Fallout: New Vegas* + all 5 DLCs that is still missing or only partially implemented, mapped to future development milestones.

### 1. Main Story Campaign & All 4 Faction Endings
- **Missing Act II Faction Questlines:**
  - *Mr. House*: *The House Always Wins II–VII* (Securitron Vault at The Fort, Boomers, Omertas, Brotherhood of Steel destruction, President Kimball protection).
  - *NCR*: *Things That Go Boom*, *Kings' Gambit*, *For the Republic, Part 2*, *You'll Know It When It Happens* (Hoover Dam assassination defense).
  - *Caesar's Legion*: *Render Unto Caesar*, *Et Tumor, Brute?*, *Arizona Killer* (Fort arena, Legate's Camp, Cottonwood Cove ferry).
  - *Yes Man (Independent)*: *Wild Card: Side Bets*, *Wild Card: Change in Management*, *Wild Card: Finishing Touches* (El Dorado Substation power routing).
- **Missing Act III Finale & Ending Slideshow:**
  - *Second Battle of Hoover Dam* (*Eureka!*, *All or Nothing*, *No Gods, No Masters*, *Veni, Vidi, Vici*) — full multi-stage dam exterior/interior assault + Legate Lanius / General Oliver confrontation (combat or Speech 100 resolution).
  - Narrated multi-slide Ending Epilogue dynamically generated from faction, companion, town, and DLC flags.

### 2. Full Mojave Side Quests & Unmarked Quests (~75+ Quests)
- **Goodsprings / Primm / Outpost / Nipton:** *Run Goodsprings Run* (evil Powder Ganger branch), *ED-E My Love*, *Can You Find It in Your Heart?*, *Keep Your Eyes on the Prize*, *Cold, Cold Heart*, *Booted*, *Wheel of Fortune* (Camp Searchlight).
- **Novac / REPCONN / Helios / Nelson / Forlorn Hope:** Full *Come Fly With Me* (Bright Brotherhood ghoul rocket launch & Nightkin basement), full *That Lucky Old Sun* (Archimedes II orbital laser vs. Strip/Freeside power routing), *Restoring Hope*, *We Are Legion*, *Back in Your Own Backyard*.
- **Freeside & Strip Casinos:** *G.I. Blues* (The Kings), *Wang Dang Atomic Tango* (Atomic Wrangler & Fisto), *Debt Collector*, *High Times*, *Beyond the Beef* (Ultra-Luxe White Glove Society), *How Little We Know* (Gomorrah Omertas), *Talent Pool* (The Tops), *The Moon Comes Over the Tower*.
- **Major Faction & Vault Quests:** *Volare!* (Boomers B-29 bomber salvage at Lake Mead), *Still in the Dark* & *Eyesight to the Blind* (Brotherhood of Steel Hidden Valley), *Oh My Papa* (Great Khans Red Rock Canyon), *Three-Card Bounty*, *There Stands the Grass* (Vault 22), *I Put a Spell on You* (Camp McCarran spy), *Hard Luck Blues* (Vault 34), *Guess Who I Saw Today* (Jacobstown), *Bleed Me Dry* (The Thorn), *The Legend of the Star* (50 Sunset Sarsaparilla Star Caps & Festus).

### 3. Companions & Companion Wheel (8 Full Companions)
- **8 Recruitable Companions** with active follower AI, pathfinding, combat styles, carry inventory, and personal loyalty quests:
  1. **Craig Boone** (*I Forgot to Remember to Forget*)
  2. **ED-E** (*ED-E My Love*)
  3. **Veronica Santangelo** (*I Could Make You Care*)
  4. **Rose of Sharon Cassidy (Cass)** (*Heartache by the Number*)
  5. **Arcade Gannon** (*For Auld Lang Syne* — Enclave Remnants!)
  6. **Raul Tejada** (*Old School Ghoul*)
  7. **Lily Bowen** (*Lily and Leo*)
  8. **Rex** (*Nothin' But a Hound Dog*)
- **8-Slice PSP Companion Wheel UI:** Wait/Follow, Melee/Ranged, Aggressive/Passive, Talk, Open Inventory, Use Stimpak, Back Up, Companion Perks (1 humanoid + 1 non-humanoid simultaneously).

### 4. All 5 Major DLC Full Campaigns & Mechanics
- **Dead Money (`DeadMoney.esm`):** Sierra Madre Villa, Police Station, Clinic, Salida del Sol, Puesta del Sol, Gala Event belltower trigger, Sierra Madre Casino & Vault; **Explosive Bomb Collar** (radios/speakers proximity beep & detonation), **Toxic Cloud** DoT, **Ghost People** (must cripple/dismember limbs to kill), invincible **Hologram** security + emitters, Sierra Madre Vending Machines & Chips, 3 DLC companions (Dean Domino, Christine, Dog/God), and the 37 Gold Bars Vault finale.
- **Honest Hearts (`HonestHearts.esm`):** Full Zion Canyon vertical canyon & river worldspace, Happy Trails caravan ambush, Joshua Graham, Daniel, Follows-Chalk, Waking Cloud, White Legs war camps, dynamic Zion rainstorms, Survivalist's Caches & Randall Clark terminal lore, *Flight from Zion* vs. *Crush the White Legs*.
- **Old World Blues (`OldWorldBlues.esm`):** Full Big MT Crater worldspace (X-2, X-8, X-13, Higgs Village, Y-17, Forbidden Zone), Think Tank brain-removal intro & dialogue, **The Sink** player home with all 9 upgradeable AI personalities (Toaster, Muggy, Biological Research Station, Auto-Doc, Book Chute, Light Switches), Cyberdogs, Lobotomites, Nightstalkers, Y-17 Trauma Override Harnesses, Dr. Mobius & Giant Robo-Scorpion, Sonic Emitter & Stealth Suit Mk II.
- **Lonesome Road (`LonesomeRoad.esm`):** Hopeville, Ashton, High Road, Boxwood Hotel, Courier's Mile & Ulysses' Temple; ED-E Clone upgrades, **Laser Detonator** nuclear warhead blasts, Marked Men, Tunnelers, Deathclaw matriarchs, Ulysses confrontation & final missile targeting choice (NCR / Legion / Both / Cancel).
- **Gun Runners' Arsenal (`GunRunnersArsenal.esm`):** All 27 unique weapons (*Medicine Stick*, *Paciencia*, *Esther*, *Sleepytyme*, *MF Hyperbreeder Alpha*, *Gehenna*, *Two-Step Goodbye*, *Bozar*, *Smitty Special*), 40+ GRA weapon mods, exotic ammo types (Dragon's Breath, Coin Shot, Tiny Tots, Plasma Spaz cells), and 1★/2★/3★ GRA Challenges.

### 5. Full Mojave Open World (~187 Locations), Interior Cells & Living World
- **Real ESM Terrain Heightmap Streaming (`LAND`):** Extract actual `33×33` vertex heightmaps, vertex colors, and 4-layer ground splat masks directly from `FalloutNV.esm` `WRLD`/`LAND` records so the PSP renders the **authentic Mojave topography** (Black Mountain, Red Rock Canyon, Lake Mead, Hoover Dam, Cottonwood Cove, Jacobstown pines, Nellis AFB, Quarry Junction, Camp McCarran, Westside, North Vegas, Freeside 2 zones, Strip 3 zones, Vaults 3/11/19/21/22/34, Ranger Stations Alpha–Foxtrot, caves & bunkers).
- **Hundreds of Enterable Interiors:** Seamless door-to-door `XTEL` cell loading for every saloon, casino floor, motel room, vault wing, NCR tent, sewer, and cave directly from `cell_refs.pref`.
- **Dynamic 24-Hour Day/Night Cycle & Weather:** Real Mojave sunrise/noon/sunset/starry-night sky palette, dynamic directional sun/moon lighting, Wait/Sleep time-advancement UI, Pip-Boy Flashlight (`[HOLD SELECT/CIRCLE]`), and regional weather (Mojave dust storms, Zion rain, Sierra Madre crimson cloud).
- **Swimming, Water & Radiation Zones:** Lake Mead, Colorado River, Zion rivers, Vault 34 flooded reactor, Cottonwood Crater & Searchlight radiation pockets.
- **NPC Daily AI Schedules (Radiant AI):** Merchants opening/closing shops, NPCs sleeping in beds, patrolling NCR/Legion/Fiend squads, dynamic faction skirmishes, and wildlife territorial behavior (Cazadores, Deathclaws, Nightstalkers, Bark Scorpions, Bighorners, Brahmin, Mole Rats, Fire Geckos).

### 6. Full Original RPG, Combat, Crafting, Crime & Minigame Systems
- **Character Creation:** Full Doc Mitchell S.P.E.C.I.A.L. point allocator (40 pts), Rorschach personality questionnaire, 3 Tag Skills, and 2 Traits (*Wild Wasteland*, *Four Eyes*, *Built to Destroy*, *Trigger Discipline*, *Fast Shot*, *Good Natured*, *Kamikaze*, *Small Frame*, *Skilled*, etc.).
- **Complete Perk & Challenge Trees:** All ~88 original base + DLC Perks with level, S.P.E.C.I.A.L., and skill prerequisites (e.g., *Jury Rigging*, *Meltdown*, *Grim Reaper's Sprint*, *And Stay Back!*, *Better Criticals*, *Cowboy*, *Grunt*, *Hand Loader*, *Animal Friend*, *Black Widow / Confirmed Bachelor*, *Terrifying Presence*) + Challenges granting bonus XP & perks.
- **Lockpicking & Terminal Hacking Minigames:**
  - *Lockpicking*: PSP Analog Nub bobby-pin angle + R-Trigger screwdriver tension + pin snapping across Very Easy (0) to Very Hard (100) locks.
  - *Hacking*: RobCo CRT hexadecimal dump, word-likeness feedback, hidden bracket pairs `(...)`/`[...]`/`{...}` removing duds & replenishing tries, Science 0–100 gating.
- **Full Crafting Stations:**
  - *Campfires*: Survival recipes (Gecko Steak, Wasteland Omelet, Healing Powder, Hydra, Snakebite Tourniquet, Desert Salad).
  - *Reloading Benches*: Case/primer/powder breakdown & Hand Loader specialty rounds (`.308 JSP`, `.45-70 SWC`, `12ga Coin Shot`).
  - *Workbenches*: Energy cell recycling (`SEC`/`MFC`/`ECP` → Over Charge / Max Charge), Weapon Repair Kits, Explosives (*Time Bomb*, *Nuka-Grenade*, *Bottlecap Mine*).
  - *New Vegas Medical Clinic*: Dr. Usanagi S.P.E.C.I.A.L. & Sub-Dermal Armor / Monocyte Breeder Implants.
- **Full Weapons (~120+), 3-Slot Weapon Mods & Ammo Subtypes:**
  - Complete arsenal across Guns, Energy Weapons, Explosives (thrown Frag/Plasma Grenades, Frag Mines, C-4 Detonator, Missile Launcher, Fat Man Mini-Nukes!), Melee (Power Fist, Chainsaw, Oh Baby!, Katana, Ripper), and Unarmed (special V.A.T.S. moves: *Ranger Takedown*, *Khan Trick*, *Scribe Counter*, *Legion Assault*).
  - 3-Slot Weapon Mod attachment system (Scopes, Silencers, Extended Mags, Heavy Receivers, Laser Splitters, Carbon Fiber Parts).
  - Live Ammo Subtype swapping (Standard, Hollow Point, Armor Piercing, +P, Incendiary, Pulse Slug, Max Charge) with authentic DT multiplier math!
  - Item-to-item Repair (plus *Jury Rigging* cross-class repair) & Armor Condition degradation.
- **Full Armor, Power Armor Training & Faction Disguises:**
  - All original Light/Medium/Heavy Armors + Unique sets (*Remnants Power Armor*, *T-51b*, *Desert Ranger Combat Armor*, *Joshua Graham's Armor*, *Elite Riot Gear*, *Chinese Stealth Armor*, *Assassin Suit*).
  - Power Armor Training perk gating (Brotherhood / Remnants quests).
  - **Faction Armor Disguise System:** Wearing NCR/Legion/Powder Ganger/Brotherhood/Great Khan armor masks reputation with rank-and-file NPCs while officers & guard dogs can see through disguises!
- **Crime, Karma, Pickpocketing & Stealth Systems:**
  - Full Karma scale (*Messiah* ↔ *Devil*), owned container/item `[STEAL]` warnings, Pickpocket UI with reverse-pickpocket live explosives ("Shady Sands Shuffle"), Trespassing, Guard arrest/bounty & Stealth Boys.
- **Gambling & Caravan Card Game:**
  - Playable **Blackjack**, **Roulette**, and **Slot Machines** across Vikki & Vance, Atomic Wrangler, The Tops, Gomorrah, Ultra-Luxe, and Sierra Madre (with Chip exchange, Luck odds scaling, complimentary suites, and casino ban thresholds).
  - Full playable **Caravan** 3-lane Mojave card game (deck builder + AI opponents like Ringo, No-Bark, Nash, Lacey, Ambassador Crocker).
- **Complete Hardcore Mode Parity:**
  - Sleep Deprivation (`SLP`), weighted ammunition, delayed Stimpak healing-over-time, Doctor's Bag/bed-only limb recovery, and companion permadeath.

### 7. High-Resolution Graphics, Native Models, Animations, Cutscenes & Audio
- **High-Res Original Assets on PSP:**
  - Per-material multi-submesh `.pmdl` extraction with exact `NiNode` world-transform baking so **every retail building, cliff, interior room, weapon, creature, and outfit** preserves exact retail proportions and UV sets without falling back to placeholders.
  - Dynamic VRAM LRU streaming of `256×256` CLUT8 character/weapon/armor textures + `128×128`/`256×256` tiled world/interior textures + hardware mipmapping + baked lightmaps / vertex ambient occlusion.
  - Real `NiSkinInstance` hardware/VFPU skeletal bone-weight skinning + full `.kf` animation clip state machine (Idle, Walk, Sprint, Crouch, Aim, Recoil, Reload, Throw, Melee Swing, Stagger, Death).
  - FaceGen retail NPC head/hair/beard variation + `.lip` facial lip-sync during close-up dialogue cameras.
- **Real FMV Cutscenes (`.bik` → PSP Media Engine H.264 / `.pmf`):**
  - Pipeline transcodes the user's retail Bink `.bik` videos (full Opening Movie, *Dead Money* / *Honest Hearts* / *Old World Blues* / *Lonesome Road* intros, and Ending Slides) into PSP hardware-decoded `480×272` MP4/PMF played via `sceMpeg`!
- **Streamed Voice Lines, Ambient Music & Radio Stations:**
  - Real `pspaudio` + PSP Media Engine MP3/AT3 ring-buffer decoder streaming the user's extracted **Radio New Vegas** (Mr. New Vegas + full song catalog), **Mojave Music Radio**, **Black Mountain Radio**, **Mysterious Broadcast**, **Inon Zur Mojave ambient score**, and **original voiced NPC dialogue (`.ogg`/`.mp3`)** directly from Memory Stick / UMD!

### 8. True `fnv_decomp` & Clean-Room GECK Script VM
- **Direct `momusdigital/fnv_decomp` Logic Compilation:** Compile portable C/C++ stat, combat, AI, V.A.T.S., barter, and quest state modules from `fnv_decomp` directly for PSP MIPS (`psp-gcc`) behind `fnv_decomp_bridge`.
- **ESM Dialogue Graph & Clean-Room GECK Script VM:** Parse and execute retail `DIAL`/`INFO` trees, `CTDA` condition lists, `QUST` stage logic, and `SCPT` bytecode scripts in a sandboxed MIPS VM so **all retail quests, triggers, traps, and dialogues run natively from the user's ESMs**.

---

## Phased Release Schedule (`v0.10` → `v1.0+`)

| Version | Focus & Key Deliverables |
|---|---|
| **`v0.10.0`** | Opening Intro Cutscene (3D widescreen + Benny cemetery ambush), 4-Slot Save/Load + Auto-Save, Fixed Opaque Courier 6 & High-Res Diffuse Alpha Fix, 8 FNV Armors + 5 Headgears + Pip-Boy 3000 Wrist, All 13 FNV Skills, Difficulty & Hardcore `H2O`/`FOD`, 16-Hub Mojave (`520m × 520m`) |
| **`v0.11.0`** | **`no_std` Rust PSP Core + ReSA-PSP-DX Vast Open World:** Real compiled `no_std` Rust MIPS2 core (`psp_rust_core` → `mipsel-sony-psp`) audited and linked into `EBOOT.PBP` behind a MIPS EABI32↔O32 trampoline (batch culling, 1-call `44×44` terrain grid, limb skinning, `nv-rs` ballistics & live Ammo Subtypes `STD/HP/AP/OC/MC`), **Vast `1,400m × 1,400m` 28-Hub Mojave** (28 connected hubs), **480m Distant Mega-Landmark Horizon Skyline**, 4 Graphics Presets & `[L+R+SELECT]` Perf Monitor |
| **`v0.12.0` (Current)** | **Graphics/Model Overhaul, Authentic 12-Quest System, `NiNode` Baking, ESM `LAND` & Radio:** Real `NiNode` scene-graph world transforms & `MeatCap`/`Gore`/`PipBoyOn` filtering, zero T-posing & foot-shard clipping, forearm-mounted Pip-Boy 3000, fitted hair caps, 6 distinct NPC outfit archetypes, `256px` world/char CLUT8 + `70–80%` mesh fidelity, gabled buildings/ribbed cacti/upgraded Securitron/sculpted horizon landmarks, subtle distant fog (`52m–250m`) + dual-ring desert skirt + 32-seg sky dome, 12-Quest Multi-Objective Branching System + ESM `QUST` hydration, `LAND` `33×33→9×9` (`mojave_land.plnd`), `.bik` → `480×272` MP4 transcoding & streamed Radio New Vegas / Mojave Music Radio |
| **`v0.12.5`** | **PSP Media Engine (ME) Hardware Decode & VFPU `NiSkinInstance`:** Offload `sceMpeg` hardware H.264 video & MP3/AT3 voice/radio audio onto PSP's secondary 333 MHz Media Engine (`rust-psp` `me.rs` + `ReSA-PSP-DX` architecture) + VFPU `NiSkinInstance` bone matrices & `.kf` animation clip state machine |
| **`v0.13.0`** | **Core RPG Depth & Minigames:** Doc Mitchell full character creation (S.P.E.C.I.A.L. + Rorschach + Traits), Lockpicking & Terminal Hacking minigames, Campfire/Workbench/Reloading crafting, Weapon Mods & Ammo Subtypes, Explosives & Melee/Unarmed V.A.T.S., Crime/Karma/Pickpocketing/Faction Disguises |
| **`v0.14.0`** | **Companions, Casinos & Side Quests:** All 8 Companions + PSP Companion Wheel + personal quests; Blackjack/Roulette/Slots + Caravan card game; 25+ flagship Mojave side quests (*Come Fly With Me*, *Volare!*, *Still in the Dark*, *Beyond the Beef*, *G.I. Blues*, *Three-Card Bounty*, *Vault 22/34*) |
| **`v0.15.0`** | **Act II–III Main Story & 4 Faction Endings:** Full NCR, Caesar's Legion, Mr. House, and Yes Man Act II alliances, Dynamic Day/Night + Wait/Sleep + Radiant AI schedules, Second Battle of Hoover Dam (all 4 endings) & dynamic Ending Slideshow |
| **`v0.16.0`** | **All 5 Major DLC Full Campaigns:** Complete playable *Dead Money* (Collar/Cloud/Ghost People/Holograms/Vault), *Honest Hearts* (Zion + rain), *Old World Blues* (Big MT + The Sink), *Lonesome Road* (The Divide + Warheads), and *Gun Runners' Arsenal* (all 27 unique weapons, mods & challenges) |
| **`v1.0.0+`** | **Full `fnv_decomp` + Clean-Room GECK Script VM Parity:** Native execution of retail `FalloutNV.esm` + 5 DLC `SCPT`/`CTDA`/`DIAL`/`INFO`/`QUST` graphs, all ~187 Mojave locations, full 88-perk catalog & locked 30 FPS PSP-2000/3000 hardware certification |
