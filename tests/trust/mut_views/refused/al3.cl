// CL4004
// rustc: error[E0499]
fn g(a: &mut i32, b: &mut i32) { *a = 1; *b = 1; } fn main() { let mut v = vec![1]; g(&mut v[0], &mut v[0]); println!("{:?}", v); }
