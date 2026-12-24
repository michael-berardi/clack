// CL4004
// rustc: error[E0499]
fn main() { let mut v = vec![1, 2, 3]; let s = &mut v[1..]; v.push(4); s[0] = 9; println!("{:?}", v); }
