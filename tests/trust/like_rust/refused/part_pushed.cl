// CL3003
fn main() { let mut v = vec![1, 2, 3]; let a = &mut v[1..]; a.push(4); println!("{:?}", v); }
