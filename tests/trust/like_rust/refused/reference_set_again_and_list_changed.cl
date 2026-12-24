// CL4004
fn main() { let mut v = vec![vec![1], vec![2]]; let mut q = &v[0]; q = &v[1]; v.push(vec![3]); println!("{:?}", q); }
