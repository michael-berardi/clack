// CL6001
fn main() { let v = vec![1, 2]; let r: Vec<String> = v.iter().map(|x| x + 1).collect(); println!("{}", r.len()); }
