import Foundation

func evalA(_ i: Int, _ j: Int) -> Double {
    let ij = i + j
    return 1.0 / Double(ij * (ij + 1) / 2 + i + 1)
}

func mulAv(_ v: [Double], _ out: inout [Double], _ n: Int) {
    for i in 0..<n {
        var sum = 0.0
        for j in 0..<n {
            sum += evalA(i, j) * v[j]
        }
        out[i] = sum
    }
}

func mulAtv(_ v: [Double], _ out: inout [Double], _ n: Int) {
    for i in 0..<n {
        var sum = 0.0
        for j in 0..<n {
            sum += evalA(j, i) * v[j]
        }
        out[i] = sum
    }
}

func mulAtav(_ v: [Double], _ out: inout [Double], _ tmp: inout [Double], _ n: Int) {
    mulAv(v, &tmp, n)
    mulAtv(tmp, &out, n)
}

let n = 3000
var u: [Double] = []
var v: [Double] = []
var tmp: [Double] = []
for _ in 0..<n {
    u.append(1.0)
    v.append(0.0)
    tmp.append(0.0)
}
for _ in 0..<10 {
    mulAtav(u, &v, &tmp, n)
    mulAtav(v, &u, &tmp, n)
}
var vbv = 0.0
var vv = 0.0
for i in 0..<n {
    vbv += u[i] * v[i]
    vv += v[i] * v[i]
}
print(String(format: "%.9f", (vbv / vv).squareRoot()))
