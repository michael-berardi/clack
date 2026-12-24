// CL4004
// rustc: error[E0499]
fn pick<'a>(v: &'a mut Vec<i32>) -> &'a mut Vec<i32> { v } fn g(a: &mut Vec<i32>, b: &mut Vec<i32>) { a.clear(); b.push(1); } fn main() { let mut v = vec![1]; let a = pick(&mut v); let b = pick(&mut v); g(a, b); println!("{:?}", v); }
