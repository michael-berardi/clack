// CL4004
// rustc: error[E0499]
fn g(a: &mut [i32], b: &mut [i32]) { a[0] = b[0]; } fn main() { let mut v = vec![1, 2, 3]; let s = &mut v[..]; g(&mut s[..2], &mut s[1..]); println!("{:?}", v); }
