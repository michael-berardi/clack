// CL4005
// rustc: error[E0515]
fn f<'a>() -> &'a mut [i32] { let mut v = vec![1, 2]; &mut v[..1] }
fn main() { println!("{:?}", f()); }
