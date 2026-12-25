// CL4004
fn all(v: &Vec<i32>) -> &[i32] { &v[1..] }
fn main() { let mut a = vec![1, 2, 3]; let t = &all(&a)[1..]; a.push(1); println!("{:?}", t); }
