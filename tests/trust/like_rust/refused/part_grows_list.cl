// CL4004
fn main() { let mut v = vec![1, 2, 3]; let a = &mut v[1..]; v.push(4); a[0] = 1; println!("{:?}", v); }
