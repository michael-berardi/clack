// CL4005
// rustc: error[E0597]
use std::collections::HashMap;
fn main() { let mut m: HashMap<&str, i32> = HashMap::new();
    { let s = String::from("k"); let t: &str = &s; m.entry(t).or_insert(0); }
    println!("{}", m.len()); }
