import SwiftUI

struct ContentView: View {
    @ObservedObject var runner: PipelineRunner

    var body: some View {
        NavigationSplitView {
            List(NavTab.allCases, selection: $runner.selectedTab) { tab in
                Label(tab.rawValue, systemImage: tab.symbol)
                    .tag(tab)
            }
            .listStyle(.sidebar)
            .navigationSplitViewColumnWidth(min: 200, ideal: 215, max: 250)
            .safeAreaInset(edge: .bottom) {
                VStack(alignment: .leading, spacing: 4) {
                    Divider()
                    Text("FNV PSP Builder v0.23.0")
                        .font(.caption.weight(.semibold))
                        .foregroundStyle(runner.hudTheme.color)
                    Text("Apple Silicon • PSP-2000/3000 (HW-Skin + 4-Light + RPG v3)")
                        .font(.caption2)
                        .foregroundStyle(.secondary)
                    Text(runner.bundledEbootURL != nil ? "EBOOT + PRX + ISO/CSO/ZSO + PDF ✓" : "EBOOT.PBP missing")
                        .font(.caption2)
                        .foregroundStyle(runner.bundledEbootURL != nil ? .green : .orange)
                    if runner.bundledControlsGuideURL != nil {
                        Button {
                            runner.openControlsGuidePdf()
                        } label: {
                            Label("Controls Guide (PDF)", systemImage: "doc.richtext")
                                .font(.caption2)
                        }
                        .controlSize(.small)
                        .padding(.top, 3)
                    }
                }
                .padding(12)
                .frame(maxWidth: .infinity, alignment: .leading)
            }
        } detail: {
            ScrollView {
                VStack(alignment: .leading, spacing: 18) {
                    headerBanner
                    switch runner.selectedTab {
                    case .steam:    steamView
                    case .optimize: optimizeView
                    case .controls: controlsView
                    case .build:    buildView
                    case .roadmap:  roadmapView
                    }
                }
                .padding(22)
            }
            .background(Color(red: 0.08, green: 0.075, blue: 0.07))
        }
        .preferredColorScheme(.dark)
        .tint(runner.hudTheme.color)
    }

    private var headerBanner: some View {
        HStack(alignment: .center) {
            VStack(alignment: .leading, spacing: 4) {
                Text(runner.selectedTab.rawValue)
                    .font(.largeTitle.weight(.bold))
                Text("Hybrid fnv_decomp logic + PSP GU 30 FPS renderer • Base + 5 DLCs")
                    .font(.subheadline)
                    .foregroundStyle(.secondary)
            }
            Spacer()
            if runner.isRunning {
                ProgressView().scaleEffect(0.85)
            }
        }
    }

