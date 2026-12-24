// CL4003
fn main() { let v = vec!["a".to_string()]; let n: Vec<String> = v.into_iter().map(|s| s + "x").collect(); println!("{} {}", n.len(), v.len()); }
