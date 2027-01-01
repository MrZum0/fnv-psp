import Foundation
import AppKit

@MainActor
final class PipelineRunner: ObservableObject {
    @Published var selectedTab: NavTab = .steam
    @Published var steamUsername: String = ""
    @Published var sourceDataDir: String = ""
    @Published var steamInstallDir: String = FileManager.default.homeDirectoryForCurrentUser
        .appendingPathComponent("Games/FNV_Steam").path
    @Published var outputDir: String = FileManager.default.homeDirectoryForCurrentUser
        .appendingPathComponent("Desktop/FNV_PSP_Output").path
    @Published var fnvDecompDir: String = ""

    @Published var pspModel: PspModel = .psp3000
    @Published var includeDLC: Bool = true
    @Published var maxWorldTex: Int = 128
    @Published var maxCharTex: Int = 256
    @Published var maxUiTex: Int = 256
    @Published var texFormat: TexFormatOption = .clut8
    @Published var swizzleTextures: Bool = true
    @Published var enableMipmaps: Bool = true
    @Published var enableSharpen: Bool = true
    @Published var skipNonDiffuse: Bool = true
    @Published var decimationPct: Double = 85
    @Published var audioSampleRate: Int = 44100
    @Published var audioBitrate: Int = 96
    @Published var audioLimit: Int = 0
    @Published var enableAudioTranscode: Bool = true
    @Published var bsaLimit: Int = 0
    private var activeProcess: Process?

    @Published var controlPreset: ControlPreset = .peaceWalker
    @Published var hudTheme: HudThemeOption = .amber
    @Published var aimAssist: Double = 65
    @Published var cameraSensitivity: Double = 1.0
    @Published var invertY: Bool = false

    // Multi-format export & optional CFW 4 MB eDRAM PRX (default OFF for zero-black-screen boot!)
    @Published var enableEdramPrx: Bool = false
    @Published var hybridUmdSplit: Bool = true
    @Published var hybridUmdLimitMB: Int = 1792
    @Published var exportFolder: Bool = true
    @Published var exportISO: Bool = false
    @Published var exportCSO: Bool = true
    @Published var exportZSO: Bool = false
    @Published var verifyDiscImages: Bool = true
    @Published var exportBaseName: String = "FalloutNewVegas_PSP"

    // Standalone Folder / ISO / CSO / ZSO converter state (integrated from PSP Converter.app)
    @Published var converterSourcePath: String = ""
    @Published var converterTargetFormat: DiscImageFormat = .cso
    @Published var isConverting: Bool = false
    @Published var converterStatus: String = "Select a PSP game folder (with EBOOT.PBP or PSP_GAME) or an .iso/.cso/.zso file."

    @Published var scanReport: ScanReport?
    @Published var isRunning: Bool = false
    @Published var progress: Double = 0.0
    @Published var progressLabel: String = "Ready to build."
    @Published var logs: [String] = []
    @Published var summary: BuildSummary?
    @Published var lastError: String?

    @Published var stages: [PipelineStage] = PipelineRunner.initialStages()

    static func initialStages() -> [PipelineStage] {
        [
            PipelineStage(id: "scan",     title: "Scan Base + 5 DLC ESMs"),
            PipelineStage(id: "bsa",      title: "Extract BSA v104 Archives"),
            PipelineStage(id: "textures", title: "Downscale & Swizzle DDS → .ptex"),
            PipelineStage(id: "meshes",   title: "Decimate Gamebryo NIF → .pmdl"),
            PipelineStage(id: "world",    title: "Index Cells, Lights, Loot, CTDA & LODs → v3"),
            PipelineStage(id: "audio",    title: "Optimize Audio Streams"),
            PipelineStage(id: "package",  title: "Pack 480×272 UI, Controls & EBOOT.PBP"),
            PipelineStage(id: "export",   title: "Export Format(s): Folder / ISO / CSO / ZSO")
        ]
    }

    var pipelineBinaryURL: URL? {
        if let res = Bundle.main.url(forResource: "fnv-pipeline", withExtension: nil),
           FileManager.default.isExecutableFile(atPath: res.path) {
            return res
        }
        return nil
    }

    var bundledEbootURL: URL? {
        Bundle.main.url(forResource: "EBOOT", withExtension: "PBP")
    }

