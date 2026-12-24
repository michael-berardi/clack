// CL3003
// rustc: error[E0599]
fn f(s: &mut [i32]) { s.push(3); } fn main() { let mut v = vec![1, 2, 3]; f(&mut v[..1]); println!("{:?}", v); }
