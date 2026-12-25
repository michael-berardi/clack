// CL4005
use std::collections::BTreeMap; use std::sync::Mutex;
fn main() { let m: Mutex<BTreeMap<&str, usize>> = Mutex::new(BTreeMap::new()); { let s = String::from("a"); let mut g = m.lock().unwrap(); g.entry(&s).or_insert_with_key(|k| k.len()); } println!("{}", m.lock().unwrap().len()); }
