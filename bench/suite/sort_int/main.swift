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
a.sort()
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
