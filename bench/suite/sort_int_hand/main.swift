func insertion(_ a: inout [Int64], _ lo: Int, _ hi: Int) {
    var i = lo + 1
    while i < hi {
        let x = a[i]
        var j = i
        while j > lo && a[j - 1] > x {
            a[j] = a[j - 1]
            j -= 1
        }
        a[j] = x
        i += 1
    }
}

func msort(_ a: inout [Int64], _ t: inout [Int64], _ lo: Int, _ hi: Int) {
    if hi - lo <= 16 {
        insertion(&a, lo, hi)
        return
    }
    let mid = lo + (hi - lo) / 2
    msort(&a, &t, lo, mid)
    msort(&a, &t, mid, hi)
    if a[mid - 1] <= a[mid] {
        return
    }
    for i in lo..<hi {
        t[i] = a[i]
    }
    var i = lo
    var j = mid
    var k = lo
    while i < mid && j < hi {
        if t[j] < t[i] {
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

let n = 5000000
var a: [Int64] = []; a.reserveCapacity(n)
var t: [Int64] = []; t.reserveCapacity(n)
var x: Int64 = 42
for _ in 0..<n {
    x = (x * 1103515245 + 12345) % 2147483648
    let hi = x
    x = (x * 1103515245 + 12345) % 2147483648
    a.append(hi * 2147483648 + x)
    t.append(0)
}
msort(&a, &t, 0, n)
var sorted = true
var check: Int64 = 0
for i in 1..<n {
    if a[i - 1] > a[i] { sorted = false }
}
var i = 0
while i < n {
    check += a[i] % 1000003
    i += 1000
}
print("sorted=\(sorted) first=\(a[0]) last=\(a[n - 1]) check=\(check)")
