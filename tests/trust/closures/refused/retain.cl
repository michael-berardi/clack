// CL4004
fn main() { let mut v = vec![1, 2]; v.retain(|x| *x > v.len() as i64); println!("{}", v.len()); }
