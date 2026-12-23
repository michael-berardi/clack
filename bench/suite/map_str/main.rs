use std::collections::HashMap;

fn main() {
    let n: i64 = 500000;
    let mut m: HashMap<String, i64> = HashMap::new();
    for i in 0..n {
        let w = format!("word{}", (i * 7919) % 250007);
        let c = match m.get(&w) {
            Some(v) => *v,
            None => 0,
        };
        m.insert(w, c + 1);
    }
    let mut weighted: i64 = 0;
    let mut maxc: i64 = 0;
    for (k, c) in m.iter() {
        weighted += *c * (k.len() as i64);
        if *c > maxc { maxc = *c; }
    }
    println!("distinct={} weighted={} max={}", m.len(), weighted, maxc);
}