    // MARK: - 1. Steam & Game Files
    private var steamView: some View {
        VStack(alignment: .leading, spacing: 16) {
            SectionCard("Steam Download (Official SteamCMD)",
                        subtitle: "Signs in interactively inside Terminal with full Steam Guard support. Your password is never stored or read by this app.") {
                HStack(spacing: 10) {
                    TextField("Steam username", text: $runner.steamUsername)
                        .textFieldStyle(.roundedBorder)
                    Button("Download via SteamCMD") {
                        runner.launchSteamCmdDownload()
                    }
                    .buttonStyle(.borderedProminent)
                    .disabled(runner.steamCmdPath == nil)
                }
                HStack {
                    Text("Target folder:")
                        .font(.caption).foregroundStyle(.secondary)
                    Text(runner.steamInstallDir)
                        .font(.system(.caption, design: .monospaced))
                        .lineLimit(1).truncationMode(.middle)
                    Spacer()
                    Button("Choose…") {
                        runner.pickFolder(title: "Choose SteamCMD Install Folder") { runner.steamInstallDir = $0 }
                    }
                    .controlSize(.small)
                }
                Text(runner.steamCmdPath != nil
                     ? "SteamCMD detected at \(runner.steamCmdPath!) • AppID 22380 (downloads owned DLCs: 72730, 72740, 72750, 72760, 72840)"
                     : "SteamCMD not found. Install via Homebrew: brew install --cask steamcmd")
                    .font(.caption2)
                    .foregroundStyle(runner.steamCmdPath != nil ? Color.secondary : Color.orange)
            }

            SectionCard("Existing Local Fallout: New Vegas Folder",
                        subtitle: "Point to a Steam, CrossOver, Whisky, MacBeth, or external drive copy containing FalloutNV.esm.") {
                HStack(spacing: 10) {
                    TextField("/path/to/Fallout New Vegas/Data", text: $runner.sourceDataDir)
                        .textFieldStyle(.roundedBorder)
                    Button("Browse…") {
                        runner.pickFolder(title: "Select Fallout: New Vegas Data Folder") {
                            runner.sourceDataDir = $0
                            runner.scanSourceFolder()
                        }
                    }
                    Button("Auto-Detect") {
                        runner.autoDetectLocalInstall()
                    }
                    Button("Scan") {
                        runner.scanSourceFolder()
                    }
                }
                HStack(spacing: 10) {
                    Text("Output Package Folder:")
                        .font(.caption).foregroundStyle(.secondary)
                    Text(runner.outputDir)
                        .font(.system(.caption, design: .monospaced))
                        .lineLimit(1).truncationMode(.middle)
                    Spacer()
                    Button("Change…") {
                        runner.pickFolder(title: "Choose PSP Output Folder") { runner.outputDir = $0 }
                    }
                    .controlSize(.small)
                }
            }

            SectionCard("Detected Base Game & DLC Expansions") {
                Toggle("Include all 5 major DLC expansions + optional pre-order packs", isOn: $runner.includeDLC)
                if let report = runner.scanReport {
                    Text("BSAs found: \(report.bsaCount) (\(ByteCountFormatter.string(fromByteCount: Int64(report.bsaBytes), countStyle: .file)))")
                        .font(.caption).foregroundStyle(.secondary)
                    LazyVGrid(columns: [GridItem(.flexible()), GridItem(.flexible())], spacing: 8) {
                        ForEach(report.plugins) { plug in
                            HStack {
                                Image(systemName: plug.present ? "checkmark.circle.fill" : "circle.dashed")
                                    .foregroundStyle(plug.present ? .green : .secondary)
                                VStack(alignment: .leading, spacing: 1) {
                                    Text(plug.name).font(.caption.weight(.semibold))
                                    Text("\(plug.esm) • AppID \(plug.appId)")
                                        .font(.system(size: 10, design: .monospaced))
                                        .foregroundStyle(.secondary)
                                }
                                Spacer()
                            }
                            .padding(8)
                            .background(Color.white.opacity(0.03), in: RoundedRectangle(cornerRadius: 6))
                        }
                    }
                } else {
                    Text("No folder scanned yet. Select your FNV Data folder above, or jump to Build Package → Run Self-Test Fixture.")
                        .font(.caption).foregroundStyle(.secondary)
                }
            }

            if let err = runner.lastError {
                Text(err).font(.caption).foregroundStyle(.red)
            }
        }
    }

