// CL4004
fn main() { let mut v = vec![1, 2, 3, 4]; let r = &mut v[1..3]; let q = &mut r[1..]; r[0] = 8; q[0] = 9; println!("{:?}", v); }
