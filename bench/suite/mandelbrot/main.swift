let n: Int64 = 1000
let nf = 1000.0
var inside: Int64 = 0
for py in 0..<n {
    let ci = 2.0 * Double(py) / nf - 1.0
    for px in 0..<n {
        let cr = 2.0 * Double(px) / nf - 1.5
        var zr = 0.0
        var zi = 0.0
        var i: Int64 = 0
        while i < 200 && zr * zr + zi * zi <= 4.0 {
            let t = zr * zr - zi * zi + cr
            zi = 2.0 * zr * zi + ci
            zr = t
            i += 1
        }
        if i == 200 { inside += 1 }
    }
}
print("inside=\(inside)")
