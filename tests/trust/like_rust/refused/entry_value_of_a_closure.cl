// CL4005
use std::collections::HashMap; use std::sync::Mutex;
fn main() { let m: Mutex<HashMap<i32, &str>> = Mutex::new(HashMap::new()); { let s = String::from("a"); let mut g = m.lock().unwrap(); g.entry(1).or_insert_with(|| &s); } println!("{}", m.lock().unwrap().len()); }
