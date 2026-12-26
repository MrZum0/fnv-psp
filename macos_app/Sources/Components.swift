import SwiftUI

struct BudgetGauge: View {
    let title: String
    let used: Double
    let limit: Double
    let unit: String
    let accent: Color

    private var ratio: Double {
        guard limit > 0 else { return 0 }
        return min(1.0, max(0.0, used / limit))
    }

    private var isOver: Bool { used > limit }
    private var barColor: Color {
        if isOver { return .red }
        if ratio > 0.85 { return .orange }
        return accent
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            HStack {
                Text(title)
                    .font(.subheadline.weight(.semibold))
                Spacer()
                Text(String(format: "%.1f / %.1f %@", used, limit, unit))
                    .font(.system(.caption, design: .monospaced))
                    .foregroundStyle(isOver ? .red : .secondary)
            }
            GeometryReader { geo in
                ZStack(alignment: .leading) {
                    RoundedRectangle(cornerRadius: 4)
                        .fill(Color.white.opacity(0.08))
                    RoundedRectangle(cornerRadius: 4)
                        .fill(barColor)
                        .frame(width: geo.size.width * ratio)
                }
            }
            .frame(height: 10)
        }
    }
}

struct PspScreenPreview: View {
    let theme: HudThemeOption
    let preset: ControlPreset

    var body: some View {
        let acc = theme.color
        VStack(spacing: 12) {
            // Trigger labels above PSP shell
            HStack {
                triggerBadge(side: "L TRIGGER", action: "V.A.T.S.", color: Color(red: 0.29, green: 1.0, blue: 0.47))
                Spacer()
                Text("STRICT THIRD-PERSON • NO ADS")
                    .font(.system(size: 10, weight: .bold, design: .monospaced))
                    .foregroundStyle(.secondary)
                Spacer()
                triggerBadge(side: "R TRIGGER", action: "FIRE", color: acc)
            }

            // PSP-2000/3000 silhouette frame
            HStack(spacing: 14) {
                // Left side: D-Pad + Analog Nub
                VStack(spacing: 14) {
                    VStack(spacing: 2) {
                        RoundedRectangle(cornerRadius: 2).fill(Color.white.opacity(0.22)).frame(width: 14, height: 14)
                        HStack(spacing: 14) {
                            RoundedRectangle(cornerRadius: 2).fill(Color.white.opacity(0.22)).frame(width: 14, height: 14)
                            RoundedRectangle(cornerRadius: 2).fill(Color.white.opacity(0.22)).frame(width: 14, height: 14)
                        }
                        RoundedRectangle(cornerRadius: 2).fill(Color.white.opacity(0.22)).frame(width: 14, height: 14)
                    }
                    Circle()
                        .fill(Color.white.opacity(0.18))
                        .overlay(Circle().stroke(acc.opacity(0.6), lineWidth: 1.5))
                        .frame(width: 26, height: 26)
                    Text("MOVE")
                        .font(.system(size: 8, weight: .bold, design: .monospaced))
                        .foregroundStyle(.secondary)
                }
                .frame(width: 58)

                // 480x272 Screen
                ZStack {
                    LinearGradient(
                        colors: [Color(red: 0.45, green: 0.34, blue: 0.22),
                                 Color(red: 0.26, green: 0.20, blue: 0.14)],
                        startPoint: .top, endPoint: .bottom
                    )
                    // Desert horizon & stylized saloon/silhouette
                    VStack(spacing: 0) {
                        Spacer()
                        Rectangle()
                            .fill(Color(red: 0.56, green: 0.40, blue: 0.24))
                            .frame(height: 92)
                    }
                    // Third-person player silhouette (lower left-center over the shoulder)
                    RoundedRectangle(cornerRadius: 6)
                        .fill(Color.black.opacity(0.62))
                        .frame(width: 34, height: 64)
                        .offset(x: -56, y: 42)
                    Circle()
                        .fill(Color.black.opacity(0.68))
                        .frame(width: 22, height: 22)
                        .offset(x: -56, y: 4)

                    // Distant enemy pip + reticle
                    RoundedRectangle(cornerRadius: 3)
                        .fill(Color.red.opacity(0.55))
                        .frame(width: 16, height: 34)
                        .offset(x: 24, y: 2)
                    ZStack {
                        Rectangle().fill(acc).frame(width: 18, height: 1.5)
                        Rectangle().fill(acc).frame(width: 1.5, height: 18)
                        Circle().fill(Color.clear).overlay(Circle().stroke(acc, lineWidth: 1)).frame(width: 8, height: 8)
                    }
                    .offset(x: 0, y: -4)

                    // Redesigned 480x272 HUD Overlay
                    VStack {
                        HStack(alignment: .top) {
                            hudChip(top: "GOODSPRINGS", bottom: "ELIMINATE HOSTILES", acc: acc)
                            Spacer()
                            hudChip(top: "N  |  MOJAVE", bottom: "480 × 272", acc: acc)
                            Spacer()
                            hudChip(top: "30 FPS  3RD-P", bottom: "BASE + 5 DLC", acc: acc)
                        }
                        Spacer()
                        HStack(alignment: .bottom) {
                            VStack(alignment: .leading, spacing: 2) {
                                Text("[L] V.A.T.S.")
                                    .font(.system(size: 8, weight: .bold, design: .monospaced))
                                    .foregroundStyle(Color(red: 0.29, green: 1.0, blue: 0.47))
                                HStack(spacing: 4) {
                                    Text("HP").font(.system(size: 8, weight: .bold, design: .monospaced)).foregroundStyle(acc)
                                    RoundedRectangle(cornerRadius: 1).fill(acc).frame(width: 68, height: 6)
                                }
                            }
                            .padding(5)
                            .background(Color.black.opacity(0.65), in: RoundedRectangle(cornerRadius: 4))
                            .overlay(RoundedRectangle(cornerRadius: 4).stroke(acc.opacity(0.4), lineWidth: 1))

                            Spacer()

                            VStack(alignment: .trailing, spacing: 2) {
                                Text("[R] FIRE  13/13")
                                    .font(.system(size: 8, weight: .bold, design: .monospaced))
                                    .foregroundStyle(acc)
                                HStack(spacing: 4) {
                                    Text("AP").font(.system(size: 8, weight: .bold, design: .monospaced)).foregroundStyle(acc)
                                    RoundedRectangle(cornerRadius: 1).fill(Color(red: 0.29, green: 1.0, blue: 0.47)).frame(width: 62, height: 6)
                                }
                            }
                            .padding(5)
                            .background(Color.black.opacity(0.65), in: RoundedRectangle(cornerRadius: 4))
                            .overlay(RoundedRectangle(cornerRadius: 4).stroke(acc.opacity(0.4), lineWidth: 1))
                        }
                    }
                    .padding(8)
                }
                .frame(width: 396, height: 224)
                .clipShape(RoundedRectangle(cornerRadius: 6))
                .overlay(RoundedRectangle(cornerRadius: 6).stroke(acc.opacity(0.75), lineWidth: 1.5))

                // Right side: Face buttons
                VStack(spacing: 6) {
                    faceBtn("△", acc: acc)
                    HStack(spacing: 14) {
                        faceBtn("□", acc: acc)
                        faceBtn("○", acc: acc)
                    }
                    faceBtn("✕", acc: acc)
                    Text(preset == .peaceWalker ? "CAM" : "ACT")
                        .font(.system(size: 8, weight: .bold, design: .monospaced))
                        .foregroundStyle(.secondary)
                        .padding(.top, 6)
                }
                .frame(width: 58)
            }
            .padding(16)
            .background(Color(red: 0.11, green: 0.11, blue: 0.13), in: Capsule())
            .overlay(Capsule().stroke(Color.white.opacity(0.14), lineWidth: 1.5))

            Text(preset.summary)
                .font(.caption)
                .foregroundStyle(.secondary)
                .multilineTextAlignment(.center)
        }
    }

