func gen(_ seed: Int64, _ n: Int) -> [UInt8] {
    var out: [UInt8] = []
    var x = seed
    for _ in 0..<n {
        x = (x * 1103515245 + 12345) % 2147483648
        out.append(UInt8(97 + (x / 65536) % 4))
    }
    return out
}

let n = 10000
let a = gen(1, n)
let b = gen(2, n)
var prev: [Int64] = []
var cur: [Int64] = []
for j in 0..<(n + 1) {
    prev.append(Int64(j))
    cur.append(0)
}
for i in 1..<(n + 1) {
    cur[0] = Int64(i)
    for j in 1..<(n + 1) {
        let cost: Int64 = a[i - 1] == b[j - 1] ? 0 : 1
        var best = prev[j - 1] + cost
        let del = prev[j] + 1
        if del < best { best = del }
        let ins = cur[j - 1] + 1
        if ins < best { best = ins }
        cur[j] = best
    }
    for j in 0..<(n + 1) {
        prev[j] = cur[j]
    }
}
print("distance=\(prev[n])")
