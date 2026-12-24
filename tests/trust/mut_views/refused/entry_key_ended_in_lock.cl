// CL4005
// rustc: error[E0597]
use std::collections::HashMap; use std::sync::Mutex;
fn main() { let o: Mutex<HashMap<&str, i32>> = Mutex::new(HashMap::new());
    { let s = String::from("k"); let mut g = o.lock().unwrap(); *g.entry(&s).or_insert(0) += 1; }
    println!("{}", o.lock().unwrap().len()); }
