import AppKit

enum Pairing {
    static let folder = FileManager.default.urls(for: .applicationSupportDirectory,
                                                 in: .userDomainMask)[0].appendingPathComponent("Air75-G95NC")
    static let url = folder.appendingPathComponent("Air75.key")
    static func store(_ data:Data) throws {
        guard data.count==32 else {throw CocoaError(.fileReadCorruptFile)}
        let fm = FileManager.default
        try fm.createDirectory(at:folder,withIntermediateDirectories:true,attributes:[.posixPermissions:0o700])
        try data.write(to:url,options:.withoutOverwriting)
        try fm.setAttributes([.posixPermissions:0o600],ofItemAtPath:url.path)
    }
    static func load() -> Bool {
        if !FileManager.default.fileExists(atPath:url.path),
           let onboard = Bundle.main.url(forResource:"Air75",withExtension:"key"),
           let data = try? Data(contentsOf:onboard) { try? store(data) }
        guard let data = try? Data(contentsOf: url), data.count == 32 else {return false}
        return data.withUnsafeBytes { air_pair($0.bindMemory(to: UInt8.self).baseAddress,32) != 0 }
    }
    @MainActor static func setup() -> Bool {
        if load() {return true}
        let alert=NSAlert()
        alert.messageText="配对三台电脑"
        alert.informativeText="在一台 Mac 上创建 Air75.key，复制到其余电脑。请勿公开分享这个文件。"
        alert.addButton(withTitle:"导入已有文件")
        alert.addButton(withTitle:"创建新配对")
        alert.addButton(withTitle:"取消")
        let choice=alert.runModal()
        do {
            if choice == .alertFirstButtonReturn {
                let picker=NSOpenPanel()
                picker.message="选择这组电脑共享的 Air75.key"
                guard picker.runModal() == .OK, let file=picker.url else {return false}
                guard (try file.resourceValues(forKeys:[.fileSizeKey])).fileSize==32 else {
                    throw CocoaError(.fileReadCorruptFile)
                }
                try store(Data(contentsOf:file))
            } else if choice == .alertSecondButtonReturn {
                var bytes=[UInt8](repeating:0,count:32)
                arc4random_buf(&bytes,bytes.count)
                try store(Data(bytes))
                NSWorkspace.shared.activateFileViewerSelecting([url])
            } else {return false}
        } catch {
            let info=NSAlert(error:error)
            info.runModal()
            return false
        }
        return load()
    }
}

// IOKit and socket readiness wake this queue. A slow recheck covers lost OS events.
final class Follow {
    static let shared = Follow()
    private let q = DispatchQueue(label: "local.g95nc.air", qos: .userInitiated)
    private var reader: DispatchSourceRead?
    private var deadline: DispatchSourceTimer?
    private var watchdog: DispatchSourceTimer?
    private var debounce: DispatchWorkItem?
    private var callback: ((AirResult) -> Void)?
    private var local: Int32 = 0
    private var watching = false
    func subscribe() {
        watching = air_subscribe({ Follow.shared.changed() }) != 0
    }
    private func changed() {
        q.async {
            guard self.callback != nil else {return}
            self.debounce?.cancel()
            let work = DispatchWorkItem { self.poll(air_keyboard()) }
            self.debounce = work
            self.q.asyncAfter(deadline: .now() + .milliseconds(55), execute: work)
        }
    }
    func set(_ enabled: Bool, callback: @escaping (AirResult) -> Void) {
        q.async {
            self.callback=nil
            self.debounce?.cancel()
            self.watchdog?.cancel()
            self.deadline?.cancel()
            if let old = self.reader {
                _ = air_detach()
                old.cancel()
                self.reader=nil
            }
            air_reset()
            guard enabled else {return}
            self.q.async {
                self.callback=callback
                let timer = DispatchSource.makeTimerSource(queue:self.q)
                self.deadline=timer
                timer.setEventHandler { self.poll(-2) }
                timer.resume()
                let watchdog=DispatchSource.makeTimerSource(queue:self.q)
                self.watchdog=watchdog
                let delay: DispatchTimeInterval = self.watching ? .seconds(25) : .seconds(1)
                watchdog.schedule(deadline:.now()+delay,repeating:delay,leeway:.milliseconds(100))
                watchdog.setEventHandler {self.poll(air_keyboard())}
                watchdog.resume()
                self.poll(air_keyboard())
                io.async {
                    let id = g95_local()
                    if id != 0 { self.q.async { self.local=id; self.poll(-2) } }
                }
            }
        }
    }
    private func poll(_ sample:Int32) {
        guard let callback else {return}
        let snapshot = air_poll(local,sample)
        if snapshot.local != 0 { local=snapshot.local }
        if reader == nil, air_socket() >= 0 {
            let fd=Int32(air_socket())
            let source = DispatchSource.makeReadSource(fileDescriptor:fd,queue:q)
            reader=source
            source.setEventHandler { self.poll(-2) }
            source.setCancelHandler { close(fd) }
            source.resume()
        }
        deadline?.schedule(deadline:.now() + .milliseconds(Int(air_delay())),leeway:.milliseconds(8))
        DispatchQueue.main.async { callback(snapshot) }
    }
}
