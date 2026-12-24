// CL4004
fn main() { let mut v = vec![0, 1, 2]; let (a, b) = v.split_at_mut(1); v.push(3); a[0] = 1; b[0] = 2; println!("{:?}", v); }
