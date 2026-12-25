func less(_ keys: [String], _ x: Int64, _ y: Int64) -> Bool {
    return keys[Int(x)] < keys[Int(y)]
}

func insertion(_ keys: [String], _ a: inout [Int64], _ lo: Int, _ hi: Int) {
    var i = lo + 1
    while i < hi {
        let x = a[i]
        var j = i
        while j > lo && less(keys, x, a[j - 1]) {
            a[j] = a[j - 1]
            j -= 1
        }
        a[j] = x
        i += 1
    }
}

func msort(_ keys: [String], _ a: inout [Int64], _ t: inout [Int64], _ lo: Int, _ hi: Int) {
    if hi - lo <= 16 {
        insertion(keys, &a, lo, hi)
        return
    }
    let mid = lo + (hi - lo) / 2
    msort(keys, &a, &t, lo, mid)
    msort(keys, &a, &t, mid, hi)
    if !less(keys, a[mid], a[mid - 1]) {
        return
    }
    for i in lo..<hi {
        t[i] = a[i]
    }
    var i = lo
    var j = mid
    var k = lo
    while i < mid && j < hi {
        if less(keys, t[j], t[i]) {
            a[k] = t[j]
            j += 1
        } else {
            a[k] = t[i]
            i += 1
        }
        k += 1
    }
    while i < mid {
        a[k] = t[i]
        i += 1
        k += 1
    }
    while j < hi {
        a[k] = t[j]
        j += 1
        k += 1
    }
}

let n = 500000
var keys: [String] = []; keys.reserveCapacity(n)
var a: [Int64] = []; a.reserveCapacity(n)
var t: [Int64] = []; t.reserveCapacity(n)
var x: Int64 = 7
for i in 0..<n {
    x = (x * 1103515245 + 12345) % 2147483648
    keys.append("k\(x)")
    a.append(Int64(i))
    t.append(0)
}
msort(keys, &a, &t, 0, n)
var sorted = true
var check: Int64 = 0
for i in 1..<n {
    if keys[Int(a[i])] < keys[Int(a[i - 1])] { sorted = false }
}
var i = 0
while i < n {
    check += Int64(keys[Int(a[i])].utf8.count) * Int64(i % 97)
    i += 1000
}
print("sorted=\(sorted) first=\(keys[Int(a[0])]) last=\(keys[Int(a[n - 1])]) check=\(check)")
