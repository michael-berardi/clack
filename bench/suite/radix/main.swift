func restore(_ input: [UInt64], _ rows: inout [UInt64], _ out: inout [UInt64], _ pos: inout [Int]) {
    let side = pos.count
    for i in 0..<side { pos[i] = 0 }
    for i in 0..<input.count { pos[Int(input[i] >> 34)] += 1 }
    var at = 0
    for i in 0..<side { let size = pos[i]; pos[i] = at; at += size }
    for i in 0..<input.count {
        let px = input[i]
        let k = Int(px >> 34)
        rows[pos[k]] = px
        pos[k] += 1
    }
    for start in stride(from: 0, to: rows.count, by: side) {
        for i in 0..<side { pos[i] = 0 }
        for i in start..<(start + side) { pos[Int((rows[i] >> 24) & 1023)] += 1 }
        at = start
        for i in 0..<side { let size = pos[i]; pos[i] = at; at += size }
        for i in start..<(start + side) {
            let px = rows[i]
            let k = Int((px >> 24) & 1023)
            out[pos[k]] = px
            pos[k] += 1
        }
    }
}

let side = 1000
let n = side * side
var input = [UInt64]()
input.reserveCapacity(n)
for i in 0..<n {
    input.append(UInt64(i / side) * 17179869184 + UInt64(i % side) * 16777216 + (UInt64(i) * 7919) % 16777216)
}
var x: UInt64 = 42
var i = n - 1
while i > 0 {
    x = (x * 1103515245 + 12345) % 2147483648
    input.swapAt(i, Int(x % UInt64(i + 1)))
    i -= 1
}
var rows = [UInt64](repeating: 0, count: n)
var out = [UInt64](repeating: 0, count: n)
var pos = [Int](repeating: 0, count: side)
var check: UInt64 = 0
for round in 0..<60 {
    restore(input, &rows, &out, &pos)
    check += out[round * 1000 + 7] % 16777216
}
var sorted = true
for i in 1..<n where out[i - 1] >= out[i] { sorted = false }
print("sorted=\(sorted) check=\(check)")
