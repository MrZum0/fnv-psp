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
    @Published var maxUiTex: Int = 256
    @Published var texFormat: TexFormatOption = .rgba4444
    @Published var swizzleTextures: Bool = true
    @Published var decimationPct: Double = 45
    @Published var audioSampleRate: Int = 22050
    @Published var audioBitrate: Int = 64
    @Published var audioLimit: Int = 0
    @Published var enableAudioTranscode: Bool = true
    @Published var bsaLimit: Int = 0
    private var activeProcess: Process?

    @Published var controlPreset: ControlPreset = .peaceWalker
    @Published var hudTheme: HudThemeOption = .amber
    @Published var aimAssist: Double = 65
    @Published var cameraSensitivity: Double = 1.0
    @Published var invertY: Bool = false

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
            PipelineStage(id: "world",    title: "Index Cells, NPCs & Quests → .pidx"),
            PipelineStage(id: "audio",    title: "Optimize Audio Streams"),
            PipelineStage(id: "package",  title: "Pack 480×272 UI, Controls & EBOOT.PBP")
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
        let texMB = (Double(maxWorldTex) * Double(maxWorldTex) * bpp * 48.0) / (1024.0 * 1024.0)
        let geomMB = 8.0 * (decimationPct / 100.0 + 0.35)
        return 6.0 + geomMB + texMB + 4.0 + 2.0
    }

    var estimatedVramKB: Double {
        let bpp = texFormat.bytesPerPixel
        let fbKB = Double(512 * 272 * 2 * 3) / 1024.0
        let texKB = min(1100.0, (Double(maxWorldTex) * Double(maxWorldTex) * bpp * 16.0) / 1024.0)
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
                    self.isRunning = false
                    if exitCode == 0 {
                        self.progress = 1.0
                        self.progressLabel = "PSP package ready!"
                        self.appendLog("Completed successfully (exit 0). Output: \(self.outputDir)/PSP/GAME/FNVPSP")
                    } else if exitCode == 130 {
                        self.progressLabel = "Build cancelled."
                        self.appendLog("Build cancelled cleanly.")
                    } else {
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

    func cancelBuild() {
        guard let proc = activeProcess, proc.isRunning else { return }
        appendLog("Cancelling build (stopping active ffmpeg workers)...")
        progressLabel = "Cancelling..."
        proc.terminate()
    }

    private func handlePipelineLine(_ line: String) {
        if line.hasPrefix("[PROGRESS] ") {
            let body = String(line.dropFirst(11))
            let parts = body.split(separator: "|", maxSplits: 1).map(String.init)
            if let pct = Double(parts.first ?? "0") {
                progress = pct / 100.0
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
