// CL4004
fn main() { let mut v = vec!["a".to_string()]; let m = v.iter().max_by_key(|s| s.len()); v.clear(); println!("{:?}", m); }
