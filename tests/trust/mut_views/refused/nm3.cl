// CL3008
// rustc: error[E0596]
fn main() { let v = vec![1, 2, 3]; v[1..].fill(5); println!("{:?}", v); }
