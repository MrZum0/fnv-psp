import Foundation
import SwiftUI

enum NavTab: String, CaseIterable, Identifiable {
    case steam = "Steam & Sources"
    case optimize = "Optimization"
    case controls = "UI & Controls"
    case build = "Build Package"
    case roadmap = "Roadmap"

    var id: String { rawValue }

    var symbol: String {
        switch self {
        case .steam: return "externaldrive.badge.plus"
        case .optimize: return "slider.horizontal.3"
        case .controls: return "gamecontroller"
        case .build: return "shippingbox.fill"
        case .roadmap: return "list.bullet.clipboard"
        }
    }
}

enum PspModel: Int, CaseIterable, Identifiable {
    case psp3000 = 3000
    case psp2000 = 2000
    case psp1000 = 1000

    var id: Int { rawValue }

    var label: String {
        switch self {
        case .psp3000: return "PSP-3000 (64 MB RAM / 4 MB eDRAM)"
        case .psp2000: return "PSP-2000 (64 MB RAM / 4 MB eDRAM)"
        case .psp1000: return "PSP-1000 (32 MB RAM / 2 MB VRAM)"
        }
    }

    var usableRamMB: Double {
        self == .psp1000 ? 24.0 : 52.0
    }

    var usableVramKB: Double {
        self == .psp1000 ? 2048.0 : 4096.0
    }
}

enum TexFormatOption: Int, CaseIterable, Identifiable {
    case clut8    = 5
    case rgba4444 = 2
    case rgba5551 = 1
    case rgb565   = 0
    case rgba8888 = 3

    var id: Int { rawValue }

    var label: String {
        switch self {
        case .clut8:    return "CLUT8 Palettized (8-bit, Best Quality / Half VRAM — Recommended)"
        case .rgba4444: return "RGBA4444 (16-bit Dithered)"
        case .rgba5551: return "RGBA5551 (16-bit Cutout Alpha)"
        case .rgb565:   return "RGB565 (16-bit Opaque)"
        case .rgba8888: return "RGBA8888 (32-bit, Heavy VRAM)"
        }
    }

    var bytesPerPixel: Double {
        switch self {
        case .clut8:    return 1.15
        case .rgba8888: return 4.0
        default:        return 2.0
        }
    }
}

enum ControlPreset: Int, CaseIterable, Identifiable {
    case peaceWalker = 0
    case resistance  = 1
    case classicTPS  = 2

    var id: Int { rawValue }

    var title: String {
        switch self {
        case .peaceWalker: return "Peace Walker (Face Camera)"
        case .resistance:  return "Resistance: Retribution (Soft Lock)"
        case .classicTPS:  return "Classic Third-Person (D-Pad Cam)"
        }
    }

    var summary: String {
        switch self {
        case .peaceWalker:
            return "Nub: Move • Face Buttons: Camera • R: Fire • L: V.A.T.S. • D-Pad: Reload/Crouch/Interact"
        case .resistance:
            return "Nub: Move • Soft Lock Aim • R: Fire • L: V.A.T.S. • Square: Reload • Cross: Interact"
        case .classicTPS:
            return "Nub: Move • D-Pad: Orbit Camera • R: Fire • L: V.A.T.S. • Face: Jump/Reload/Interact"
        }
    }
}

enum HudThemeOption: Int, CaseIterable, Identifiable {
    case amber = 0
    case green = 1
    case white = 2

    var id: Int { rawValue }

    var title: String {
        switch self {
        case .amber: return "Mojave Amber"
        case .green: return "Vault Green"
        case .white: return "High-Contrast White"
        }
    }

    var color: Color {
        switch self {
        case .amber: return Color(red: 1.0, green: 0.71, blue: 0.26)
        case .green: return Color(red: 0.29, green: 1.0, blue: 0.47)
        case .white: return Color(red: 0.96, green: 0.97, blue: 0.98)
        }
    }
}

enum DiscImageFormat: String, CaseIterable, Identifiable {
    case cso = "cso"
    case zso = "zso"
    case iso = "iso"

    var id: String { rawValue }

    var label: String {
        switch self {
        case .cso: return ".CSO (zlib Compressed)"
        case .zso: return ".ZSO (LZ4 Fast Decompress)"
        case .iso: return ".ISO (Uncompressed UMD)"
        }
    }
}

struct ScannedPlugin: Codable, Identifiable {
    var id: String { esm }
    let esm: String
    let name: String
    let appId: UInt32
    let major: Bool
    let present: Bool
    let sizeBytes: UInt64
}

struct ScanReport: Codable {
    let dataDir: String
    let bsaCount: Int
    let bsaBytes: UInt64
    let plugins: [ScannedPlugin]
}

enum StageStatus: String {
    case pending
    case active
    case done
    case error
}

struct PipelineStage: Identifiable {
    let id: String
    let title: String
    var status: StageStatus = .pending
    var detail: String = "Waiting"
}

struct BuildSummary {
    var texCount: Int = 0
    var nifCount: Int = 0
    var esmCount: Int = 0
    var cellCount: Int = 0
    var questCount: Int = 0
    var npcCount: Int = 0
    var peakVramBytes: UInt64 = 0
    var peakRamBytes: UInt64 = 0
}
