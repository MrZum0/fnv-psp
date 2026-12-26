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
                    Text("FNV PSP Builder v0.3.0")
                        .font(.caption.weight(.semibold))
                        .foregroundStyle(runner.hudTheme.color)
                    Text("Apple Silicon • PSP-2000/3000")
                        .font(.caption2)
                        .foregroundStyle(.secondary)
                    Text(runner.bundledEbootURL != nil ? "EBOOT.PBP embedded ✓" : "EBOOT.PBP missing")
                        .font(.caption2)
                        .foregroundStyle(runner.bundledEbootURL != nil ? .green : .orange)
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

            SectionCard("Texture Downscaling & PSP GE Swizzling (.ptex)") {
                HStack {
                    Picker("World Texture Cap", selection: $runner.maxWorldTex) {
                        Text("64 px (Ultra Fast)").tag(64)
                        Text("128 px (Balanced 30 FPS)").tag(128)
                        Text("256 px (Sharp)").tag(256)
                    }
                    Picker("UI Texture Cap", selection: $runner.maxUiTex) {
                        Text("128 px").tag(128)
                        Text("256 px (Crisp)").tag(256)
                    }
                }
                Picker("PSP Pixel Format", selection: $runner.texFormat) {
                    ForEach(TexFormatOption.allCases) { f in
                        Text(f.label).tag(f)
                    }
                }
                Toggle("Apply 16-byte × 8-row PSP GE hardware texture swizzling", isOn: $runner.swizzleTextures)
            }

            SectionCard("Mesh Decimation & Audio Budgets") {
                HStack {
                    Text("NIF Mesh Keep Ratio: \(Int(runner.decimationPct))%")
                        .frame(width: 200, alignment: .leading)
                    Slider(value: $runner.decimationPct, in: 20...100, step: 5)
                }
                Toggle("Transcode WAV/MP3/OGG via ffmpeg (when installed)", isOn: $runner.enableAudioTranscode)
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

    // MARK: - 5. Roadmap & Honest Status
    private var roadmapView: some View {
        VStack(alignment: .leading, spacing: 16) {
            SectionCard("Current Implementation Status (v0.3.0)",
                        subtitle: "Authentic FNV UI, story/dialogue extraction, asset FormID streaming, embedded NIF textures & baked .panm animations.") {
                roadmapRow("Single Apple Silicon macOS .app Builder", "Working", .green,
                           "Embeds native arm64 fnv-pipeline + cross-compiled PSP EBOOT.PBP + Cancel/Resume.")
                roadmapRow("SteamCMD Interactive Downloader", "Working", .green,
                           "Launches official SteamCMD (AppID 22380 + Steam Guard); zero credential storage.")
                roadmapRow("BSA v104 Reader (DDS / NIF / KF / Audio)", "Working (v0.3)", .green,
                           "Extracts textures, models, animation keyframes (.kf) & audio with zlib inflation.")
                roadmapRow("DDS Downscaler & 16-Slot LRU VRAM Cache", "Working (v0.3)", .green,
                           "Box-filters to PoT, swizzles 16B×8R into .ptex, LRU eviction inside PSP EDRAM.")
                roadmapRow("NIF v20.2.0.7 + Embedded Tex + .panm Baker", "Working (v0.3)", .green,
                           "Decimates meshes, reads real embedded diffuse paths, bakes .kf/.nif -> .panm.")
                roadmapRow("ESM Story, Dialogue & FormID Map (.pdlg/.pmap)", "Working (v0.3)", .green,
                           "Extracts DIAL/INFO/CTDA checks, QUST logs, MODL FormID map & cell_refs.pref.")
                roadmapRow("FNV Title, Scrolling Compass & 3D V.A.T.S.", "Working (v0.3)", .green,
                           "Authentic bracketed HP/AP HUD, compass ticks/pips, projected V.A.T.S. brackets.")
                roadmapRow("Interactive Dialogue & 4-Tab Pip-Boy Fast Travel", "Working (v0.3)", .green,
                           "Typewriter NPC dialogue w/ skill checks, STATS|ITEMS|DATA|MAP & DLC palettes.")
                roadmapRow("Parallel Audio Optimizer (-nostdin)", "Working", .green,
                           "8-worker posix_spawn ffmpeg pool with 15s watchdog timeout & skip-existing resume.")
                roadmapRow("Havok Replacement v1 (Capsule / AABB / LOS)", "Working", .green,
                           "Sliding collision, jump gravity & ray-AABB cover blocking for gunfire & V.A.T.S.")
                roadmapRow("Full Retail Cell Geometry Population", "Next (v0.4)", .yellow,
                           "Instantiate all cell_refs.pref statics/actors + multi-mesh lighting per cell.")
                roadmapRow("GECK Script VM & Voice/Radio Audio Streaming", "Planned", .orange,
                           "Clean-room MIPS bytecode interpreter + PSP MP3/AT3 streaming ring buffer.")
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
