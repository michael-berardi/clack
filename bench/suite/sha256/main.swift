import CryptoKit
import Foundation

var s = ""
for _ in 0..<1048576 {
    s += "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ+/"
}
let digest = SHA256.hash(data: Data(s.utf8))
let hex = digest.map { String(format: "%02x", $0) }.joined()
print("len=\(s.utf8.count) sha256=\(hex)")
