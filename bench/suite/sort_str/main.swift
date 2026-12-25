let n = 500000
var keys: [String] = []; keys.reserveCapacity(n)
var x: Int64 = 7
for _ in 0..<n {
    x = (x * 1103515245 + 12345) % 2147483648
    keys.append("k\(x)")
}
keys.sort()
var sorted = true
var check: Int64 = 0
for i in 1..<n {
    if keys[i] < keys[i - 1] { sorted = false }
}
var i = 0
while i < n {
    check += Int64(keys[i].utf8.count) * Int64(i % 97)
    i += 1000
}
print("sorted=\(sorted) first=\(keys[0]) last=\(keys[n - 1]) check=\(check)")
