// CL4004
// rustc: error[E0499]
fn g(a: &mut Vec<String>, b: Option<&mut String>) { a.clear(); b.unwrap().push('x'); } fn main() { let mut v = vec![String::new()]; g(&mut v, v.first_mut()); println!("{:?}", v); }
