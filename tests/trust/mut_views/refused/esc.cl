// CL4005
// rustc: error[E0515]
struct W<'a> { b: &'a mut [i32] } fn mk<'a>() -> W<'a> { let mut v = vec![1, 2]; W { b: &mut v[1..] } } fn main() { let w = mk(); println!("{}", w.b[0]); }
