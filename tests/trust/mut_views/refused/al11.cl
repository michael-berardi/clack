// CL4004
// rustc: error[E0499]
fn g(a: &mut Vec<String>, b: &mut String) { a.clear(); b.push('x'); } fn main() { let mut v = vec![String::new()]; for x in v.iter_mut() { g(&mut v, x); } println!("{:?}", v); }
