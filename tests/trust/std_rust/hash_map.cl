use std::collections::HashMap;
use std::path::PathBuf;

#[derive(Debug, Clone, PartialEq, Eq, Hash)]
enum Key { Id(u32), Name { of: String }, None }
#[derive(Default)]
struct Cache { seen: HashMap<String, Vec<u64>>, hits: u32 }

fn sorted(m: &HashMap<String, i64>) -> Vec<(String, i64)> {
    let mut v = Vec::new();
    for (k, x) in m { v.push((k.clone(), *x)); }
    v.sort();
    v
}
fn count(words: &[&str]) -> HashMap<String, i64> {
    let mut m = HashMap::new();
    for w in words { *m.entry(w.to_string()).or_insert(0) += 1; }
    m
}

fn main() {
    let mut m = count(&["a", "b", "a", "c", "a", "b"]);
    println!("{:?} {}", sorted(&m), m.len());
    println!("{:?} {:?} {}", m.get("a"), m.get("x"), m["b"]);
    println!("{:?} {:?}", m.insert("a".to_string(), 10), m.insert("d".to_string(), 1));
    println!("{:?} {:?}", m.remove("b"), m.remove("b"));
    if let Some(x) = m.get_mut("c") { *x += 5; }
    for (_, x) in &mut m { *x *= 2; }
    println!("{:?} {}", sorted(&m), m.contains_key("d"));
    m.remove("d");
    println!("{:?}", sorted(&m));
    let mut c = Cache::default();
    c.seen.entry("x".to_string()).or_default().push(3);
    c.seen.entry("x".to_string()).or_default().push(4);
    c.hits += 1;
    println!("{:?} {}", c.seen, c.hits);
    let mut k: HashMap<Key, &str> = HashMap::new();
    k.insert(Key::Id(3), "three"); k.insert(Key::Name { of: "n".to_string() }, "name"); k.insert(Key::None, "none");
    println!("{:?} {:?} {:?}", k.get(&Key::Id(3)), k.get(&Key::Id(4)), k[&Key::Name { of: "n".to_string() }]);
    let mut p: HashMap<PathBuf, u32> = HashMap::new();
    p.insert(PathBuf::from("/a//b"), 1);
    println!("{:?}", p.get(&PathBuf::from("/a/b")));
    let mut n: HashMap<u32, (String, bool)> = HashMap::with_capacity(4);
    for i in 0..1000u32 { n.insert(i * 7, (i.to_string(), i % 2 == 0)); }
    for i in 0..500u32 { n.remove(&(i * 14)); }
    let mut sum = 0u64;
    for (k, v) in &n { if v.1 { sum += 1_000_000; } sum += *k as u64; }
    println!("{} {} {:?} {:?}", n.len(), sum, n.get(&7), n.get(&14));
    let other = HashMap::from([("one", 1), ("two", 2)]);
    let mut same = HashMap::new(); same.insert("two", 2); same.insert("one", 1);
    println!("{} {:?}", other == same, other.get("one"));
    let mut total = 0;
    for v in other.values() { total += v; }
    for (_, v) in other { total += v; }
    println!("{}", total);
    let taken = std::mem::take(&mut m);
    println!("{} {}", m.len(), taken.len());
    let mut a = 1; let mut b = 2;
    std::mem::swap(&mut a, &mut b);
    let was = std::mem::replace(&mut a, 9); println!("{} {} {}", a, b, was);
}
