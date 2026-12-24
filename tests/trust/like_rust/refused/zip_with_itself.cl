// CL4004
fn main() { let mut n = vec![1, 2]; for (s, x) in n.iter().zip(n.iter_mut()) { *x = s * 7; } println!("{:?}", n); }
