// CL4004
// rustc: error[E0499]
fn g(a: &mut Vec<i32>, f: impl FnMut()) { let mut f = f; f(); a.clear(); } fn main() { let mut v = vec![1]; g(&mut v, || v.push(2)); println!("{:?}", v); }
