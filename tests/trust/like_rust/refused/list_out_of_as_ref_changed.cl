// CL4004
fn main() { let mut s = Some(vec![vec![1], vec![2]]); let l = s.as_ref().unwrap(); let mut q = &l[0]; for x in l { q = x; } s.as_mut().unwrap().push(vec![9]); println!("{:?}", q); }
