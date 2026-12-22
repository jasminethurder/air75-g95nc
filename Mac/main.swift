import AppKit
import SwiftUI

let ports = ["", "HDMI 2", "DisplayPort", "HDMI 3"]
let io = DispatchQueue(label: "local.g95nc.source", qos: .userInitiated)

final class Inputs: ObservableObject {
    @Published var code: Int32?
    @Published var busy = false { didSet { if !busy { DispatchQueue.main.async {self.drainPending()} } } }
    @Published var message = ""
    @Published var warning = false
    @Published var updateLabel = "一键更新"
    @Published var updating = false
    @MainActor func updateApp() {
        guard !updating else {return}
        updating=true
        updateLabel="正在检查…"
        Task {
            let message:String
            do {
                if try await Release.check() { NSApp.terminate(nil);return }
                message="已是最新版本"
            } catch Release.Failure.signature {
                message="更新包校验失败，已保留当前版本"
            } catch let error as URLError {
                message="无法连接 GitHub。"+error.localizedDescription
            } catch { message="更新未完成，请检查网络和应用目录的写入权限。" }
            updating=false
            updateLabel="一键更新"
            let alert=NSAlert()
            alert.messageText="切换输入源 1.3.0"
            alert.informativeText=message
            NSApp.activate(ignoringOtherApps:true)
            alert.runModal()
        }
    }
    @Published var paired = false
    @Published var follow = true
    @Published var airStatus = "正在检测蓝牙…"
    @Published var directEnabled = false
    @Published var keyConflict = false
    @Published var timing = ""
    private var pending: (Int,Int32,UInt64)?
    private var revision=0
    func setKeys(_ enabled:Bool) {
        let ok=direct_keys(enabled ? 1 : 0, { pc in
            guard let app=NSApp.delegate as? AppDelegate else { return }
            app.inputs.hotkey(Int(pc))
        }) != 0
        keyConflict = enabled && !ok
        directEnabled = enabled && ok
        UserDefaults.standard.set(!enabled,forKey:"directKeysDisabled")
    }
    func hotkey(_ pc:Int) {
        guard directEnabled && (1...3).contains(pc) else {return}
        pending=(pc,-1,DispatchTime.now().uptimeNanoseconds)
        drainPending()
    }
    func configure(_ enabled: Bool) {
        follow = enabled
        pending = nil
        airStatus = "正在检测蓝牙…"
        Follow.shared.set(enabled) { [weak self] state in self?.update(state) }
    }
    private func drainPending() {
        guard !busy, let (target,origin,started) = pending else {return}
        pending=nil
        if origin == -1 || follow {select(target,automatic:origin,started:started)}
    }
    private func update(_ state: AirResult) {
        guard follow else { return }
        let prefix = state.local > 0 ? "电脑 " + String(state.local) + " · " : ""
        let status: String
        if state.network < 0 { status = "缺少 Air75.key，当前仅支持手动切换" }
        else if state.network == 0 { status = "局域网不可用，可手动切换" }
        else if state.network == 2 { status = state.keyboard > 0 ? "键盘已连接 · 联动已确认" : "键盘已断开 · 联动已确认" }
        else if state.keyboard < 0 { status = "未能识别蓝牙状态" }
        else if state.keyboard == 0 { status = "等待键盘连接" }
        else if state.keyboard < 4 { status = "蓝牙 " + String(state.keyboard) + " 已连接" }
        else { status = "键盘已连接" }
        if airStatus != prefix + status { airStatus = prefix + status }
        if state.target > 0 && pending?.1 != -1 { pending = (Int(state.target),state.local,DispatchTime.now().uptimeNanoseconds) }
        if let (target, origin, _)=pending, target==Int(origin), state.keyboard<=0 {pending=nil}
        drainPending()
    }
    var current: Int { Int(pc_for(code ?? -1)) }
    var enabled: Bool {
        guard let code else { return false }
        return code >= 0 || code == NO_REPLY
    }
    func describe(_ value: Int32) {
        code = value
        warning = value < 0
        switch value {
        case Int32(NO_DISPLAY): message = "未找到 G95NC，请检查连接后刷新。"
        case Int32(AMBIGUOUS): message = "检测到多条 G95NC 连接，请只保留一条。"
        case Int32(SPLIT_MODE): message = "请先在显示器上关闭分屏或画中画。"
        case Int32(NO_REPLY): message = "无法读取当前输入，仍可尝试切换。"
        case 0x11: message = "当前输入为 HDMI 1。"
        default: message = current > 0 ? "Fn + 1 / 2 / 3  对应三台电脑。" : "当前输入未识别，请选择电脑。"
        }
    }
    func refresh() {
        guard !busy else { return }
        revision += 1
        busy = true
        warning = false
        message = "正在读取当前输入…"
        io.async {
            let value = g95_action(0)
            DispatchQueue.main.async {
                self.describe(value)
                self.busy = false
            }
        }
    }
    func select(_ pc: Int, automatic: Int32 = 0, started: UInt64 = DispatchTime.now().uptimeNanoseconds) {
        guard !busy && (1...3).contains(pc) else { return }
        guard automatic != 0 || (enabled && current != pc) else { return }
        revision += 1
        let serial=revision
        busy=true
        message="正在切换到 " + ports[pc] + "…"
        warning=false
        let origin = automatic == -1 ? "快捷键" : automatic == 0 ? "菜单" :
            Int(automatic)==pc ? "蓝牙接入" : "局域网"
        io.async {
            let value = automatic <= 0 ? g95_direct(Int32(pc)) : g95_follow(Int32(pc), automatic)
            let elapsed=(DispatchTime.now().uptimeNanoseconds-started)/1_000_000
            DispatchQueue.main.async {
                self.busy=false
                if value != SENT {
                    if value == WRITE_FAILED {
                        self.warning=true
                        self.message="发送失败，请检查连接并刷新。"
                    } else {self.describe(value)}
                    return
                }
                self.timing="上次发出指令 · " + origin + " → 电脑 " + String(pc) + " · " + String(elapsed) + " ms"
                self.code=nil
                self.message="已发送切换请求。"
                // Keep post-write verification off the critical queue.
                if automatic == 0 {
                    DispatchQueue.main.asyncAfter(deadline:.now() + .milliseconds(950)) {
                        guard self.revision==serial && !self.busy else {return}
                        self.refresh()
                    }
                }
            }
        }
    }
}

