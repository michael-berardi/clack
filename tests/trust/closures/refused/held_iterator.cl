// CL4004
fn main() { let mut v = vec![1, 2]; let mut it = v.iter(); it.next(); v.push(3); println!("{:?}", it.next()); }
