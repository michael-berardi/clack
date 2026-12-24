// CL4003
fn main() { let s = "a".to_string(); let v = vec![1, 2]; let r: Vec<String> = v.iter().map(|x| s).collect(); println!("{}", r.len()); }
