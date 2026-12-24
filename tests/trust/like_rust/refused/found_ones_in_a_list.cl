// CL4004
fn main() { let mut v = vec!["a".to_string()]; let mut out = Vec::new(); for x in &v { out.push((x, 1)); } v.clear(); println!("{:?}", out); }