    var bundledEdramPrxURL: URL? {
        Bundle.main.url(forResource: "fnv_edram", withExtension: "prx")
    }

    var bundledExporterURL: URL? {
        Bundle.main.url(forResource: "psp_image_export", withExtension: "py")
    }

    var bundledControlsGuideURL: URL? {
        Bundle.main.url(forResource: "FNV_PSP_Controls_Guide", withExtension: "pdf")
    }

    func openControlsGuidePdf() {
        if let pdf = bundledControlsGuideURL {
            NSWorkspace.shared.open(pdf)
        } else {
            lastError = "Embedded FNV_PSP_Controls_Guide.pdf missing from .app bundle."
        }
    }

    var hasAnyExportFormatSelected: Bool {
        exportFolder || exportISO || exportCSO || exportZSO
    }

    var steamCmdPath: String? {
        let candidates = [
            "/opt/homebrew/bin/steamcmd",
            "/usr/local/bin/steamcmd",
            FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent(".local/bin/steamcmd").path
        ]
        return candidates.first { FileManager.default.isExecutableFile(atPath: $0) }
    }

    var estimatedRamMB: Double {
        let bpp = texFormat.bytesPerPixel
        let mip = enableMipmaps ? 1.31 : 1.0
        let avgDim = Double(maxWorldTex + maxCharTex) * 0.5
        let texMB = (avgDim * avgDim * bpp * mip * 48.0) / (1024.0 * 1024.0)
        let geomMB = 8.0 * (decimationPct / 100.0 + 0.35)
        return 6.0 + geomMB + texMB + 4.0 + 2.0
    }

    var estimatedVramKB: Double {
        let bpp = texFormat.bytesPerPixel
        let mip = enableMipmaps ? 1.31 : 1.0
        let avgDim = Double(maxWorldTex + maxCharTex) * 0.5
        let fbKB = Double(512 * 272 * 2 * 3) / 1024.0
        let texKB = min(1100.0, (avgDim * avgDim * bpp * mip * 20.0) / 1024.0)
        return fbKB + texKB
    }

    func appendLog(_ line: String) {
        logs.append(line)
        if logs.count > 600 {
            logs.removeFirst(logs.count - 600)
        }
    }

    func autoDetectLocalInstall() {
        let home = FileManager.default.homeDirectoryForCurrentUser.path
        let candidates = [
            "\(home)/Games/FNV_Steam/Data",
            "\(home)/Library/Application Support/Steam/steamapps/common/Fallout New Vegas/Data",
            "\(home)/Library/Application Support/CrossOver/Bottles/Steam/drive_c/Program Files (x86)/Steam/steamapps/common/Fallout New Vegas/Data",
            "\(home)/Games/Heroic/FalloutNewVegas/Data",
            "/Applications/Fallout New Vegas.app/Contents/Resources/Data"
        ]
        for path in candidates {
            let esm = (path as NSString).appendingPathComponent("FalloutNV.esm")
            if FileManager.default.fileExists(atPath: esm) {
                sourceDataDir = path
                appendLog("Auto-detected Fallout: New Vegas at \(path)")
                scanSourceFolder()
                return
            }
        }
        appendLog("No existing local FalloutNV.esm found automatically. Log in via SteamCMD or browse manually.")
    }

    func pickFolder(title: String, assign: (String) -> Void) {
        let panel = NSOpenPanel()
        panel.title = title
        panel.canChooseDirectories = true
        panel.canChooseFiles = false
        panel.canCreateDirectories = true
        if panel.runModal() == .OK, let url = panel.url {
            assign(url.path)
        }
    }

    func pickConverterSource() {
        let panel = NSOpenPanel()
        panel.title = "Choose PSP Game Folder or .iso / .cso / .zso File"
        panel.canChooseDirectories = true
        panel.canChooseFiles = true
        panel.allowsMultipleSelection = false
        if panel.runModal() == .OK, let url = panel.url {
            converterSourcePath = url.path
            converterStatus = "Selected: \(url.lastPathComponent)"
        }
    }

