// CL4004
fn main() { let mut v = vec![1, 2]; v.iter().for_each(|x| v.push(*x)); println!("{}", v.len()); }
