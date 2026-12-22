import CryptoKit
import Foundation
// Run with key path outside checkout. First use creates a private key (umask 077).
// stdout contains only the public verification key.
let args=CommandLine.arguments
guard args.count==2 || args.count==4 else {fatalError("sign.swift private-key [build release-folder]")}
let privateURL=URL(fileURLWithPath:args[1])
let key:P256.Signing.PrivateKey
if FileManager.default.fileExists(atPath:privateURL.path) {
    key=try P256.Signing.PrivateKey(rawRepresentation:Data(contentsOf:privateURL))
} else {
    guard args.count==2 else {fatalError("missing signing key")}
    umask(0o077)
    key=P256.Signing.PrivateKey()
    try key.rawRepresentation.write(to:privateURL,options:.withoutOverwriting)
}
print(key.publicKey.x963Representation.base64EncodedString())
if args.count==4 {
    let folder=URL(fileURLWithPath:args[3])
    let build=UInt32(args[2])!
    var signed=Data("A75U".utf8)
    signed.append(contentsOf:withUnsafeBytes(of:build.bigEndian){Array($0)})
    for file in ["G95NC-macOS.zip","G95NC.exe"] {
        signed.append(contentsOf:SHA256.hash(data:try Data(contentsOf:folder.appendingPathComponent(file))))
    }
    let signature=try key.signature(for:signed)
    signed.append(signature.rawRepresentation)
    try signed.write(to:folder.appendingPathComponent("release.bin"))
}