    func runStandaloneConversion() {
        guard !isConverting else { return }
        guard let exporter = bundledExporterURL else {
            lastError = "Embedded psp_image_export.py missing from .app bundle."
            return
        }
        let srcPath = converterSourcePath.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !srcPath.isEmpty else {
            converterStatus = "Choose a PSP folder or .iso/.cso/.zso file first."
            return
        }
        let srcURL = URL(fileURLWithPath: srcPath)
        let baseName = srcURL.deletingPathExtension().lastPathComponent
        let ext = converterTargetFormat.rawValue

        let savePanel = NSSavePanel()
        savePanel.title = "Save Converted PSP Image (.\(ext.uppercased()))"
        savePanel.nameFieldStringValue = "\(baseName).\(ext)"
        savePanel.canCreateDirectories = true
        guard savePanel.runModal() == .OK, let destURL = savePanel.url else { return }

        var destPath = destURL.path
        if !destPath.lowercased().hasSuffix(".\(ext)") {
            destPath += ".\(ext)"
        }

        isConverting = true
        lastError = nil
        converterStatus = "Converting \(srcURL.lastPathComponent) → .\(ext.uppercased())..."
        appendLog("Converter: \(srcPath) → \(destPath)")

        var args = [exporter.path, srcPath, destPath]
        if verifyDiscImages { args.append("--verify") }

        let proc = Process()
        let pipe = Pipe()
        proc.executableURL = URL(fileURLWithPath: "/usr/bin/python3")
        proc.arguments = args
        proc.standardOutput = pipe
        proc.standardError = pipe
        let handle = pipe.fileHandleForReading
        let lineBuf = LineAccumulator()

        handle.readabilityHandler = { [weak self] fh in
            let chunk = fh.availableData
            guard !chunk.isEmpty else { fh.readabilityHandler = nil; return }
            for line in lineBuf.appendAndDrain(chunk) {
                Task { @MainActor [weak self] in
                    self?.handleExportLine(line, standalone: true)
                }
            }
        }

        Task.detached(priority: .userInitiated) { [weak self] in
            do {
                try proc.run()
                proc.waitUntilExit()
                handle.readabilityHandler = nil
                let tail = lineBuf.flushRemaining()
                let code = proc.terminationStatus
                await MainActor.run { [weak self] in
                    guard let self else { return }
                    for line in tail { self.handleExportLine(line, standalone: true) }
                    self.isConverting = false
                    if code == 0 {
                        self.converterStatus = "Done! Saved \(URL(fileURLWithPath: destPath).lastPathComponent)"
                        self.appendLog("Standalone conversion succeeded: \(destPath)")
                    } else {
                        self.converterStatus = "Conversion failed (exit \(code)). See Build Log."
                        self.lastError = self.converterStatus
                    }
                }
            } catch {
                handle.readabilityHandler = nil
                await MainActor.run { [weak self] in
                    self?.isConverting = false
                    self?.converterStatus = "Error: \(error.localizedDescription)"
                    self?.lastError = error.localizedDescription
                }
            }
        }
    }

    func launchSteamCmdDownload() {
        guard let sc = steamCmdPath else {
            lastError = "steamcmd not found. Install via: brew install --cask steamcmd"
            appendLog("ERROR: \(lastError ?? "")")
            return
        }
        let user = steamUsername.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !user.isEmpty else {
            lastError = "Enter your Steam username (your password & Steam Guard stay inside Terminal — never stored here)."
            return
        }
        lastError = nil
        try? FileManager.default.createDirectory(atPath: steamInstallDir, withIntermediateDirectories: true)

        let cmd = "\"\(sc)\" +@sSteamCmdForcePlatformType windows +force_install_dir \"\(steamInstallDir)\" +login \"\(user)\" +app_update 22380 validate +quit"
        appendLog("Launching official SteamCMD session in Terminal (AppID 22380 + owned DLCs: 72730, 72740, 72750, 72760, 72840)...")

        let escaped = cmd
            .replacingOccurrences(of: "\\", with: "\\\\")
            .replacingOccurrences(of: "\"", with: "\\\"")
        let script = """
        tell application "Terminal"
            activate
            do script "\(escaped)"
        end tell
        """
        let proc = Process()
        proc.executableURL = URL(fileURLWithPath: "/usr/bin/osascript")
        proc.arguments = ["-e", script]
        try? proc.run()
        sourceDataDir = (steamInstallDir as NSString).appendingPathComponent("Data")
    }