struct SourceRow: View {
    let pc: Int
    @ObservedObject var inputs: Inputs
    @State private var over = false
    var selected: Bool { inputs.current == pc }
    var foreground: Color { selected ? .accentColor : .secondary }
    var tint: Color {
        if selected { return Color.accentColor.opacity(0.13) }
        return Color.primary.opacity(over && inputs.enabled ? 0.09 : 0.035)
    }
    var name: String { "电脑 " + String(pc) }
    var label: String { name + "，" + ports[pc] + (selected ? "，当前输入" : "") }
    var row: some View {
        HStack(spacing: 12) {
            Image(systemName: selected ? "checkmark.circle.fill" : "display")
                .font(.system(size: 19, weight: .medium))
                .frame(width: 26)
                .foregroundColor(foreground)
            Text(name).font(.system(size: 15, weight: .medium))
            Spacer()
            Text(ports[pc]).font(.system(size: 13, weight: .medium))
                .foregroundColor(foreground)
            Image(systemName: "chevron.right")
                .font(.system(size: 10, weight: .semibold))
                .foregroundColor(.secondary).opacity(selected ? 0.0 : 0.8)
        }
        .padding(.horizontal, 13).frame(height: 48)
        .background(RoundedRectangle(cornerRadius: 11).fill(tint))
        .contentShape(Rectangle())
    }
    var body: some View {
        Group {
            if selected { row }
            else { Button(action: { inputs.select(pc) }) { row }
                .buttonStyle(.plain).disabled(inputs.busy || !inputs.enabled) }
        }
            .opacity(inputs.code != nil && !inputs.enabled ? 0.58 : 1.0)
            .onHover { over = $0 }
            .help(Text(selected ? "正在显示" : "切换到 " + ports[pc]))
            .accessibilityLabel(Text(label))
    }
}

