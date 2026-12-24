// CL4004
// rustc: error[E0499]
fn g(a: &mut [String], b: &mut String) { a[0] = String::new(); b.push('x'); } fn main() { let mut v = vec![String::new()]; let p = v.chunks_mut(1).next().unwrap(); g(p, &mut v[0]); println!("{:?}", v); }
