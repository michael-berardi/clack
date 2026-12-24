// CL4004
// rustc: error[E0502]
use std::collections::HashMap;
fn main() { let mut m: HashMap<&str, i32> = HashMap::new(); let mut s = String::from("k");
    m.entry(s.as_str()).or_insert(0); s.push('x'); println!("{}", m.len()); }