    // MARK: - 2. Optimization & Budgets
    private var optimizeView: some View {
        VStack(alignment: .leading, spacing: 16) {
            SectionCard("Target PSP Hardware & Live Memory Budget",
                        subtitle: "PSP-2000/3000 unlock 64 MB RAM (~52 MB usable), 4 MB hardware eDRAM (via fnv_edram.prx), and Dual-Core 333 MHz Allegrex + 333 MHz Media Engine/VME.") {
                Picker("PSP Model", selection: $runner.pspModel) {
                    ForEach(PspModel.allCases) { m in
                        Text(m.label).tag(m)
                    }
                }
                .pickerStyle(.segmented)

                BudgetGauge(title: "Estimated Active RAM",
                            used: runner.estimatedRamMB,
                            limit: runner.pspModel.usableRamMB,
                            unit: "MB",
                            accent: runner.hudTheme.color)
                BudgetGauge(title: "Estimated VRAM / eDRAM (FB + Z + 384-Slot Tex Cache)",
                            used: runner.estimatedVramKB,
                            limit: runner.pspModel.usableVramKB,
                            unit: "KB",
                            accent: Color(red: 0.29, green: 1.0, blue: 0.47))
            }

            SectionCard("Smart PSP Hardware Texture Optimizer (.ptex)",
                        subtitle: "Takes advantage of PSP-2000/3000 hardware: CLUT8 (GU_PSM_T8) gives 32-bit palette color at HALF the VRAM of 16-bit, with 3-level hardware mipmaps and Mitchell-Netravali sharpening.") {
                HStack {
                    Picker("Character / Armor Cap", selection: $runner.maxCharTex) {
                        Text("64 px (Fast)").tag(64)
                        Text("128 px (Crisp Heroes — Rec.)").tag(128)
                        Text("256 px (Max Detail)").tag(256)
                    }
                    Picker("World Texture Cap", selection: $runner.maxWorldTex) {
                        Text("64 px (Ultra Fast)").tag(64)
                        Text("128 px (Balanced 30 FPS)").tag(128)
                        Text("256 px (Sharp)").tag(256)
                    }
                }
                HStack {
                    Picker("UI / Pip-Boy Cap", selection: $runner.maxUiTex) {
                        Text("128 px").tag(128)
                        Text("256 px (Crisp 480×272)").tag(256)
                    }
                    Spacer()
                    Text("Clutter/junk auto-scales to 64 px")
                        .font(.caption2).foregroundStyle(.secondary)
                }
                Picker("PSP Pixel Format", selection: $runner.texFormat) {
                    ForEach(TexFormatOption.allCases) { f in
                        Text(f.label).tag(f)
                    }
                }
                Toggle("Generate 3-level hardware mipmaps (GU_LINEAR_MIPMAP_LINEAR — zero shimmer)", isOn: $runner.enableMipmaps)
                Toggle("Mitchell-Netravali resampling + unsharp detail boost (keeps small textures crisp)", isOn: $runner.enableSharpen)
                Toggle("Skip unused non-diffuse maps (_n normal, _g glow, _m mask — saves ~45% space)", isOn: $runner.skipNonDiffuse)
                Toggle("Apply 16-byte × 8-row PSP GE hardware texture swizzling", isOn: $runner.swizzleTextures)
            }

            SectionCard("Mesh Decimation & Audio Budgets") {
                HStack {
                    Text("NIF Mesh Keep Ratio: \(Int(runner.decimationPct))%")
                        .frame(width: 200, alignment: .leading)
                    Slider(value: $runner.decimationPct, in: 20...100, step: 5)
                }
                Toggle("Optimize WAV/MP3/OGG audio (fast MP3 pass-through + 16-file batched ffmpeg)", isOn: $runner.enableAudioTranscode)
                HStack {
                    Picker("Sample Rate (PSP ME)", selection: $runner.audioSampleRate) {
                        Text("32000 Hz (MPEG-1)").tag(32000)
                        Text("44100 Hz (PSP Media Engine — Rec.)").tag(44100)
                    }
                    Picker("MP3 Bitrate", selection: $runner.audioBitrate) {
                        Text("64 kbps").tag(64)
                        Text("96 kbps (Rec.)").tag(96)
                        Text("128 kbps").tag(128)
                    }
                }
                Stepper("BSA Extract Cap (0 = all files): \(runner.bsaLimit)", value: $runner.bsaLimit, in: 0...50000, step: 250)
                    .font(.caption)
                Stepper("Audio File Cap (0 = all files): \(runner.audioLimit)", value: $runner.audioLimit, in: 0...50000, step: 250)
                    .font(.caption)
                Divider()
                Toggle("Opt-In CFW 4 MiB eDRAM Kernel Plugin (fnv_edram.prx — Default OFF for zero-black-screen safety)", isOn: $runner.enableEdramPrx)
                Text("Advanced PSP-2000/3000 CFW only: stages seplugins/fnv_edram.prx + ms0:/seplugins/PLUGINS.TXT (`ms0:/seplugins/fnv_edram.prx 1`). Leave OFF for PPSSPP and stock boot safety.")
                    .font(.caption2)
                    .foregroundStyle(.secondary)
            }
        }
    }

    // MARK: - 3. UI & Controls
    private var controlsView: some View {
        VStack(alignment: .leading, spacing: 16) {
            SectionCard("Redesigned 480×272 Display & Third-Person-Only Controls",
                        subtitle: "First-person mode and ADS zoom are removed. R-Trigger shoots; L-Trigger opens V.A.T.S.") {
                PspScreenPreview(theme: runner.hudTheme, preset: runner.controlPreset)
                    .frame(maxWidth: .infinity)
                    .padding(.vertical, 6)
                HStack {
                    Text("Want a printable button diagram, preset comparison, and Pip-Boy cheat sheet?")
                        .font(.caption).foregroundStyle(.secondary)
                    Spacer()
                    Button {
                        runner.openControlsGuidePdf()
                    } label: {
                        Label("Open Controls Guide (PDF)", systemImage: "doc.richtext.fill")
                    }
                    .buttonStyle(.borderedProminent)
                    .disabled(runner.bundledControlsGuideURL == nil)
                }
            }

            SectionCard("PSP Control Preset & HUD Theme") {
                Picker("Control Scheme", selection: $runner.controlPreset) {
                    ForEach(ControlPreset.allCases) { p in
                        Text(p.title).tag(p)
                    }
                }
                Picker("HUD Theme", selection: $runner.hudTheme) {
                    ForEach(HudThemeOption.allCases) { t in
                        Text(t.title).tag(t)
                    }
                }
                .pickerStyle(.segmented)

                HStack {
                    Text("Soft Aim Assist: \(Int(runner.aimAssist))%")
                        .frame(width: 190, alignment: .leading)
                    Slider(value: $runner.aimAssist, in: 0...100, step: 5)
                }
                HStack {
                    Text(String(format: "Camera Sensitivity: %.2f×", runner.cameraSensitivity))
                        .frame(width: 190, alignment: .leading)
                    Slider(value: $runner.cameraSensitivity, in: 0.5...2.5, step: 0.1)
                }
                Toggle("Invert Vertical Camera Pitch", isOn: $runner.invertY)
            }
        }
    }