    func scanSourceFolder() {
        guard !sourceDataDir.isEmpty, let bin = pipelineBinaryURL else { return }
        let proc = Process()
        let out = Pipe()
        proc.executableURL = bin
        proc.arguments = ["scan", "--data", sourceDataDir]
        proc.standardOutput = out
        do {
            try proc.run()
            proc.waitUntilExit()
            let data = out.fileHandleForReading.readDataToEndOfFile()
            let report = try JSONDecoder().decode(ScanReport.self, from: data)
            scanReport = report
            let present = report.plugins.filter { $0.major && $0.present }.count
            appendLog("Scan complete: \(present)/6 major plugins present, \(report.bsaCount) BSA archive(s).")
        } catch {
            appendLog("Scan error: \(error.localizedDescription)")
        }
    }

    func runSelfTestFixtureAndBuild() {
        guard let bin = pipelineBinaryURL else {
            lastError = "Embedded fnv-pipeline binary missing from .app bundle."
            return
        }
        let tempRoot = FileManager.default.temporaryDirectory.appendingPathComponent("fnv_psp_selftest_\(Int(Date().timeIntervalSince1970))")
        let fixData = tempRoot.appendingPathComponent("Data").path
        let fixOut = FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Desktop/FNV_PSP_SelfTest_Output").path
        logs.removeAll()
        stages = Self.initialStages()
        appendLog("Generating synthetic valid FNV + 5 DLC fixture in \(fixData)...")

        let gen = Process()
        gen.executableURL = bin
        gen.arguments = ["selftest-fixture", "--out", fixData]
        do {
            try gen.run()
            gen.waitUntilExit()
            sourceDataDir = fixData
            outputDir = fixOut
            scanSourceFolder()
            startBuild()
        } catch {
            lastError = "Self-test generation failed: \(error.localizedDescription)"
        }
    }

    func startBuild() {
        guard !isRunning else { return }
        guard let bin = pipelineBinaryURL else {
            lastError = "Embedded fnv-pipeline binary missing."
            return
        }
        guard !sourceDataDir.isEmpty else {
            lastError = "Select a Fallout: New Vegas Data folder (or run Self-Test Fixture)."
            return
        }
        guard hasAnyExportFormatSelected else {
            lastError = "Select at least one output format (PSP Folder, .ISO, .CSO, or .ZSO)."
            return
        }

        lastError = nil
        summary = nil
        stages = Self.initialStages()
        progress = 0.0
        progressLabel = "Starting pipeline..."
        isRunning = true

        var args = [
            "build",
            "--data", sourceDataDir,
            "--out", outputDir,
            "--psp-model", String(pspModel.rawValue),
            "--max-world-tex", String(maxWorldTex),
            "--max-char-tex", String(maxCharTex),
            "--max-ui-tex", String(maxUiTex),
            "--tex-fmt", String(texFormat.rawValue),
            "--decimation-pct", String(Int(decimationPct)),
            "--preset", String(controlPreset.rawValue),
            "--theme", String(hudTheme.rawValue),
            "--aim-assist", String(Int(aimAssist)),
            "--sens", String(format: "%.2f", cameraSensitivity),
            "--audio-rate", String(audioSampleRate),
            "--audio-bitrate", String(audioBitrate)
        ]
        if let eboot = bundledEbootURL {
            args.append(contentsOf: ["--eboot", eboot.path])
        }
        if !swizzleTextures { args.append("--no-swizzle") }
        if !enableMipmaps { args.append("--no-mipmaps") }
        if !enableSharpen { args.append("--no-sharpen") }
        if !skipNonDiffuse { args.append("--keep-non-diffuse") }
        if !includeDLC { args.append("--no-dlc") }
        if invertY { args.append("--invert-y") }
        if !enableAudioTranscode { args.append("--no-audio") }
        if audioLimit > 0 { args.append(contentsOf: ["--audio-limit", String(audioLimit)]) }
        if bsaLimit > 0 { args.append(contentsOf: ["--bsa-limit", String(bsaLimit)]) }

        appendLog("Running: fnv-pipeline \(args.joined(separator: " "))")

        let proc = Process()
        let pipe = Pipe()
        proc.executableURL = bin
        proc.arguments = args
        proc.standardOutput = pipe
        proc.standardError = pipe
        activeProcess = proc

        let handle = pipe.fileHandleForReading
        let lineBuf = LineAccumulator()

        handle.readabilityHandler = { [weak self] fh in
            let chunk = fh.availableData
            guard !chunk.isEmpty else {
                fh.readabilityHandler = nil
                return
            }
            let lines = lineBuf.appendAndDrain(chunk)
            for line in lines {
                Task { @MainActor [weak self] in
                    self?.handlePipelineLine(line)
                }
            }
        }

        Task.detached(priority: .userInitiated) { [weak self] in
            do {
                try proc.run()
                proc.waitUntilExit()
                handle.readabilityHandler = nil
                let tail = lineBuf.flushRemaining()
                let exitCode = proc.terminationStatus
                await MainActor.run { [weak self] in
                    guard let self else { return }
                    for line in tail {
                        self.handlePipelineLine(line)
                    }
                    self.activeProcess = nil
                    if exitCode == 0 {
                        self.runPostBuildExportIfNeeded()
                    } else if exitCode == 130 {
                        self.isRunning = false
                        self.progressLabel = "Build cancelled."
                        self.appendLog("Build cancelled cleanly.")
                    } else {
                        self.isRunning = false
                        self.lastError = "Pipeline exited with status \(exitCode)."
                        self.appendLog("ERROR: Pipeline exited with status \(exitCode).")
                    }
                }
            } catch {
                handle.readabilityHandler = nil
                await MainActor.run { [weak self] in
                    self?.activeProcess = nil
                    self?.isRunning = false
                    self?.lastError = error.localizedDescription
                    self?.appendLog("ERROR: \(error.localizedDescription)")
                }
            }
        }
    }

