// CL3003
// rustc: error[E0308]
fn f(v: &mut Vec<i32>) { v.push(1); } fn main() { let mut v = vec![1, 2, 3]; f(&mut v[..1]); println!("{:?}", v); }
