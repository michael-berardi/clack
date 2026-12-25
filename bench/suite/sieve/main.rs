fn main() {
    let n: usize = 60000000;
    let mut is_prime: Vec<bool> = Vec::with_capacity(n + 1);
    for _ in 0..(n + 1) {
        is_prime.push(true);
    }
    is_prime[0] = false;
    is_prime[1] = false;
    let mut i: usize = 2;
    while i * i <= n {
        if is_prime[i] {
            let mut j = i * i;
            while j <= n {
                is_prime[j] = false;
                j += i;
            }
        }
        i += 1;
    }
    let mut count: i64 = 0;
    for k in 0..(n + 1) {
        if is_prime[k] { count += 1; }
    }
    println!("primes={}", count);
}
