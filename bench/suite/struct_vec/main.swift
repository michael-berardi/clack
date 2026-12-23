struct P { var a: Int64; var b: Int64; var c: Int64 }

let n = 10000000
var total: Int64 = 0
for _ in 0..<3 {
    var v: [P] = []
    for i in 0..<n {
        v.append(P(a: Int64(i), b: Int64(i) * 2, c: Int64(i % 7)))
    }
    for i in 0..<n {
        v[i].b = v[i].a + v[i].c
        v[i].c += 1
    }
    for i in 0..<n {
        total += v[i].a + v[i].b + v[i].c
    }
}
print("total=\(total)")