    // MARK: - 4. Build Package
    private var buildView: some View {
        VStack(alignment: .leading, spacing: 16) {
            SectionCard("Output Export Formats (Memory Stick Folder & UMD Disc Images)",
                        subtitle: "Export as a standard PSP/GAME/FNVPSP folder, bootable UMD .ISO, zlib-compressed .CSO, or LZ4-compressed .ZSO (for CFW ms0:/ISO/ & PPSSPP).") {
                HStack(spacing: 18) {
                    Toggle("PSP Folder (PSP/GAME/FNVPSP)", isOn: $runner.exportFolder)
                    Toggle(".CSO (zlib)", isOn: $runner.exportCSO)
                    Toggle(".ZSO (LZ4)", isOn: $runner.exportZSO)
                    Toggle(".ISO (UMD)", isOn: $runner.exportISO)
                }
                HStack(spacing: 12) {
                    Text("Disc Image Base Name:")
                        .font(.caption).foregroundStyle(.secondary)
                    TextField("FalloutNewVegas_PSP", text: $runner.exportBaseName)
                        .textFieldStyle(.roundedBorder)
                        .frame(maxWidth: 240)
                    Toggle("Verify ISO/CSO/ZSO sectors after export", isOn: $runner.verifyDiscImages)
                        .font(.caption)
                }
                HStack(spacing: 12) {
                    Toggle("Hybrid <1.8 GB UMD Split (1792 MiB limit → ms0:/PSP/GAME/FNVPSP/data/ sidecar)", isOn: $runner.hybridUmdSplit)
                        .font(.caption)
                    Stepper("Limit: \(runner.hybridUmdLimitMB) MiB", value: $runner.hybridUmdLimitMB, in: 512...1792, step: 64)
                        .font(.caption)
                        .disabled(!runner.hybridUmdSplit)
                }
                Text("Disc images write into <Output>/ISO/<name>.{iso,cso,zso} with DISC_ID FNVP00001 and MEMSIZE=1 preserved. Hybrid overflow media writes into <Output>/Hybrid_MS0/PSP/GAME/FNVPSP/data/ for dual-root streaming.")
                    .font(.caption2)
                    .foregroundStyle(.secondary)
            }

            SectionCard("Actions") {
                HStack(spacing: 12) {
                    Button {
                        runner.startBuild()
                    } label: {
                        Label("Build PSP Package", systemImage: "hammer.fill")
                    }
                    .buttonStyle(.borderedProminent)
                    .disabled(runner.isRunning)

                    Button {
                        runner.runSelfTestFixtureAndBuild()
                    } label: {
                        Label("Run Self-Test Fixture", systemImage: "testtube.2")
                    }
                    .disabled(runner.isRunning)

                    if runner.isRunning {
                        Button(role: .destructive) {
                            runner.cancelBuild()
                        } label: {
                            Label("Cancel", systemImage: "stop.circle.fill")
                        }
                    }

                    Spacer()

                    Button {
                        runner.openOutputFolder()
                    } label: {
                        Label("Open Output Folder", systemImage: "folder")
                    }
                }

                VStack(alignment: .leading, spacing: 6) {
                    ProgressView(value: runner.progress)
                    HStack {
                        Text(runner.progressLabel)
                            .font(.caption).foregroundStyle(.secondary)
                        Spacer()
                        Text("\(Int(runner.progress * 100))%")
                            .font(.system(.caption, design: .monospaced))
                    }
                }

                if let err = runner.lastError {
                    Text(err).font(.caption).foregroundStyle(.red)
                }
            }

            SectionCard("Pipeline Stages") {
                ForEach(runner.stages) { stage in
                    HStack {
                        stageIcon(stage.status)
                        Text(stage.title).font(.subheadline)
                        Spacer()
                        Text(stage.detail)
                            .font(.system(.caption, design: .monospaced))
                            .foregroundStyle(.secondary)
                    }
                }
            }

            if let sum = runner.summary {
                SectionCard("Last Build Summary") {
                    HStack(spacing: 24) {
                        statBadge("Textures", "\(sum.texCount)")
                        statBadge("Models", "\(sum.nifCount)")
                        statBadge("ESMs", "\(sum.esmCount)")
                        statBadge("Cells", "\(sum.cellCount)")
                        statBadge("Quests", "\(sum.questCount)")
                        statBadge("NPCs", "\(sum.npcCount)")
                    }
                }
            }

            SectionCard("Standalone PSP Format Converter (Folder ↔ ISO / CSO / ZSO)",
                        subtitle: "Integrated PSP Converter utility: repack any PSP homebrew folder (with EBOOT.PBP or PSP_GAME) or convert between .iso, .cso, and .zso.") {
                HStack(spacing: 10) {
                    TextField("Select a PSP game folder or .iso / .cso / .zso file...", text: $runner.converterSourcePath)
                        .textFieldStyle(.roundedBorder)
                    Button("Choose…") {
                        runner.pickConverterSource()
                    }
                    Picker("Target", selection: $runner.converterTargetFormat) {
                        ForEach(DiscImageFormat.allCases) { fmt in
                            Text(fmt.label).tag(fmt)
                        }
                    }
                    .frame(width: 210)
                    Button {
                        runner.runStandaloneConversion()
                    } label: {
                        Label("Convert…", systemImage: "arrow.triangle.2.circlepath")
                    }
                    .buttonStyle(.borderedProminent)
                    .disabled(runner.isConverting || runner.converterSourcePath.isEmpty)
                }
                Text(runner.converterStatus)
                    .font(.caption)
                    .foregroundStyle(.secondary)
            }

            SectionCard("Build Log") {
                ScrollView {
                    LazyVStack(alignment: .leading, spacing: 2) {
                        ForEach(Array(runner.logs.enumerated()), id: \.offset) { _, line in
                            Text(line)
                                .font(.system(size: 11, design: .monospaced))
                                .foregroundStyle(.white.opacity(0.88))
                                .textSelection(.enabled)
                                .frame(maxWidth: .infinity, alignment: .leading)
                        }
                    }
                }
                .frame(height: 190)
                .padding(8)
                .background(Color.black.opacity(0.5), in: RoundedRectangle(cornerRadius: 6))
            }
        }
    }

