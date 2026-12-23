use std::collections::HashMap;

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
    for i in 0..n {
        let k = key_of(i + 1000000);
        if let Some(v) = m.get(&k) {
            hits += 1;
            sum += *v;
        }
    }
    println!("len={} hits={} sum={}", m.len(), hits, sum);
}
