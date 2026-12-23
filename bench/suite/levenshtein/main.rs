fn gen(seed: i64, n: usize) -> Vec<u8> {
    let mut out: Vec<u8> = Vec::new();
    let mut x = seed;
    for _ in 0..n {
        x = (x * 1103515245 + 12345) % 2147483648;
        out.push((97 + (x / 65536) % 4) as u8);
    }
    out
}

fn main() {
    let n: usize = 10000;
    let a = gen(1, n);
    let b = gen(2, n);
    let mut prev: Vec<i64> = Vec::new();
    let mut cur: Vec<i64> = Vec::new();
    for j in 0..(n + 1) {
        prev.push(j as i64);
        cur.push(0);
    }
    for i in 1..(n + 1) {
        cur[0] = i as i64;
        for j in 1..(n + 1) {
            let cost: i64 = if a[i - 1] == b[j - 1] { 0 } else { 1 };
            let mut best = prev[j - 1] + cost;
            let del = prev[j] + 1;
            if del < best { best = del; }
            let ins = cur[j - 1] + 1;
            if ins < best { best = ins; }
            cur[j] = best;
        }
        for j in 0..(n + 1) {
            prev[j] = cur[j];
        }
    }
    println!("distance={}", prev[n]);
}
