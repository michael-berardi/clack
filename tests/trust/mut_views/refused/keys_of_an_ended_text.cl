// CL4005
// rustc: error[E0597]
use std::collections::HashMap;
fn main() { let mut m = HashMap::new(); let mut v = Vec::new();
    { let text = String::from("b a"); for w in text.split(' ') { *m.entry(w).or_insert(0) += 1; } v = m.keys().copied().collect::<Vec<&str>>(); m.clear(); }
    println!("{:?}", v); }
