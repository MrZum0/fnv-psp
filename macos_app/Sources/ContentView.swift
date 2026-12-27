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
                    Text("FNV PSP Builder v0.11.0")
                        .font(.caption.weight(.semibold))
                        .foregroundStyle(runner.hudTheme.color)
                    Text("Apple Silicon • PSP-2000/3000")
                        .font(.caption2)
                        .foregroundStyle(.secondary)
                    Text(runner.bundledEbootURL != nil ? "EBOOT + ISO/CSO/ZSO + PDF ✓" : "EBOOT.PBP missing")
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
                        subtitle: "PSP-2000/3000 unlock 64 MB RAM (~52 MB usable) and 2 MB VRAM at 333 MHz CPU.") {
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
                BudgetGauge(title: "Estimated VRAM (FB + Z + Tex Cache)",
                            used: runner.estimatedVramKB,
                            limit: 2048.0,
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
                    Picker("Sample Rate", selection: $runner.audioSampleRate) {
                        Text("11025 Hz").tag(11025)
                        Text("22050 Hz (Recommended)").tag(22050)
                    }
                    Picker("MP3 Bitrate", selection: $runner.audioBitrate) {
                        Text("48 kbps").tag(48)
                        Text("64 kbps").tag(64)
                        Text("96 kbps").tag(96)
                    }
                }
                Stepper("BSA Extract Cap (0 = all files): \(runner.bsaLimit)", value: $runner.bsaLimit, in: 0...50000, step: 250)
                    .font(.caption)
                Stepper("Audio File Cap (0 = all files): \(runner.audioLimit)", value: $runner.audioLimit, in: 0...50000, step: 250)
                    .font(.caption)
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
                Text("Disc images write into <Output>/ISO/<name>.{iso,cso,zso} with DISC_ID FNVP00001 and MEMSIZE=1 preserved. Saves remain on ms0:/PSP/SAVEDATA/FNVPSP000/.")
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

    // MARK: - 5. Roadmap & Original-Game Gap Analysis
    private var roadmapView: some View {
        VStack(alignment: .leading, spacing: 16) {
            SectionCard("Current Implementation Status (v0.11.0)",
                        subtitle: "no_std Rust MIPS Core (nv-rs & rust-psp inspired) + ReSA-PSP-DX Vast 1.4km 28-Hub Open-World Streaming, Distant Horizon Skyline LODs, Live Ammo Subtypes & Perf Monitor. Full wiki: github.com/MrZum0/fnv-psp/wiki") {
                roadmapRow("no_std Rust PSP Acceleration Core (mipsel-sony-psp)", "Working (v0.11)", .green,
                           "Genuine compiled Rust staticlib (libfnv_psp_rs.a) linked directly into EBOOT.PBP: batch frustum culling, zero-FFI terrain ring evaluation, de-T-pose limb vertex skinning, O(1) sector planning & nv-rs-inspired FNV ballistics.")
                roadmapRow("Vast 1.4km × 1.4km Mojave (28 Hubs + Skyline Horizon LODs)", "Working (v0.11)", .green,
                           "ReSA-PSP-DX multi-ring streaming across 28 Mojave locations (adding Hoover Dam, The Fort, Camp McCarran, Nellis AFB, Camp Golf, Black Mountain, Hidden Valley BoS, Forlorn Hope, Nelson, Searchlight, Cottonwood Cove & Jacobstown) + 480m skyline landmarks (Lucky 38, HELIOS, Dinky, Hoover Dam) & in-between roadside scenery.")
                roadmapRow("ReSA-PSP-DX Graphics Presets, Live Perf Monitor & Ammo Subtypes", "Working (v0.11)", .green,
                           "4 live draw-distance presets (LOW 45m / BALANCED 60m / HIGH 78m / HORIZON 96m), L+R+SELECT Performance Monitor (CPU ms, Sector, Culled %, VRAM KB, 64MB RAM), and full-mag Reload live FNV Ammo Subtypes (STD / HP 1.75x / AP -15DT / OC / MC).")
                roadmapRow("Opening Cutscene, 4-Slot Saves, Visible Courier & 8 FNV Armors", "Working (v0.10)", .green,
                           "Widescreen 2.35:1 Benny cemetery intro, AUTOSAVE + 3 manual slots (v3), fixed opaque 3D Courier 6 + opaque diffuse alpha CLUT8 (256px char), 8 FNV Armors + 5 Headgears + Pip-Boy 3000 wrist, 13 FNV skills, Difficulty & Hardcore H2O/FOD.")
                roadmapRow("Fog, Zero-Stutter Streaming, 5 Interiors & Cross-Platform Builders", "Working (v0.8-0.9)", .green,
                           "Mojave distance fog, 2.5m cached terrain, 128×128 fallbacks, 5 enclosed interiors, 8 quests, Folder/ISO/CSO/ZSO & macOS/Win/Linux builders.")
            }

            SectionCard("Future Roadmap — Original Game Elements Not Yet Implemented (v0.12 → v1.0+)",
                        subtitle: "Complete audit of every retail Fallout: New Vegas + 5 DLC system & content area targeted for upcoming iterations (also published in the GitHub Wiki & docs/ROADMAP.md).") {
                roadmapRow("v0.12 — Media Engine (ME) Offloading, FMV Cutscenes & Streamed Radio", "Planned (v0.12)", .orange,
                           "Secondary 333 MHz PSP Media Engine offloading (inspired by rust-psp me.rs & ReSA-PSP-DX) for sceMpeg hardware .bik cutscenes, streamed MP3/AT3 Radio New Vegas, Mojave Music Radio, ambient score & original voiced NPC dialogue.")
                roadmapRow("v0.12.5 — Full NiNode Submeshes, NiSkinInstance & ESM LAND Terrain", "Planned (v0.12)", .orange,
                           "NiNode multi-submesh .pmdl baking, VFPU NiSkinInstance skeletal skinning + .kf animation states, and authentic FalloutNV.esm LAND 33×33 heightmap extraction.")
                roadmapRow("v0.13 — Full Character Creation, Crafting, Minigames & Crime", "Planned (v0.13)", .orange,
                           "Doc Mitchell S.P.E.C.I.A.L./Rorschach/Tag/Traits; Lockpicking & RobCo Terminal Hacking minigames; Campfire/Reloading/Workbench crafting; 3-slot Weapon Mods, Ammo Subtypes, Explosives/Melee V.A.T.S.; Crime/Karma/Pickpocket/Faction Disguises & full Hardcore Sleep/Weighted Ammo.")
                roadmapRow("v0.14 — 8 Companions, Casinos, Caravan & 25+ Side Quests", "Planned (v0.14)", .orange,
                           "Boone, ED-E, Veronica, Cass, Arcade, Raul, Lily & Rex + 8-slice PSP Companion Wheel & personal quests; Blackjack/Roulette/Slots + Caravan card game; Come Fly With Me, Volare!, Still in the Dark, Beyond the Beef, G.I. Blues, Vaults 3/11/19/22/34.")
                roadmapRow("v0.15 — Full Act II–III Story, 4 Faction Endings & Living World", "Planned (v0.15)", .orange,
                           "Complete NCR, Caesar's Legion, Mr. House & Yes Man Act II alliances; Dynamic 24h Day/Night cycle, Wait/Sleep, Weather, Swimming & Radiant AI NPC schedules; Second Battle of Hoover Dam (4 endings) + dynamic Ending Slideshow.")
                roadmapRow("v0.16 — All 5 Major DLC Full Campaigns & Mechanics", "Planned (v0.16)", .orange,
                           "Dead Money (Collar/Cloud/Ghost People/Holograms/Vault), Honest Hearts (Zion Canyon + rain), Old World Blues (Big MT + Sink AIs), Lonesome Road (Divide + Warheads/Ulysses) & GRA (all 27 unique weapons, 40+ mods & challenges).")
                roadmapRow("v1.0+ — Full fnv_decomp & Clean-Room GECK Script VM", "Planned (v1.0+)", .orange,
                           "Direct MIPS fnv_decomp logic compilation + clean-room SCPT/CTDA/DIAL/INFO/QUST bytecode VM running all ~187 Mojave locations, ~75+ side quests & 88 original perks straight from user ESMs at 30 FPS.")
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
