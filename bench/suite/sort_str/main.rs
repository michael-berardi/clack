fn main() {
    let n: usize = 500000;
    let mut keys: Vec<String> = Vec::with_capacity(n);
    let mut x: i64 = 7;
    for _ in 0..n {
        x = (x * 1103515245 + 12345) % 2147483648;
        keys.push(format!("k{}", x));
    }
    keys.sort();
    let mut sorted = true;
    let mut check: i64 = 0;
    for i in 1..n {
        if keys[i] < keys[i - 1] { sorted = false; }
    }
    let mut i: usize = 0;
    while i < n {
        check += (keys[i].len() as i64) * (i as i64 % 97);
        i += 1000;
    }
    println!("sorted={} first={} last={} check={}", sorted, keys[0], keys[n - 1], check);
}