    // MARK: - 5. Roadmap & 1:1 Original-Game Parity Audit
    private var roadmapView: some View {
        VStack(alignment: .leading, spacing: 16) {
            SectionCard("Current Implementation Status (v0.23.0)",
                        subtitle: "Goal: True 1:1 Playable Fallout: New Vegas + 5 DLCs on Sony PSP-2000/3000 (30 FPS). Full parity matrix in docs/ROADMAP.md.") {
                roadmapRow("v0.23.0 — PSP Hardware Ceiling Phase 1 & Deep Retail ESM RPG (Format v3 + Save v12)", "Working (v0.23.0)", .green,
                           "Pushes Sony PSP-2000/3000 silicon to its hardware ceiling while deepening retail ESM RPG simulation (keeping zero-black-screen boot & locked 30 FPS): GE hardware 8-bone vertex skinning (sceGuBoneMatrix + GU_WEIGHT_8BIT), all 4 GE lights (GU_LIGHT0..3) driven by retail ESM LIGH point lights (cell_lights.plgt) + flashlight + muzzle/blast flashes + GU_SPECULAR metal/water highlights, safe-bank Allegrex VFPU (banks 4-7 only), retail distant landscape LODs (lod_index.plod), data-driven CONT/LVLI retail container loot (world_loot.plut), 48 live mechanical perks (uint64_t), 28 armors, 48 weapons, 96 inventory slots, 12 factions, 64 quests, 8 dialogue choices, 8 chems + addiction + Stealth Boy cloak + Fixer + deployable Frag/Pulse/Bottlecap landmines with crouch disarm, enemy 6-limb crippling, real light/noise stealth, companion [L] Trade Gear auto-equip & runtime ESM CTDA condition evaluator (dialogue.pdlg v3)!")
                roadmapRow("v0.22.0 — Full Retail Assets, Boot-First Zero-Black-Screen Fix, 1:1 Gamebryo World & Retail UI Sprites", "Working (v0.22.0)", .green,
                           "Complete overhaul atop legacy-v0 so the whole game looks and plays like retail Fallout: New Vegas! Permanently fixes v0.21 black screen (removes user-mode pspSdkLoadStartModule, eliminates VFPU bank 0-3 clobbers, draws Frame 0 before asset I/O, opt-in CFW PLUGINS.TXT for fnv_edram.prx); deterministic BSA load order, BGRA8888 DDS & 1-pass baked LAND tiles (land_<world>_<gx>_<gy>.ptex); NIF v34 w/ 16 submeshes, NiStencilProperty double-sided & NiAlphaProperty cutout masks, NiTriStripsData, Havok OBB bounds, 12-bone .kf -> .panm & paired .bik -> .mps+.mp3 cutscenes; true Gamebryo 1/70m WastelandNV + 5 DLC exterior ring streaming, recursive cell_stack[8] XTEL multi-level interiors, TXST Vault 21 & per-species creature/DLC .pmdl binding, retail textures/interface GU_SPRITES HUD/Pip-Boy/Vault-Boy/Loading screens, Hybrid <1.8 GB (1792 MiB) UMD loose-file splitter & Save v11!")
                roadmapRow("4 MiB eDRAM Kernel Unlock, Dual-Core Media Engine (ME/MIST/VME) & PSP Survival Guide Architecture", "Working (v0.21.1)", .green,
                           "Integrates PSP homebrew community optimizations from TheMrIron2's PSP Survival Guide & mcidclan's me-core/MIST/VME/edram-0x400000 (v0.21.1 fixes v0.21.0 black screen on PSP/PPSSPP by switching to alternating double-buffered GU_DIRECT display lists with init DCache invalidate, compiling exports.o into fnv_edram.prx syslib exports, removing unmapped NID 0x5BAA5439, and guarding PRX loading with sceIoGetstat): unlocks full 4 MiB hardware eDRAM on PSP-2000/3000 (384 texture slots w/ automatic 2 MiB fallback on PSP-1000/PPSSPP); adds 3-pipeline Media Engine bridge (engine_me.c + optional ENABLE_ME_MIST=1 via setup_mcidclan_me.sh), non-indexed flat .pmdl fast-path, Allegrex VFPU math & 16-byte lv.q/sv.q memcpy, strict -Wdouble-promotion -fsingle-precision-constant, and 333/222 MHz CPU test toggle + 3-Pipeline Perf Monitor!")
                roadmapRow("1:1 Retail ESM XMRK Map Markers, Enterable XTEL Interiors, Swimming, Radiant AI, 16 Perks & Clinic Implants", "Working (v0.21.0)", .green,
                           "Massive 1:1 retail Fallout: New Vegas parity leap: esm_tool.c now extracts all ~187+ retail XMRK Map Markers (world_markers.pmrk -> up to 192 fast-travel hubs!) and full 28-byte XTEL Teleport Doors (world_doors.pdr -> dynamic streaming of ANY retail ESM interior cell + return door via engine_enter_retail_interior()); adds Swimming physics & HUD O2 Breath Meter across Lake Mead, Virgin River, Colorado River & Goodsprings Source; 24-hour Radiant AI NPC schedules (day patrols vs. evening home rest); New Vegas Medical Clinic + Dr. Usanagi with all 9 canonical Endurance-capped Implants (7 S.P.E.C.I.A.L. + Sub-Dermal Armor +4 DT + Monocyte Breeder HP regen); doubles Perks from 8 to 16 (+Jury Rigging, Grim Reaper's Sprint, Better Criticals, Adamantium Skeleton, Chemist, Rad Child, Silent Running & Power Armor Training gate!) + Save v10!")
                roadmapRow("Complete Original Base + All 5 DLC Music, 6 Radio Stations, Real DJs & ALL ~65,000+ Voice Lines", "Working (v0.20.0)", .green,
                           "Removes all audio truncation limits so 100% of original Fallout: New Vegas + Dead Money, Honest Hearts, Old World Blues, Lonesome Road & GRA music and voice lines are extracted, optimized & streamed on PSP 333 MHz Media Engine hardware (0% main CPU drop!): 3-pass pipeline (Pass 1: 100% stereo 44.1 kHz music + 6 radio stations; Pass 2: 100% mono 44.1 kHz 48 kbps voice lines — 2x faster & 50% smaller, incl. .xwm/.ogg/.wav/.mp3; Pass 3: SFX + binary voice_index.pvox); on-disk voice_index.pvox uses only 408 bytes of RAM for ALL ~65,000+ retail voice lines with O(log N) exact Bethesda INFO FormID matching + O(1) 48-role Base/DLC/Companion/DJ VoiceType pools; 6 Pip-Boy Radio stations (+Mysterious Broadcast OWB & Sierra Madre Broadcast DM) with real Mr. New Vegas & Tabitha DJ interleaving + 9 Dynamic Context-Aware Music Scores (Title, Mojave, Interior, Combat, 4 DLCs, Ending)!")
                roadmapRow("Deep Story Integration, Multi-Turn Branching Dialogue, Retail ESM Story Extraction & Notes Codex", "Working (v0.19.0)", .green,
                           "Major narrative leap toward retail FNV: esm_tool.c now extracts INFO ANAM & CTDA GetIsID speaker FormIDs, all 13 FNV dialogue skills (incl. Explosives/Lockpick/Sneak/Survival/Melee/Energy/Unarmed), and retail NOTE/TERM lore into story_notes.pnot; dialogue_load_pdlg() injects up to 256 speaker-matched retail ESM lines straight into matching NPCs; full multi-turn branching dialogue trees (node_id) across the entire story cast with 10 newly added iconic story characters & terminals (Deputy Beagle in Primm, Oliver Swanick & Vulpes Inculta Cold, Cold Heart in Nipton, Jeannie May Crawford & Safe Bill of Sale detective arc for Boone's One for My Baby in Novac, Swank evidence branch + Benny fleeing to The Fort + Mark of Caesar, CAESAR + Securitron Vault Terminal Upgrade vs. Destroy at The Fort, Christine Royce & Father Elijah Vault Trap Terminal in Dead Money, Daniel + Survivalist Terminal Zion choice in Honest Hearts, Dr. Mobius Hologram plot twist in Old World Blues, and Ulysses' 4-way Divide Missile Silo decision); Pip-Boy DATA -> NOTES & HOLOTAPES codex reader (12 canonical + retail ESM notes), choice-reactive 6-slide Ending Slideshow & Save v9!")
                roadmapRow("Complete Retail Base + All 5 DLC Visual Overhaul (hcnawbRdLoY Reference Parity)", "Working (v0.18.0)", .green,
                           "Direct visual parity pass across Base Game + all 4 Story DLCs: Art-Deco Strip Casinos (Tops, Gomorrah, Vikki & Vance w/ neon marquees, porte-cocheres & palms), Hoover Dam fluted parapet + Winged Figures + Lake Mead, shimmering animated water planes (Goodsprings Source, Virgin River + wooden Footbridge, Lake Mead, Colorado River), Dinky open toothy sniper jaw, Doc Mitchell sunbeams/wall clock/eye chart/Radiation King Radio/Fire Hose cabinet; Dead Money Spanish Villa colonnade, fountain, bell tower, casino spire, Collar Speaker (style 24), 37 Gold Bars (style 25) & Ghost People Hazmat rigs; Honest Hearts Navajo cliffs, Zion Pines, Sorrows teepee camp & Joshua Graham bandaged SLCPD rig; Old World Blues Geodesic Think Tank Dome, Tesla Coils (style 26), Atomic Mainframes (style 27) & floating Think Tank brain-in-biogel-jar trio (Dr. Klein, Dr. 0, Dr. Dala); Lonesome Road Hopeville Silo cyan strip lights, Collapsed I-15 Overpass, ICBM Warhead (style 28) & Ulysses Old World Flag Duster; 4 DLC Armors (12 total), 5 DLC 3D weapons, red [STEAL] prompt + WG/VAL tooltip, top-right Dialogue speaker plate & Pip-Boy Model 3000 bezel.")
                roadmapRow("Gameplay Fidelity, Creature Rigs, Seamless Mojave Terrain & HUD/Dialogue Overhaul", "Working (v0.17.0)", .green,
                           "Forensic overhaul from live gameplay capture: eliminates cyan-box Deathclaws (new articulated Deathclaw, Gecko, Radscorpion, Super Mutant, Feral Ghoul, ED-E & Rex rigs), cone-body NPCs (mean-width chest check), arms-overhead firing clips (clamped .kf sampling), paddle weapons (wrist-seated firearms + star muzzle flash), desert carpet seams (dedicated height-welded outer desert skirt), purple-plinth desert cars (style 21 rusted Corvega), blocky cliffs/signs/poles (sculpted outcrops, twin-post signs, timber utility poles, wooden crosses & Joshua trees), Doc Mitchell interior arch/kitchen/IV details, live 3D Mojave Sunset + NCR Ranger Title screen, panoramic Intro skyline, FNV dialogue face-zoom & zero-overlap word-wrapped HUD.")
                roadmapRow("Cross-Hardware FNV Port Architecture, Weather, Act III Hoover Dam & 5 DLCs", "Working (v0.16.0)", .green,
                           "Integrates PS Vita/Switch/Android/iOS/macOS/Rust FNV port breakthroughs (NIF NaN sanitization, NiAlphaProperty foliage cutouts, UV/normal decimation, ESM GRUP + Gamebryo Z-up REFR fix, Rust 6-plane AABB + detailGroup culler, runtime fnv_psp.cfg & spike profiler) + 3D Weather, Act III Hoover Dam (4 faction endings + 6-slide Ending Slideshow), all 5 playable DLCs + GRA (32 quests) & Save v8.")
                roadmapRow("Pinned 256-Slot VRAM/RAM Pool, 2.4km 32-Hub Mojave, 24h Day/Night & Wait", "Working (v0.15.0)", .green,
                           "256-slot pinned EDRAM + Main-RAM texture pool (zero LRU corruption), full surface texturing, 2,400m x 2,400m 32-hub Mojave, 24h solar sky + Pip-Boy Flashlight, 1-24h Wait menu, RAM/Save World Memory & overhauled right-shoulder 3rd-person camera.")
                roadmapRow("8 Companions, Casinos, Caravan, RPG Minigames, ME Audio & Cross-Platform Builders", "Working (v0.11–14.0)", .green,
                           "All 8 companions + 8-slice Wheel, playable Blackjack/Roulette/Slots/Caravan, native 44.1 kHz stereo retail Radio on 333 MHz ME (4 stations), VFPU 2-bone LBS skinning, CharGen, Lockpicking, Hacking, Crafting, Weapon Mods, Explosives/Melee V.A.T.S., Crime/Disguises & Folder/ISO/CSO/ZSO exporter.")
            }

            SectionCard("Master Hardware-Ceiling 1:1 Port Roadmap (v0.23.0 → v1.0.0)",
                        subtitle: "Synchronized trajectory to true 1:1 retail Fallout: New Vegas + 5 DLC fidelity on PSP-2000/3000 hardware (also in docs/ROADMAP.md).") {
                roadmapRow("v0.24.0 — FaceGen Morphs, Real-Time Shadows, Env-Map Reflections & Full Vault/Catalog Parity", "Next (v0.24.0)", .orange,
                           "Parse FaceGen .egm/.tri NPC morphs & .lip dialogue lip-sync; projected/stencil character shadows & GU_ENVIRONMENT_MAP metallic/water reflections; multi-cell Vaults (Vault 3, 11, 19, 22, 34) + multi-cell DLC sub-worlds; expand to ~88 perks, ~120+ retail/GRA weapons & 40+ mods; weighted Hardcore ammo, Well Rested beds & DLC temporary companions (Dean Domino, Christine, Dog/God, Follows-Chalk, Waking Cloud, Divide ED-E).")
                roadmapRow("v0.25.0 — Clean-Room GECK SCPT Bytecode VM, PACK Radiant AI, NAVM Pathfinding & Dual-Core ME/MIST/VME", "Planned (v0.25.0)", .orange,
                           "Execute retail SCPT/SCDA script bytecode, trigger boxes (TRIG), PACK AI schedules & NAVM A* pathfinding straight from user ESMs; expand toward ~75+ side quests; ship hardware-validated dual-core Media Engine (mcidclan MIST/VME) async audio/clipping/decompression PRX.")
                roadmapRow("v1.0.0 — 1:1 fnv_decomp Parity & Physical PSP-2000/3000 30 FPS Certification", "Target (v1.0.0)", .orange,
                           "Direct MIPS compilation of portable momusdigital/fnv_decomp logic + full Base & 5-DLC quest/script parity certified at locked 30 FPS on real Sony PSP-2000/3000 hardware (both 2 MiB standard eDRAM and optional 4 MiB eDRAM).")
            }
        }
    }