    private func setStage(_ id: String, status: StageStatus, detail: String) {
        if let idx = stages.firstIndex(where: { $0.id == id }) {
            stages[idx].status = status
            stages[idx].detail = detail
        }
    }

    private func stageOptionalEdramPrxIfEnabled() {
        let gameData = (outputDir as NSString).appendingPathComponent("PSP/GAME/FNVPSP/data")
        let cfgPath = (gameData as NSString).appendingPathComponent("fnv_psp.cfg")
        if FileManager.default.fileExists(atPath: cfgPath),
           var cfgTxt = try? String(contentsOfFile: cfgPath, encoding: .utf8) {
            let desired = enableEdramPrx ? "edram_4mb_prx=1" : "edram_4mb_prx=0"
            if cfgTxt.contains("edram_4mb_prx=") {
                cfgTxt = cfgTxt.replacingOccurrences(of: "edram_4mb_prx=0", with: desired)
                cfgTxt = cfgTxt.replacingOccurrences(of: "edram_4mb_prx=1", with: desired)
            } else {
                cfgTxt += "\n\(desired)\n"
            }
            try? cfgTxt.write(toFile: cfgPath, atomically: true, encoding: .utf8)
        }
        guard enableEdramPrx, let prx = bundledEdramPrxURL else { return }
        let seplugins = (outputDir as NSString).appendingPathComponent("seplugins")
        try? FileManager.default.createDirectory(atPath: seplugins, withIntermediateDirectories: true)
        let dstPrx = (seplugins as NSString).appendingPathComponent("fnv_edram.prx")
        try? FileManager.default.removeItem(atPath: dstPrx)
        try? FileManager.default.copyItem(atPath: prx.path, toPath: dstPrx)
        let pluginsTxt = (seplugins as NSString).appendingPathComponent("PLUGINS.TXT")
        let line = "ms0:/seplugins/fnv_edram.prx 1\n"
        try? line.write(toFile: pluginsTxt, atomically: true, encoding: .utf8)
        appendLog("Opt-in CFW 4 MiB eDRAM plugin staged at seplugins/fnv_edram.prx + seplugins/PLUGINS.TXT (copy to ms0:/seplugins/ on real PSP-2000/3000 CFW).")
    }

