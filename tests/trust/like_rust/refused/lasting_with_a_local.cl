// CL4005
fn f() -> &'static [i32] { let n = 3; &[1, n] }
fn main() { println!("{:?}", f()); }
