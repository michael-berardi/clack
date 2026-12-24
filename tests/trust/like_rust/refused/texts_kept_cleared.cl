// CL4004
fn main() { let mut v: Vec<Vec<String>> = vec![vec!["a long enough text".to_string()]]; let mut kept: Vec<&String> = Vec::new(); for w in &v { for s in w { kept.push(s); } } v.clear(); println!("{:?}", kept); }