struct AirToggle: ToggleStyle {
    var label="跟随 Air75 V3 蓝牙切换"
    func makeBody(configuration: Configuration) -> some View {
        Button(action: { configuration.isOn.toggle() }) {
            ZStack(alignment: configuration.isOn ? .trailing : .leading) {
                Capsule().fill(configuration.isOn ? Color.accentColor : Color.secondary.opacity(0.45))
                Circle().fill(Color.white).padding(2).shadow(radius: 0.6, y: 0.4)
            }
            .frame(width: 34, height: 20)
            .animation(.easeInOut(duration: 0.13), value: configuration.isOn)
        }
        .buttonStyle(.plain)
        .accessibilityLabel(Text(label))
        .accessibilityValue(configuration.isOn ? "已开启" : "已关闭")
    }
}
struct Panel: View {
    @ObservedObject var inputs: Inputs
    var body: some View {
        VStack(spacing: 0) {
            HStack(spacing: 10) {
                VStack(alignment: .leading, spacing: 3) {
                    Text("切换输入源").font(.system(size: 18, weight: .semibold))
                    Text("Samsung Odyssey G95NC  ·  1.3.0").font(.system(size: 12)).foregroundStyle(.secondary)
                }
                Spacer()
                if inputs.busy {
                    ProgressView().controlSize(.small).frame(width: 28, height: 28)
                } else {
                    Button(action: inputs.refresh) {
                        Image(systemName: "arrow.clockwise").font(.system(size: 14, weight: .medium))
                            .frame(width: 28, height: 28)
                    }.buttonStyle(.plain).foregroundColor(.accentColor).help("刷新当前输入").accessibilityLabel("刷新当前输入")
                }
            }.padding(.horizontal, 5).padding(.bottom, 15)
            VStack(spacing: 6) {
                ForEach(1...3, id: \.self) { SourceRow(pc: $0, inputs: inputs) }
            }
            Divider().padding(.top, 13).padding(.horizontal, 4)
            HStack(spacing: 10) {
                Image(systemName: "keyboard").font(.system(size: 18)).foregroundColor(.secondary)
                    .frame(width: 26)
                VStack(alignment: .leading, spacing: 3) {
                    Text("跟随 Air75 V3 蓝牙切换").font(.system(size: 13, weight: .medium))
                    Text(inputs.paired ? (inputs.follow ? inputs.airStatus : "已暂停，可手动切换") : "先配对，也可手动切换")
                        .font(.system(size: 11)).foregroundColor(.secondary)
                }
                Spacer(minLength: 2)
                if inputs.paired {
                    Toggle("跟随键盘", isOn: Binding(get: { inputs.follow }, set: { inputs.configure($0) }))
                        .toggleStyle(AirToggle()).labelsHidden()
                } else {
                    Button("配对") {
                        if Pairing.setup() { inputs.paired=true; inputs.configure(true) }
                    }.buttonStyle(.plain).foregroundColor(.accentColor)
                }
            }.padding(.horizontal, 8).padding(.top, 12)
            HStack(spacing: 10) {
                Image(systemName: "command").font(.system(size: 17)).foregroundColor(.secondary)
                    .frame(width: 26)
                VStack(alignment: .leading, spacing: 3) {
                    Text("快捷键直切画面").font(.system(size: 13, weight: .medium))
                    Text(inputs.keyConflict ? "快捷键被占用，请关闭冲突后重试" : "⌃ Control + ⌥ Option + 1 / 2 / 3")
                        .font(.system(size: 11)).foregroundColor(.secondary)
                }
                Spacer(minLength: 2)
                Toggle("快捷键直切画面",isOn:Binding(get:{ inputs.directEnabled },set:{ inputs.setKeys($0) }))
                    .toggleStyle(AirToggle(label:"快捷键直切画面")).labelsHidden()
            }.padding(.horizontal,8).padding(.top,12).help("仅切显示器，不切换键盘蓝牙。")
            if !inputs.timing.isEmpty {
                Text(inputs.timing).font(.system(size:11)).foregroundColor(.secondary)
                    .frame(maxWidth:.infinity, alignment:.leading).padding(.top,11).padding(.horizontal,6)
                    .help("从本机收到切换请求到发送完成，不含键盘重连和屏幕亮起的时间。")
            }
            HStack(spacing: 7) {
                Text(inputs.message).font(.system(size: 11.5))
                    .foregroundStyle(inputs.warning ? Color.orange : Color.secondary)
                    .lineLimit(2).fixedSize(horizontal: false, vertical: true)
                Spacer(minLength: 1)
                Button(inputs.updateLabel) { inputs.updateApp() }
                    .font(.system(size: 12)).buttonStyle(.plain).foregroundColor(.accentColor)
                    .disabled(inputs.updating).help("从 GitHub 检查并安装新版，当前为 1.3.0")
                Button("退出") { NSApp.terminate(nil) }
                    .font(.system(size: 12)).buttonStyle(.plain).foregroundStyle(.secondary)
            }.frame(height: 34).padding(.top, 6).padding(.horizontal, 4)
        }
        .padding(.top, 19).padding(.horizontal, 15).padding(.bottom, 8)
        .frame(width: 326)
    }
}

