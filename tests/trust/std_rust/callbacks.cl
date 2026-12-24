use std::collections::HashMap;
use std::sync::OnceLock;
fn seven() -> i64 { 7 }
fn more(v: &mut i64) { *v += 1; }
fn keep(k: &String, v: &mut i64) -> bool { k != "d" && *v > 0 }
fn first() -> String { "first".to_string() }
fn main() {
    let mut m: HashMap<String, i64> = HashMap::new();
    m.insert("a".to_string(), 1);
    m.insert("d".to_string(), 2);
    m.retain(keep);
    m.entry("b".to_string()).or_insert_with(seven);
    m.entry("b".to_string()).and_modify(more).or_insert(0);
    println!("{:?} {:?} {}", m.get("a"), m.get("b"), m.len());
    let once: OnceLock<String> = OnceLock::new();
    println!("{} {}", once.get_or_init(first), once.get_or_init(first));
}
