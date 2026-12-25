// CL4004
// rustc: error[E0499]
fn main() { let mut v = vec![1, 2, 3]; let a = &mut v[..2]; let b = &mut v[1..]; a[0] = 1; b[0] = 2; println!("{:?}", v); }
