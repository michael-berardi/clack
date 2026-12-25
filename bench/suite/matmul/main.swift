import Foundation

let n = 800
var a: [Double] = []; a.reserveCapacity(n * n)
var b: [Double] = []; b.reserveCapacity(n * n)
var c: [Double] = []; c.reserveCapacity(n * n)
for i in 0..<n {
    for j in 0..<n {
        a.append(Double((i + 2 * j) % 7))
        b.append(Double((3 * i + j) % 5))
        c.append(0.0)
    }
}
for i in 0..<n {
    for k in 0..<n {
        let aik = a[i * n + k]
        for j in 0..<n {
            c[i * n + j] += aik * b[k * n + j]
        }
    }
}
var sum = 0.0
var tr = 0.0
for i in 0..<n {
    tr += c[i * n + i]
    for j in 0..<n {
        sum += c[i * n + j]
    }
}
print(String(format: "sum=%.1f trace=%.1f", sum, tr))
