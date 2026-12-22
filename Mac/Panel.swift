import AppKit
import SwiftUI

struct KeyCap: View {
    let text: String
    let active: Bool
    var body: some View {
        Text(text)
            .font(.system(size: 11, weight: .medium, design: .rounded))
            .foregroundColor(active ? .accentColor : .secondary)
            .frame(width: 19, height: 19)
            .background(RoundedRectangle(cornerRadius: 5)
                .fill(active ? Color.accentColor.opacity(0.14) : Color.primary.opacity(0.07)))
    }
}

struct SourceRow: View {
    let pc: Int
    @ObservedObject var inputs: Inputs
    @State private var over = false
    private var selected: Bool { inputs.current == pc }
    private var name: String { "电脑 " + String(pc) }
    private var tint: Color {
        if selected { return Color.accentColor.opacity(0.13) }
        return Color.primary.opacity(over && inputs.available ? 0.09 : 0.04)
    }
    private var row: some View {
        HStack(spacing: 11) {
            Image(systemName: selected ? "checkmark.circle.fill" : "display")
                .font(.system(size: 17, weight: .medium))
                .foregroundColor(selected ? .accentColor : .secondary)
                .frame(width: 24)
            VStack(alignment: .leading, spacing: 2) {
                Text(name).font(.system(size: 13, weight: .semibold))
                Text(selected ? ports[pc] + " · 正在显示" : ports[pc])
                    .font(.system(size: 11)).foregroundColor(.secondary)
            }
            Spacer(minLength: 4)
            if inputs.keysEnabled {
                HStack(spacing: 3) {
                    ForEach(["⌃", "⌥", String(pc)], id: \.self) { KeyCap(text: $0, active: selected) }
                }
            }
        }
        .padding(.horizontal, 11).frame(height: 48)
        .background(RoundedRectangle(cornerRadius: 10).fill(tint))
        .contentShape(Rectangle())
    }
    var body: some View {
        Button(action: { inputs.select(pc) }) { row }
            .buttonStyle(.plain)
            .disabled(!inputs.available)
            .opacity(inputs.available ? 1 : 0.5)
            .onHover { over = $0 }
            .help(Text(selected ? "正在显示" : "切换到 " + name))
            .accessibilityLabel(Text(name + "，" + ports[pc] + (selected ? "，正在显示" : "")))
    }
}

struct Panel: View {
    @ObservedObject var inputs: Inputs
    private var header: some View {
        HStack {
            VStack(alignment: .leading, spacing: 2) {
                Text("切换输入源").font(.system(size: 15, weight: .semibold))
                Text("Odyssey G95NC").font(.system(size: 11)).foregroundColor(.secondary)
            }
            Spacer()
            Button(action: inputs.refresh) {
                Image(systemName: "arrow.clockwise").font(.system(size: 12, weight: .medium))
                    .frame(width: 26, height: 26).contentShape(Rectangle())
            }
            .buttonStyle(.plain).foregroundColor(.secondary)
            .opacity(inputs.reading ? 0.35 : 1)
            .help("重新读取当前输入").accessibilityLabel("重新读取当前输入")
        }
    }
    private var shortcuts: some View {
        HStack(spacing: 8) {
            VStack(alignment: .leading, spacing: 2) {
                Text("快捷键").font(.system(size: 13, weight: .medium))
                Text(inputs.keyConflict ? "被占用，退出冲突的软件后再打开"
                                        : "只切画面，键盘再按 Fn + 数字")
                    .font(.system(size: 11))
                    .foregroundColor(inputs.keyConflict ? .orange : .secondary)
            }
            Spacer(minLength: 4)
            Toggle("快捷键", isOn: Binding(get: { inputs.keysEnabled }, set: { inputs.setKeys($0) }))
                .toggleStyle(.switch).controlSize(.small).labelsHidden()
        }
    }
    private var footer: some View {
        HStack(spacing: 14) {
            Text("版本 " + Release.version).foregroundColor(.secondary)
            Spacer()
            Button(inputs.updating ? "正在更新…" : "一键更新") { inputs.updateApp() }
                .disabled(inputs.updating)
            Button("退出") { NSApp.terminate(nil) }
        }
        .font(.system(size: 11)).buttonStyle(.plain).foregroundColor(.secondary)
    }
    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            header.padding(.horizontal, 4).padding(.bottom, 11)
            VStack(spacing: 5) {
                ForEach(1...3, id: \.self) { SourceRow(pc: $0, inputs: inputs) }
            }
            if !inputs.warning.isEmpty {
                Label(inputs.warning, systemImage: "exclamationmark.triangle.fill")
                    .font(.system(size: 11)).foregroundColor(.orange)
                    .fixedSize(horizontal: false, vertical: true)
                    .padding(.horizontal, 4).padding(.top, 10)
            }
            Divider().padding(.vertical, 11).padding(.horizontal, 4)
            shortcuts.padding(.horizontal, 4)
            Divider().padding(.vertical, 11).padding(.horizontal, 4)
            footer.padding(.horizontal, 4)
        }
        .padding(.horizontal, 12).padding(.top, 14).padding(.bottom, 12)
        .frame(width: 290)
    }
}
