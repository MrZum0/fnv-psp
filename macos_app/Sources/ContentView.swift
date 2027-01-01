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
                    Text("FNV PSP Builder v2.0.0-alpha.1")
                        .font(.caption.weight(.semibold))
                        .foregroundStyle(runner.hudTheme.color)
                    Text("Clean-Slate v2 • Apple Silicon • PSP-2000/3000")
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
                Picker("Mojave Atmospheric Fog Distance", selection: $runner.fogPreset) {
                    Text("Subtle (38m–105m)").tag(0)
                    Text("Balanced (28m–84m — Rec.)").tag(1)
                    Text("Dense (20m–62m, Max FPS)").tag(2)
                }
                Toggle("Opt-in 4 MiB eDRAM PRX (Default OFF — CFW Safe)", isOn: $runner.edramPrxOptIn)
                Text("4 MiB eDRAM auto-activates on PPSSPP. On real PSP-2000/3000 CFW, add `game, ms0:/PSP/GAME/FNVPSP/fnv_edram.prx, on` to `ms0:/seplugins/PLUGINS.TXT` (ARK-4) or `game.txt` (PRO/ME).")
                    .font(.caption2)
                    .foregroundStyle(.secondary)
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
                Text("Disc images write into <Output>/ISO/<name>.{iso,cso,zso} with DISC_ID FNVP00001 and MEMSIZE=1 preserved (auto-splitting >1.75 GiB packs to ms0:/ sidecar). Saves live on ms0:/PSP/SAVEDATA/FNVPSP2/.")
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
            SectionCard("Clean-Slate Rebuild Status (v2.0.0-alpha.1)",
                        subtitle: "Complete from-scratch v2 architecture (legacy v0.1-v0.21.1 archived on branch legacy-v0). Full parity matrix in docs/ROADMAP.md.") {
                roadmapRow("Guaranteed Frame-0 Boot Screen & CFW-Safe 2/4 MiB eDRAM", "Working (v2.0.0-alpha.1)", .green,
                           "Opens 480x272 GU_DIRECT (2x1 MiB display lists) and draws a live Mojave Amber boot console on Frame 0 before touching storage, AV modules, or packs — structurally preventing silent black screens. Removes unsafe user-mode kernel PRX calls (auto-detects 4 MiB eDRAM on PPSSPP or CFW PLUGINS.TXT, isolates VFPU to Matrix 4 M400-M700, uses safe memcpy for EDRAM uploads).")
                roadmapRow("Retail-Data-First ESM/BSA/NIF/TXST/LAND Compiler & Indexed .ppak/.pvpk Archives", "Working (v2.0.0-alpha.1)", .green,
                           "Zero hardcoded proxy rooms and zero filename-substring texture/outfit guessing! Extracts FalloutNV.esm + all 5 DLCs by exact FormID -> MODL / ARMO MODS->TXST (fixing Vault 21 vs. 101!), NiSkinData normalized 2-bone skinning (fixing NPC cones & wing shards), NiAlphaProperty + NiStencilProperty foliage, 1-pass pre-baked LTEX/TXST LAND terrain (zero black seams), concave Havok/visual collision triangles, and indexed .ppak/.pvpk archives (eliminating 100k loose-file FAT32 stalls).")
                roadmapRow("Audited no_std Rust MIPS2 Core + Concave Interior Capsule-Triangle Collision", "Working (v2.0.0-alpha.1)", .green,
                           "8/8 Rust O32 symbols audited with 0 undefs & 0 double-precision FPU ops: 6-plane AABB frustum culling, O(1) 3x3 cell streaming, LAND bilinear terrain, 4-iteration concave capsule-vs-triangle interior doorway collision, fnv_decomp DT/DR/ammo/V.A.T.S. math, and 2-bone LBS vertex skinning.")
                roadmapRow("All-in-One Gameplay, 6 Radio Stations, ~65k Voices & Hybrid <1.8 GB UMD Export", "Working (v2.0.0-alpha.1)", .green,
                           "Strictly Third-Person Only (R=Fire, L=V.A.T.S., no ADS), Doc Mitchell CharGen, 13 skills, 16 Perks, Dr. Usanagi's 9 Endurance-capped Implants, all 8 Companions + Wheel, Blackjack/Roulette/Slots/Caravan/Lockpick/Hack/Craft, Swimming + O2, 24h Radiant AI, Act I-III + 5 DLCs, 6 Radio stations + 9 dynamic scores, 408 B RAM voice_index.pvox, MPEG-2 .mps + .mp3 cutscenes, FormID Save v2 + World Memory, and Hybrid <1.8 GB UMD ISO/CSO/ZSO + auto-mounted ms0:/ sidecar packs.")
            }

            SectionCard("Upcoming v2 Roadmap — Closing Every Remaining Gap to Retail FNV (v2.1 → v1.0.0)",
                        subtitle: "Full scorecard in docs/ROADMAP.md & GitHub Wiki.") {
                roadmapRow("v2.1 — Retail FaceGen .egm/.tri Morphs, .lip Sync & Multi-Cell DLC Sub-Worlds", "Next (v2.1)", .orange,
                           "Parse retail FaceGen .egm/.tri NPC head/hair/beard morphs & .lip dialogue lip-sync; full multi-cell streaming across Sierra Madre, Zion Valley, Big MT & The Divide; companion inventory sharing UI; expand toward ~120+ retail/GRA weapons & ~88 perks.")
                roadmapRow("v2.2 — Full Multi-Cell Vaults, ~75+ Side Quests & Hardware-Validated MIST/VME", "Planned (v2.2)", .orange,
                           "Stream multi-cell Vaults 3/11/19/22/34 & Nellis/McCarran interiors natively; full retail side-quest catalog; hardware-validated mcidclan MIST/VME coprocessor modules.")
                roadmapRow("v1.0.0 — Clean-Room GECK SCPT/CTDA/DIAL/INFO VM & Hardware 30 FPS Certification", "Target (v1.0.0)", .orange,
                           "Execute every retail GECK script, quest condition, and DLC trigger natively from user ESMs at certified locked 30 FPS on Sony PSP-2000/3000.")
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
