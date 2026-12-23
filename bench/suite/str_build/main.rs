fn main() {
    let mut total_len: usize = 0;
    let mut count: i64 = 0;
    for _ in 0..5 {
        let mut s = String::new();
        for _ in 0..5000000 {
            s.push_str("0123456789");
        }
        let b = s.as_bytes();
        for i in 0..b.len() {
            if b[i] == 55 { count += 1; }
        }
        total_len += s.len();
    }
    println!("len={} sevens={}", total_len, count);
}
