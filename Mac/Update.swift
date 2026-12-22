import AppKit
import CryptoKit

struct Release {
    static let version = "1.4.1"
    static let current: UInt32 = 10401
    static let base = "https://github.com/jasminethurder/air75-g95nc/releases/latest/download/"
    static let publicKey = "BDjBRgA5FCOiujVCnhXhRv+bGPhid6WNto+1hfW4S2kIOF62w02mFZgmj7DxhP/BZy4J2J/pEOrlIF3t+MnInM0="
    let number: UInt32
    let mac: Data
    let windows: Data
    enum Failure: Error { case signature, download, install }
    init(_ data: Data) throws {
        guard data.count==136, data.prefix(4)==Data("A75U".utf8),
              let key=try? P256.Signing.PublicKey(x963Representation:Data(base64Encoded: Self.publicKey)!),
              let sig=try? P256.Signing.ECDSASignature(rawRepresentation:data.suffix(64)),
              key.isValidSignature(sig,for:data.prefix(72)) else {throw Failure.signature}
        number=data[4..<8].reduce(UInt32(0)){($0 << 8) | UInt32($1)}
        mac=data.subdata(in:8..<40)
        windows=data.subdata(in:40..<72)
    }
    static func get(_ name: String, limit: Int) async throws -> Data {
        var req = URLRequest(url:URL(string:base+name)!)
        req.cachePolicy = .reloadIgnoringLocalCacheData
        req.timeoutInterval = 25
        let (file,response)=try await URLSession.shared.download(for:req)
        defer { try? FileManager.default.removeItem(at:file) }
        guard (response as? HTTPURLResponse)?.statusCode==200, response.url?.scheme=="https",
              let size=try file.resourceValues(forKeys:[.fileSizeKey]).fileSize,size<=limit else {
            throw Failure.download
        }
        return try Data(contentsOf:file)
    }
    static func tool(_ path:String,_ args:[String]) throws {
        let task=Process()
        task.executableURL=URL(fileURLWithPath:path)
        task.arguments=args
        try task.run()
        task.waitUntilExit()
        if task.terminationStatus != 0 {throw Failure.install}
    }
    func install(_ data:Data, at app:URL) throws {
        guard number>Self.current, Data(SHA256.hash(data:data))==mac else { throw Failure.signature }
        let fm=FileManager.default
        let folder=app.deletingLastPathComponent()
        let stage=folder.appendingPathComponent(".air-update-"+UUID().uuidString)
        try fm.createDirectory(at:stage,withIntermediateDirectories:false,attributes:[.posixPermissions:0o700])
        defer { try? fm.removeItem(at:stage) }
        let archive=stage.appendingPathComponent("package.zip")
        try data.write(to:archive)
        try Self.tool("/usr/bin/ditto",["-x","-k",archive.path,stage.path])
        let candidate=stage.appendingPathComponent("切换输入源.app")
        let plist=candidate.appendingPathComponent("Contents/Info.plist")
        let dict=try PropertyListSerialization.propertyList(from:Data(contentsOf:plist),format:nil) as? [String:Any]
        guard dict?["CFBundleIdentifier"] as? String == "local.g95nc.inputselector",
              dict?["CFBundleVersion"] as? String == String(number) else {throw Failure.install}
        try Self.tool("/usr/bin/codesign",["--verify","--deep","--strict",candidate.path])
        // Atomic exchange on APFS. The running app is intact on any failure.
        guard renamex_np(app.path,candidate.path,UInt32(RENAME_SWAP))==0 else {throw Failure.install}
        do {
            try Self.tool("/usr/bin/open",["-n",app.path])
        } catch {
            if renamex_np(app.path,candidate.path,UInt32(RENAME_SWAP)) != 0 {
                try? fm.moveItem(at:candidate,to:folder.appendingPathComponent("G95NC-"+UUID().uuidString+".app"))
            }
            throw error
        }
    }
    static func check() async throws -> Bool {
        let release=try Release(try await get("release.bin",limit:136))
        guard release.number > current else {return false}
        let data=try await get("G95NC-macOS.zip",limit:32*1024*1024)
        try release.install(data,at:Bundle.main.bundleURL)
        return true
    }
}
