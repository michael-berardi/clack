var totalLen = 0
var count = 0
for _ in 0..<5 {
    var s = ""
    for _ in 0..<5000000 {
        s += "0123456789"
    }
    for b in s.utf8 {
        if b == 55 { count += 1 }
    }
    totalLen += s.utf8.count
}
print("len=\(totalLen) sevens=\(count)")
