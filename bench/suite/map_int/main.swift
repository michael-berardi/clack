func keyOf(_ i: Int64) -> String {
    return String((i * 1000003) % 4294967291)
}

let n: Int64 = 2000000
var m: [String: Int64] = [:]
for i in 0..<n {
    m[keyOf(i)] = i
}
var hits: Int64 = 0
var sum: Int64 = 0
for i in 0..<n {
    let k = keyOf(i + 1000000)
    if let v = m[k] {
        hits += 1
        sum += v
    }
}
print("len=\(m.count) hits=\(hits) sum=\(sum)")
