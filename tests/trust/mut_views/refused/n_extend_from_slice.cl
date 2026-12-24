// CL3009
// rustc: error[E0599]
fn main() { let mut v = vec![1, 2, 3]; v[..2].extend_from_slice(&[1]); println!("{:?}", v); }