    private func runPostBuildExportIfNeeded() {
        stageOptionalEdramPrxIfEnabled()
        let wantsDisc = exportISO || exportCSO || exportZSO
        let gameFolder = (outputDir as NSString).appendingPathComponent("PSP/GAME/FNVPSP")

        if !wantsDisc {
            setStage("export", status: .done, detail: "Folder only (PSP/GAME/FNVPSP)")
            isRunning = false
            progress = 1.0
            progressLabel = "PSP folder package ready!"
            appendLog("Completed successfully (Folder format): \(gameFolder)")
            return
        }

        guard let exporter = bundledExporterURL else {
            setStage("export", status: .error, detail: "psp_image_export.py missing")
            isRunning = false
            lastError = "Embedded psp_image_export.py missing from .app bundle."
            return
        }

        let cleanBase = exportBaseName.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty
            ? "FalloutNewVegas_PSP"
            : exportBaseName.trimmingCharacters(in: .whitespacesAndNewlines)
        let isoDir = (outputDir as NSString).appendingPathComponent("ISO")
        try? FileManager.default.createDirectory(atPath: isoDir, withIntermediateDirectories: true)

        var targetPaths: [String] = []
        var labels: [String] = []
        if exportISO { targetPaths.append((isoDir as NSString).appendingPathComponent("\(cleanBase).iso")); labels.append("ISO") }
        if exportCSO { targetPaths.append((isoDir as NSString).appendingPathComponent("\(cleanBase).cso")); labels.append("CSO") }
        if exportZSO { targetPaths.append((isoDir as NSString).appendingPathComponent("\(cleanBase).zso")); labels.append("ZSO") }
        let labelSummary = (exportFolder ? ["Folder"] : []) + labels

        setStage("export", status: .active, detail: "Building \(labels.joined(separator: " + "))...")
        progress = 0.92
        progressLabel = "Exporting PSP disc image(s): \(labels.joined(separator: ", "))..."
        appendLog("Exporting disc image(s) from \(gameFolder) → \(isoDir) [\(labels.joined(separator: ", "))]")

        var args = [exporter.path, gameFolder] + targetPaths
        if hybridUmdSplit && hybridUmdLimitMB > 0 {
            let sidecarRoot = (outputDir as NSString).appendingPathComponent("Hybrid_MS0")
            args.append(contentsOf: ["--hybrid-umd-limit-mb", String(hybridUmdLimitMB), "--sidecar-dir", sidecarRoot])
        }
        if verifyDiscImages { args.append("--verify") }

        let proc = Process()
        let pipe = Pipe()
        proc.executableURL = URL(fileURLWithPath: "/usr/bin/python3")
        proc.arguments = args
        proc.standardOutput = pipe
        proc.standardError = pipe
        activeProcess = proc

        let handle = pipe.fileHandleForReading
        let lineBuf = LineAccumulator()
        handle.readabilityHandler = { [weak self] fh in
            let chunk = fh.availableData
            guard !chunk.isEmpty else { fh.readabilityHandler = nil; return }
            for line in lineBuf.appendAndDrain(chunk) {
                Task { @MainActor [weak self] in
                    self?.handleExportLine(line, standalone: false)
                }
            }
        }

        let keepFolder = exportFolder
        let pspRoot = (outputDir as NSString).appendingPathComponent("PSP")
        Task.detached(priority: .userInitiated) { [weak self] in
            do {
                try proc.run()
                proc.waitUntilExit()
                handle.readabilityHandler = nil
                let tail = lineBuf.flushRemaining()
                let code = proc.terminationStatus
                if code == 0 && !keepFolder {
                    try? FileManager.default.removeItem(atPath: pspRoot)
                }
                await MainActor.run { [weak self] in
                    guard let self else { return }
                    for line in tail { self.handleExportLine(line, standalone: false) }
                    self.activeProcess = nil
                    self.isRunning = false
                    if code == 0 {
                        self.setStage("export", status: .done, detail: labelSummary.joined(separator: " + "))
                        self.progress = 1.0
                        self.progressLabel = "Export complete (\(labelSummary.joined(separator: " + ")))!"
                        self.appendLog("All requested outputs ready in \(self.outputDir)")
                    } else {
                        self.setStage("export", status: .error, detail: "Export failed (\(code))")
                        self.lastError = "Disc image export failed with status \(code)."
                        self.appendLog("ERROR: Disc image export failed with status \(code).")
                    }
                }
            } catch {
                handle.readabilityHandler = nil
                await MainActor.run { [weak self] in
                    self?.activeProcess = nil
                    self?.isRunning = false
                    self?.setStage("export", status: .error, detail: error.localizedDescription)
                    self?.lastError = error.localizedDescription
                }
            }
        }
    }

