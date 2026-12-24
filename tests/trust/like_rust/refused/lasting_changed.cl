// CL4005
const X: [i32; 2] = [1, 2];
fn f() -> &'static mut [i32; 2] { &mut X }
fn main() { f()[0] = 2; println!("{:?}", f()); }
