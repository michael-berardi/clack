// CL4004
fn two(f: impl FnOnce(), b: &mut i32) { f(); *b = 1; } fn main() { let mut v = vec![0]; two(|| { for i in 0..1000 { v.push(i); } }, &mut v[0]); println!("{:?}", v.len()); }
