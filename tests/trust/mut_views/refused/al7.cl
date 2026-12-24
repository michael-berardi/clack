// CL4004
// rustc: error[E0499]
struct H<'a> { v: &'a mut Vec<i32> } fn g(a: &mut Vec<i32>, b: &mut Vec<i32>) { a.clear(); b.push(1); } fn main() { let mut v = vec![1]; let h = H { v: &mut v }; g(h.v, h.v); println!("{:?}", v); }
