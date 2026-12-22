import AppKit
import SwiftUI

let ports = ["", "HDMI 2", "DisplayPort", "HDMI 3"]
let io = DispatchQueue(label: "local.g95nc.source", qos: .userInteractive)

final class Inputs: ObservableObject {
    @Published var current = 0            // 0 while unknown
    @Published var available = true
    @Published var reading = false
    @Published var warning = ""
    @Published var keysEnabled = false
    @Published var keyConflict = false
    @Published var updating = false
    // Results of superseded requests are dropped.
    private var revision = 0

    func setKeys(_ enabled: Bool) {
        let ok = direct_keys(enabled ? 1 : 0, { pc in
            guard let app = NSApp.delegate as? AppDelegate else { return }
            app.inputs.select(Int(pc), hotkey: true)
        }) != 0
        keyConflict = enabled && !ok
        keysEnabled = enabled && ok
        UserDefaults.standard.set(!enabled, forKey: "directKeysDisabled")
    }
    func describe(_ value: Int32) {
        current = Int(pc_for(value))
        available = value >= 0 || value == NO_REPLY
        switch value {
        case Int32(NO_DISPLAY): warning = "没有找到 G95NC，请检查连接。"
        case Int32(AMBIGUOUS): warning = "检测到多条 G95NC 连接，请只保留一条。"
        case Int32(SPLIT_MODE): warning = "请先在显示器上关闭分屏或画中画。"
        case Int32(NO_REPLY): warning = "读不到当前输入，仍可尝试切换。"
        case Int32(WRITE_FAILED): warning = "指令没有发出，请检查连接后重试。"; available = true
        default: warning = ""
        }
    }
    func refresh() { read { self.describe($0) } }
    private func read(_ done: @escaping (Int32) -> Void) {
        revision += 1
        let serial = revision
        reading = true
        io.async {
            let value = g95_read()
            DispatchQueue.main.async {
                guard self.revision == serial else { return }
                self.reading = false
                done(value)
            }
        }
    }
    func select(_ pc: Int, hotkey: Bool = false) {
        guard (1...3).contains(pc), hotkey || (available && (reading || current != pc)) else { return }
        revision += 1
        let serial = revision
        reading = false
        g95_hurry()
        io.async {
            let value = g95_switch(Int32(pc))
            DispatchQueue.main.async {
                if value != SENT && hotkey { NSSound.beep() }
                guard self.revision == serial else { return }
                guard value == SENT else { self.describe(value); return }
                self.current = pc
                self.warning = ""
                self.verify(pc, serial)
            }
        }
    }
    // The monitor needs a moment to change over. This never delays the next command.
    private func verify(_ pc: Int, _ serial: Int) {
        DispatchQueue.main.asyncAfter(deadline: .now() + 2.5) {
            guard self.revision == serial else { return }
            self.read { value in
                // This link often goes quiet once another input is showing.
                guard value >= 0, pc_for(value) != pc else { return }
                self.current = Int(pc_for(value))
                self.warning = "画面没有切到电脑 " + String(pc) + "，请检查它的视频信号。"
            }
        }
    }
    @MainActor func updateApp() {
        guard !updating else { return }
        updating = true
        Task {
            let message: String
            do {
                if try await Release.check() { NSApp.terminate(nil); return }
                message = "已是最新版本。"
            } catch Release.Failure.signature {
                message = "更新包校验失败，已保留当前版本。"
            } catch let error as URLError {
                message = "无法连接 GitHub。" + error.localizedDescription
            } catch { message = "更新未完成，请检查网络和应用目录的写入权限。" }
            updating = false
            let alert = NSAlert()
            alert.messageText = "切换输入源 " + Release.version
            alert.informativeText = message
            NSApp.activate(ignoringOtherApps: true)
            alert.runModal()
        }
    }
}

class AppDelegate: NSObject, NSApplicationDelegate {
    let inputs = Inputs()
    let popover = NSPopover()
    var item: NSStatusItem!
    func applicationDidFinishLaunching(_ notification: Notification) {
        inputs.setKeys(!UserDefaults.standard.bool(forKey: "directKeysDisabled"))
        if inputs.keyConflict {
            // A previous process may still own the hotkeys while an update relaunches.
            DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) {
                if self.inputs.keyConflict { self.inputs.setKeys(true) }
            }
        }
        item = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength)
        guard let button = item.button else { return }
        button.image = NSImage(systemSymbolName: "display", accessibilityDescription: "切换输入源")
        button.toolTip = "切换输入源 · G95NC"
        button.target = self
        button.action = #selector(toggle)
        let host = NSHostingController(rootView: Panel(inputs: inputs))
        host.sizingOptions = .preferredContentSize
        popover.contentViewController = host
        popover.behavior = .transient
        popover.animates = false
        showWhenPlaced()
    }
    // A popover cannot open until the menu bar has given the new item a position.
    private func showWhenPlaced(_ tries: Int = 30) {
        if tries == 0 || (item.button?.window?.frame.height ?? 0) > 0 { show(); return }
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.1) { self.showWhenPlaced(tries - 1) }
    }
    func show() {
        guard let button = item?.button else { return }
        inputs.refresh()
        NSApp.activate(ignoringOtherApps: true)
        popover.show(relativeTo: button.bounds, of: button, preferredEdge: .minY)
        popover.contentViewController?.view.window?.makeKey()
    }
    @objc func toggle() {
        if popover.isShown { popover.performClose(nil) } else { show() }
    }
    func applicationShouldHandleReopen(_ sender: NSApplication, hasVisibleWindows flag: Bool) -> Bool {
        show()
        return true
    }
}
if CommandLine.arguments.contains("--status") {
    let status = g95_read()
    print("G95NC · VCP 0x60 =", status, "· PC", pc_for(status))
    exit(status < 0 ? 1 : 0)
}
let app = NSApplication.shared
app.setActivationPolicy(.accessory)
#if PREVIEW
// Draws the panel off screen: output.png [warning] [conflict] [dark]
MainActor.assumeIsolated {
    let args = CommandLine.arguments
    let model = Inputs()
    model.describe(args.contains("warning") ? Int32(NO_DISPLAY) : 0x12)
    model.keyConflict = args.contains("conflict")
    model.keysEnabled = !model.keyConflict
    let view = NSHostingView(rootView: Panel(inputs: model).background(Color(nsColor: .windowBackgroundColor)))
    let window = NSWindow(contentRect: NSRect(origin: .zero, size: view.fittingSize),
                          styleMask: .borderless, backing: .buffered, defer: false)
    window.appearance = NSAppearance(named: args.contains("dark") ? .darkAqua : .aqua)
    window.contentView = view
    view.layoutSubtreeIfNeeded()
    RunLoop.main.run(until: Date().addingTimeInterval(0.3))
    let size = view.bounds.size
    let image = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: Int(size.width * 2), pixelsHigh: Int(size.height * 2),
                                 bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
                                 colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
    image.size = size
    view.cacheDisplay(in: view.bounds, to: image)
    try! image.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: args[1]))
}
#else
let delegate = AppDelegate()
app.delegate = delegate
app.run()
#endif
