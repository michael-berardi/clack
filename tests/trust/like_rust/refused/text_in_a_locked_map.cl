// CL4005
use std::collections::HashMap; use std::sync::Mutex;
fn main() { let m: Mutex<HashMap<&str, i32>> = Mutex::new(HashMap::new()); { let s = String::from("a"); let mut g = m.lock().unwrap(); *g.entry(&s).or_insert(0) += 5; } println!("{:?}", m.lock().unwrap().len()); }
