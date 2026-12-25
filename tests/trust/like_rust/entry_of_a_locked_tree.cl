use std::collections::BTreeMap; use std::sync::Mutex;
fn main() { let s = String::from("abc"); let m: Mutex<BTreeMap<&str, usize>> = Mutex::new(BTreeMap::new()); { let mut g = m.lock().unwrap(); g.entry(&s).or_insert_with_key(|k| k.len()); g.entry("b").or_insert_with(|| 4); *g.entry("b").or_insert_with(|| 9) += 1; } println!("{:?}", m.lock().unwrap()); }
