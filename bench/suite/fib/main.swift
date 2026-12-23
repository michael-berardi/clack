func fib(_ n: Int64) -> Int64 {
    return n < 2 ? n : fib(n - 1) + fib(n - 2)
}
print("fib(40)=\(fib(40))")
