// CL4004
use std::collections::HashMap; use std::sync::Mutex;
fn main() { let m: Mutex<HashMap<&str, i32>> = Mutex::new(HashMap::new()); let mut s = String::from("a"); { let mut g = m.lock().unwrap(); g.entry(&s).or_insert(0); } s.push('b'); println!("{:?}", m.lock().unwrap().get("a")); }
