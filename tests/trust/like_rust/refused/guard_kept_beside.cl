// CL4005
use std::collections::HashMap; use std::sync::{Mutex, MutexGuard};
fn main() {
    let m = Mutex::new(HashMap::from([("a", 1)]));
    let mut kept: Vec<&i32> = Vec::new();
    { let g: MutexGuard<HashMap<&str, i32>> = m.lock().unwrap(); kept.push(g.get("a").unwrap()); }
    println!("{}", kept[0]);
}
