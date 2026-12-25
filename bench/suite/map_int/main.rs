use std::collections::HashMap;
use std::fmt::Write;

fn key_of(i: i64) -> String {
    format!("{}", (i * 1000003) % 4294967291)
}

fn main() {
    let n: i64 = 2000000;
    let mut m: HashMap<String, i64> = HashMap::new();
    for i in 0..n {
        m.insert(key_of(i), i);
    }
    let mut hits: i64 = 0;
    let mut sum: i64 = 0;
    let mut k = String::new();
    for i in 0..n {
        k.clear();
        write!(k, "{}", ((i + 1000000) * 1000003) % 4294967291).unwrap();
        if let Some(v) = m.get(&k) {
            hits += 1;
            sum += *v;
        }
    }
    println!("len={} hits={} sum={}", m.len(), hits, sum);
}
