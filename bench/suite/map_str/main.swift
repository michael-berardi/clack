let n: Int64 = 500000
var m: [String: Int64] = [:]
for i in 0..<n {
    let w = "word\((i * 7919) % 250007)"
    let c = m[w] ?? 0
    m[w] = c + 1
}
var weighted: Int64 = 0
var maxc: Int64 = 0
for (k, c) in m {
    weighted += c * Int64(k.utf8.count)
    if c > maxc { maxc = c }
}
print("distinct=\(m.count) weighted=\(weighted) max=\(maxc)")
