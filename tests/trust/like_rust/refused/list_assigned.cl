// CL4004
fn main() { let mut v = vec![vec![1], vec![3]]; v[1].insert(0, { v = vec![vec![1]]; 5 }); println!("{:?}", v); }
