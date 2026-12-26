import SwiftUI
import AppKit

final class AppDelegate: NSObject, NSApplicationDelegate {
    func applicationDidFinishLaunching(_ notification: Notification) {
        NSApp.setActivationPolicy(.regular)
        NSApp.activate(ignoringOtherApps: true)
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
        true
    }
}

@main
struct FNVPSPBuilderApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) var appDelegate
    @StateObject private var runner = PipelineRunner()

    var body: some Scene {
        WindowGroup("Fallout: New Vegas PSP Builder") {
            ContentView(runner: runner)
                .frame(minWidth: 920, minHeight: 620)
        }
        .defaultSize(width: 1080, height: 740)
    }
}