    private func handleExportLine(_ line: String, standalone: Bool) {
        if line.hasPrefix("[EXPORT] ") {
            let body = String(line.dropFirst(9))
            let parts = body.split(separator: "|", maxSplits: 1).map(String.init)
            let pct = Double(parts.first ?? "0") ?? 0
            let msg = parts.count > 1 ? parts[1] : body
            if standalone {
                converterStatus = "\(Int(pct))% — \(msg)"
            } else {
                progress = 0.90 + (pct / 100.0) * 0.10
                progressLabel = msg
                setStage("export", status: .active, detail: msg)
            }
        } else if line.hasPrefix("[LOG] ") {
            appendLog(String(line.dropFirst(6)))
        } else if !line.isEmpty {
            appendLog(line)
        }
    }

    func cancelBuild() {
        guard let proc = activeProcess, proc.isRunning else { return }
        appendLog("Cancelling build (stopping active workers)...")
        progressLabel = "Cancelling..."
        proc.terminate()
    }

    private func handlePipelineLine(_ line: String) {
        if line.hasPrefix("[PROGRESS] ") {
            let body = String(line.dropFirst(11))
            let parts = body.split(separator: "|", maxSplits: 1).map(String.init)
            if let pct = Double(parts.first ?? "0") {
                let scale = (exportISO || exportCSO || exportZSO) ? 0.90 : 1.0
                progress = (pct / 100.0) * scale
            }
            if parts.count > 1 {
                progressLabel = parts[1]
            }
        } else if line.hasPrefix("[STAGE] ") {
            let body = String(line.dropFirst(8))
            let parts = body.split(separator: "|", maxSplits: 2).map(String.init)
            guard parts.count >= 2 else { return }
            if let idx = stages.firstIndex(where: { $0.id == parts[0] }) {
                stages[idx].status = StageStatus(rawValue: parts[1]) ?? .pending
                if parts.count > 2 {
                    stages[idx].detail = parts[2]
                }
            }
        } else if line.hasPrefix("[SUMMARY] ") {
            let body = String(line.dropFirst(10))
            var s = BuildSummary()
            for kv in body.split(separator: " ") {
                let pair = kv.split(separator: "=", maxSplits: 1)
                guard pair.count == 2 else { continue }
                let k = String(pair[0]), v = String(pair[1])
                switch k {
                case "tex": s.texCount = Int(v) ?? 0
                case "nif": s.nifCount = Int(v) ?? 0
                case "esm": s.esmCount = Int(v) ?? 0
                case "cells": s.cellCount = Int(v) ?? 0
                case "quests": s.questCount = Int(v) ?? 0
                case "npcs": s.npcCount = Int(v) ?? 0
                case "vram": s.peakVramBytes = UInt64(v) ?? 0
                case "ram": s.peakRamBytes = UInt64(v) ?? 0
                default: break
                }
            }
            summary = s
        } else if line.hasPrefix("[LOG] ") {
            appendLog(String(line.dropFirst(6)))
        } else if !line.isEmpty {
            appendLog(line)
        }
    }

    func openOutputFolder() {
        try? FileManager.default.createDirectory(atPath: outputDir, withIntermediateDirectories: true)
        NSWorkspace.shared.open(URL(fileURLWithPath: outputDir))
    }
}

private final class LineAccumulator: @unchecked Sendable {
    private let lock = NSLock()
    private var buffer = Data()

    func appendAndDrain(_ chunk: Data) -> [String] {
        lock.lock()
        defer { lock.unlock() }
        buffer.append(chunk)
        var out: [String] = []
        while let nl = buffer.range(of: Data([0x0A])) {
            let lineData = buffer.subdata(in: 0..<nl.lowerBound)
            buffer.removeSubrange(0...nl.lowerBound)
            if let s = String(data: lineData, encoding: .utf8) {
                out.append(s)
            }
        }
        return out
    }

    func flushRemaining() -> [String] {
        lock.lock()
        defer { lock.unlock() }
        guard !buffer.isEmpty else { return [] }
        let s = String(data: buffer, encoding: .utf8)
        buffer.removeAll()
        if let s, !s.isEmpty { return [s] }
        return []
    }
}
