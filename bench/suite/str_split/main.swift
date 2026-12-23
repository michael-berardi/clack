var text = ""
for i in 0..<340000 {
    if i > 0 { text.append("\n") }
    for w in 0..<10 {
        if w > 0 { text.append(" ") }
        text.append("wd\((i * 10 + w) % 977)")
    }
}
let lines = text.split(separator: "\n", omittingEmptySubsequences: false)
var words = 0
var bytes = 0
for l in 0..<lines.count {
    let parts = lines[l].split(separator: " ", omittingEmptySubsequences: false)
    words += parts.count
    for p in 0..<parts.count {
        bytes += parts[p].utf8.count
    }
}
print("text=\(text.utf8.count) lines=\(lines.count) words=\(words) bytes=\(bytes)")
