let n = 60000000
var isPrime: [Bool] = []; isPrime.reserveCapacity(n + 1)
for _ in 0..<(n + 1) {
    isPrime.append(true)
}
isPrime[0] = false
isPrime[1] = false
var i = 2
while i * i <= n {
    if isPrime[i] {
        var j = i * i
        while j <= n {
            isPrime[j] = false
            j += i
        }
    }
    i += 1
}
var count = 0
for k in 0..<(n + 1) {
    if isPrime[k] { count += 1 }
}
print("primes=\(count)")
