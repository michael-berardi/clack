// CL4005
fn pick() -> Option<&String> { let v = vec!["a".to_string()]; v.iter().find(|s| s.len() > 0) }
fn main() { println!("{:?}", pick()); }