class AppDelegate: NSObject, NSApplicationDelegate {
    let inputs = Inputs()
    let popover = NSPopover()
    var item: NSStatusItem!
    func applicationDidFinishLaunching(_ notification: Notification) {
        inputs.paired = Pairing.load()
        inputs.setKeys(!UserDefaults.standard.bool(forKey:"directKeysDisabled"))
        if inputs.keyConflict {
            // A previous process may still own the hotkeys while an update relaunches.
            DispatchQueue.main.asyncAfter(deadline:.now()+1.5) {
                if self.inputs.keyConflict { self.inputs.setKeys(true) }
            }
        }
        Follow.shared.subscribe()
        inputs.configure(inputs.paired)
        item = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength)
        guard let button = item.button else { return }
        button.image = NSImage(systemSymbolName: "display", accessibilityDescription: "切换输入源")
        button.toolTip = "切换输入源 · G95NC"
        button.target = self
        button.action = #selector(toggle)
        popover.contentViewController = NSHostingController(rootView: Panel(inputs: inputs))
        popover.behavior = .transient
        popover.animates = false
        DispatchQueue.main.async { self.show() }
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
    print("Air75 channel",air_keyboard(),"· local PC",g95_local(),"· notifications",air_subscribe({}))
    let status = g95_action(0)
    print("G95NC · VCP 0x60 =", status, "· PC", pc_for(status))
    exit(status < 0 ? 1 : 0)
}
let app = NSApplication.shared
app.setActivationPolicy(.accessory)
#if PREVIEW
try MainActor.assumeIsolated {
let model = Inputs()
model.describe(0x12)
model.paired=true
model.directEnabled=true
model.airStatus = "电脑 1 · 蓝牙 1 已连接"
let snapshot = ImageRenderer(content: Panel(inputs: model).background(.background).environment(\.colorScheme, .light))
snapshot.scale = 2
if let image = snapshot.cgImage {
    let data = NSBitmapImageRep(cgImage: image).representation(using: .png, properties: [:])!
    try data.write(to: URL(fileURLWithPath:CommandLine.arguments[1]))
}
}
#else
let delegate = AppDelegate()
app.delegate = delegate
app.run()
#endif
