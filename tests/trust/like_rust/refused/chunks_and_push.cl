// CL4004
fn main() { let mut v = vec![1, 2, 3, 4]; for c in v.chunks_mut(2) { v.push(c[0]); } println!("{:?}", v); }
