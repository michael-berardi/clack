// CL4004
// rustc: error[E0499]
fn g(a: &mut Vec<i32>, b: &mut i32) { a.clear(); *b = 1; } fn main() { let mut v = vec![1]; let r = &mut v[0]; g(&mut v, r); println!("{:?}", v); }
