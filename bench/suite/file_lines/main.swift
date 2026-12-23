import Foundation

var text = ""
for i in 0..<1060000 {
    if i > 0 { text.append("\n") }
    text.append("line \(i) payload-abcdefghijklmnopqrstuvwxyz")
}
let wrote = text.utf8.count
try! text.write(toFile: "lines.tmp", atomically: false, encoding: .utf8)
let back = try! String(contentsOfFile: "lines.tmp", encoding: .utf8)
let lines = back.split(separator: "\n", omittingEmptySubsequences: false)
var total = 0
for l in 0..<lines.count {
    total += lines[l].utf8.count
}
try! FileManager.default.removeItem(atPath: "lines.tmp")
print("wrote=\(wrote) lines=\(lines.count) sum=\(total)")
