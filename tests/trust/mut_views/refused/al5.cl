// CL4004
// rustc: error[E0499]
fn g(a: &mut Vec<i32>, b: &mut Vec<i32>) { a.clear(); b.push(1); } fn main() { let mut v = vec![1]; let mut o = Some(&mut v); g(o.as_mut().unwrap(), o.as_mut().unwrap()); println!("{:?}", v); }
