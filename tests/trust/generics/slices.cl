fn f(v: &[i64]) -> usize { v.len() } fn g(v: &mut [i64]) { v[0] = 9; } fn h(v: &Vec<i64>) -> usize { f(v.as_slice()) }
struct B { d: Vec<i64> } impl B { fn all(&self) -> &[i64] { self.d.as_slice() } fn m(&mut self) -> &mut [i64] { self.d.as_mut_slice() } }
fn main() { let mut v = vec![1, 2]; println!("{} {}", f(v.as_slice()), h(&v)); g(v.as_mut_slice()); println!("{:?}", v); let mut b = B { d: v }; b.m()[1] = 4; println!("{:?}", b.all()); println!("{}", b.d.as_slice() == [9, 4]); }
