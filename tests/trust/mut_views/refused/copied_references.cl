// CL4004
// rustc: error[E0502]
fn main() { let mut l: Vec<String> = vec!["a".to_string()]; let r: Vec<&String> = { let k: Vec<&String> = l.iter().collect(); k.iter().copied().collect() }; l.clear(); println!("{:?}", r); }