    private func triggerBadge(side: String, action: String, color: Color) -> some View {
        HStack(spacing: 6) {
            Text(side)
                .font(.system(size: 10, weight: .bold, design: .monospaced))
                .foregroundStyle(.secondary)
            Text(action)
                .font(.system(size: 10, weight: .heavy, design: .monospaced))
                .foregroundStyle(.black)
                .padding(.horizontal, 6)
                .padding(.vertical, 2)
                .background(color, in: RoundedRectangle(cornerRadius: 4))
        }
    }

    private func hudChip(top: String, bottom: String, acc: Color) -> some View {
        VStack(alignment: .leading, spacing: 1) {
            Text(top).font(.system(size: 8, weight: .bold, design: .monospaced)).foregroundStyle(acc)
            Text(bottom).font(.system(size: 7, design: .monospaced)).foregroundStyle(Color.white.opacity(0.85))
        }
        .padding(.horizontal, 5)
        .padding(.vertical, 3)
        .background(Color.black.opacity(0.65), in: RoundedRectangle(cornerRadius: 3))
        .overlay(RoundedRectangle(cornerRadius: 3).stroke(acc.opacity(0.4), lineWidth: 1))
    }

    private func faceBtn(_ label: String, acc: Color) -> some View {
        Circle()
            .fill(Color.white.opacity(0.14))
            .overlay(Text(label).font(.system(size: 10)).foregroundStyle(acc))
            .frame(width: 18, height: 18)
    }
}

struct SectionCard<Content: View>: View {
    let title: String
    let subtitle: String?
    @ViewBuilder let content: Content

    init(_ title: String, subtitle: String? = nil, @ViewBuilder content: () -> Content) {
        self.title = title
        self.subtitle = subtitle
        self.content = content()
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            VStack(alignment: .leading, spacing: 2) {
                Text(title).font(.headline)
                if let subtitle {
                    Text(subtitle).font(.caption).foregroundStyle(.secondary)
                }
            }
            content
        }
        .padding(16)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(Color.white.opacity(0.04), in: RoundedRectangle(cornerRadius: 10))
        .overlay(RoundedRectangle(cornerRadius: 10).stroke(Color.white.opacity(0.08), lineWidth: 1))
    }
}
