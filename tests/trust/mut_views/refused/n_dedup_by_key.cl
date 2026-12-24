// CL3003
// rustc: error[E0599]
fn main() { let mut v = vec![1, 2, 3]; v[..2].dedup_by_key(|x| *x); println!("{:?}", v); }
