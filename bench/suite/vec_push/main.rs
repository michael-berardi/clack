fn main() {
    let mut total: i64 = 0;
    for _ in 0..10 {
        let mut v: Vec<i64> = Vec::new();
        for i in 0..10000000 {
            v.push(i);
        }
        total += v[v.len() - 1] + (v.len() as i64);
    }
    println!("total={}", total);
}
