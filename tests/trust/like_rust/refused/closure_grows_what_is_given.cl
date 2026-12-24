// CL4004
fn two(f: impl FnOnce(), b: &mut Vec<i32>) { let r = &mut b[0]; f(); *r = 1; } fn main() { let mut v = vec![0]; two(|| { for i in 0..1000 { v.push(i); } }, &mut v); println!("{:?}", v.len()); }
