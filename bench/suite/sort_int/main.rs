fn main() {
    let n: usize = 5000000;
    let mut a: Vec<i64> = Vec::with_capacity(n);
    let mut t: Vec<i64> = Vec::with_capacity(n);
    let mut x: i64 = 42;
    for _ in 0..n {
        x = (x * 1103515245 + 12345) % 2147483648;
        let hi = x;
        x = (x * 1103515245 + 12345) % 2147483648;
        a.push(hi * 2147483648 + x);
        t.push(0);
    }
    a.sort();
    let mut sorted = true;
    let mut check: i64 = 0;
    for i in 1..n {
        if a[i - 1] > a[i] { sorted = false; }
    }
    let mut i: usize = 0;
    while i < n {
        check += a[i] % 1000003;
        i += 1000;
    }
    println!("sorted={} first={} last={} check={}", sorted, a[0], a[n - 1], check);
}
