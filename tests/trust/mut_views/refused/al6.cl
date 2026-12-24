// CL4004
// rustc: error[E0499]
struct S { a: Vec<i32>, n: i32 } impl S { fn f(&mut self, b: &mut Vec<i32>) { self.a.clear(); b.push(1); } } fn main() { let mut s = S { a: vec![1], n: 0 }; s.f(&mut s.a); println!("{:?} {}", s.a, s.n); }
