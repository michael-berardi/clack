var total: Int64 = 0
for _ in 0..<10 {
    var v: [Int64] = []
    for i in 0..<10000000 {
        v.append(Int64(i))
    }
    total += v[v.count - 1] + Int64(v.count)
}
print("total=\(total)")
