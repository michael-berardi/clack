let n = 10
var perm1: [Int64] = []
var perm: [Int64] = []
var count: [Int64] = []
for i in 0..<n {
    perm1.append(Int64(i))
    perm.append(0)
    count.append(0)
}
var maxFlips: Int64 = 0
var checksum: Int64 = 0
var permCount: Int64 = 0
var r = n
outer: while true {
    while r != 1 {
        count[r - 1] = Int64(r)
        r -= 1
    }
    for i in 0..<n {
        perm[i] = perm1[i]
    }
    var flips: Int64 = 0
    var k = perm[0]
    while k != 0 {
        var lo = 0
        var hi = Int(k)
        while lo < hi {
            let t = perm[lo]
            perm[lo] = perm[hi]
            perm[hi] = t
            lo += 1
            hi -= 1
        }
        flips += 1
        k = perm[0]
    }
    if flips > maxFlips { maxFlips = flips }
    if permCount % 2 == 0 { checksum += flips } else { checksum -= flips }
    while true {
        if r == n {
            print(checksum)
            print("Pfannkuchen(\(n)) = \(maxFlips)")
            break outer
        }
        let p0 = perm1[0]
        for i in 0..<r {
            perm1[i] = perm1[i + 1]
        }
        perm1[r] = p0
        count[r] -= 1
        if count[r] > 0 { break }
        r += 1
    }
    permCount += 1
}