    @ViewBuilder
    private func stageIcon(_ status: StageStatus) -> some View {
        switch status {
        case .pending: Image(systemName: "circle").foregroundStyle(Color.secondary)
        case .active:  Image(systemName: "arrow.triangle.2.circlepath.circle.fill").foregroundStyle(runner.hudTheme.color)
        case .done:    Image(systemName: "checkmark.circle.fill").foregroundStyle(Color.green)
        case .error:   Image(systemName: "xmark.circle.fill").foregroundStyle(Color.red)
        }
    }

    private func statBadge(_ label: String, _ value: String) -> some View {
        VStack(spacing: 2) {
            Text(value).font(.system(.title3, design: .monospaced).weight(.bold)).foregroundStyle(runner.hudTheme.color)
            Text(label).font(.caption2).foregroundStyle(.secondary)
        }
    }

    private func roadmapRow(_ title: String, _ state: String, _ color: Color, _ detail: String) -> some View {
        VStack(alignment: .leading, spacing: 3) {
            HStack {
                Text(title).font(.subheadline.weight(.semibold))
                Spacer()
                Text(state)
                    .font(.caption2.weight(.bold))
                    .foregroundStyle(.black)
                    .padding(.horizontal, 7).padding(.vertical, 2)
                    .background(color, in: Capsule())
            }
            Text(detail).font(.caption).foregroundStyle(.secondary)
            Divider().opacity(0.4)
        }
    }
}
