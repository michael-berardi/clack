// CL3008
// rustc: error[E0596]
struct S { a: Vec<i32> } impl S { fn f(&self) { self.a[1..].swap(0, 1); } } fn main() { let s = S { a: vec![1, 2, 3] }; s.f(); println!("{:?}", s.a); }
